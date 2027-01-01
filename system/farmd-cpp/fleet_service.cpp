// SPDX-License-Identifier: BSD-2-Clause
#include "fleet_service.hpp"

#include <sys/stat.h>

#include <algorithm>
#include <chrono>
#include <cstring>
#include <dirent.h>
#include <fstream>
#include <sstream>

#include "client.hpp"
#include "components.hpp"
#include "fleet_dag.hpp"
#include "release_graph.hpp"
#include "release_ledger.hpp"
#include "release_progress.hpp"
#include "mdns.hpp"
#include "version.hpp"

namespace farmd {

const char* ui_fleet_service_page();   // fleet_service_ui.cpp

namespace {

double mono() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }

std::string read_first_line(const std::string& path) {
  if (path.empty()) return "";
  std::ifstream f(path);
  std::string t;
  std::getline(f, t);
  while (!t.empty() && (t.back() == '\r' || t.back() == ' ')) t.pop_back();
  return t;
}

Response json_resp(int status, const Json& j) {
  Response r;
  r.status = status;
  r.body = j.dump();
  r.ctype = "application/json";
  r.headers["Cache-Control"] = "no-store";
  return r;
}

bool bearer_ok(const std::string& header, const std::string& token) {   // constant time in the length of the expected value
  std::string want = "Bearer " + token;
  unsigned diff = header.size() != want.size();
  for (size_t i = 0; i < want.size(); i++) diff |= static_cast<unsigned char>(i < header.size() ? header[i] : 0) ^ static_cast<unsigned char>(want[i]);
  return diff == 0;
}

Response err_resp(int status, const std::string& msg) { return json_resp(status, Json(Json::Obj{{"error", Json(msg)}})); }

std::string read_all(const std::string& path) {
  std::ifstream f(path, std::ios::binary);
  std::stringstream s;
  s << f.rdbuf();
  return s.str();
}
bool plain_name(const std::string& s) {
  return !s.empty() && s.size() < 128 && s.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_.") == std::string::npos && s.find("..") == std::string::npos;
}
// What a ticket opens: the path with its other parameters.
std::string ticket_subject(const std::string& path, const std::map<std::string, std::string>& q) {
  std::string s = path;
  for (const auto& kv : q) if (kv.first != "ticket") s += "\n" + kv.first + "=" + kv.second;
  return s;
}

bool has_feature(const Json& features, const char* f) {
  for (const auto& x : features.arr()) if (x.str() == f) return true;
  return false;
}

}  // namespace

struct FleetService::Node {
  std::string name;
  std::atomic<bool> stop{false};
  std::thread th, streamer;
  std::mutex mu;
  std::condition_variable cv;
  bool poked = false;
  std::atomic<double> no_stream_until{0};   // a farmd that answered the stream request with plain JSON: do not try again before this time (monotonic)
  std::mutex smu;   // the streamer's own wait: a poke meant for the node loop is never swallowed by it
  std::condition_variable scv;
  void poke() { { std::lock_guard<std::mutex> g(mu); poked = true; } cv.notify_all(); }
  void wake_all() { poke(); { std::lock_guard<std::mutex> g(smu); } scv.notify_all(); }
  void snap_nap(double secs) {   // sleeps up to secs or until stopped
    std::unique_lock<std::mutex> g(smu);
    scv.wait_for(g, std::chrono::duration<double>(secs), [&] { return stop.load(); });
  }
  // Sleeps up to secs or until poked or stopped.
  void nap(double secs) {
    std::unique_lock<std::mutex> g(mu);
    cv.wait_for(g, std::chrono::duration<double>(secs), [&] { return poked || stop.load(); });
    poked = false;
  }
};

FleetService::FleetService(FleetServiceOptions o, FleetModel* model) : o_(std::move(o)), model_(model), builds_(o_.builds) {}
FleetService::~FleetService() { stop(); }

bool FleetService::load_registry(std::vector<WorkerEntry>* out, std::string* err) {
  Fleet f;
  if (!f.load(o_.registry, err)) return false;
  *out = f.workers();
  return true;
}

bool FleetService::start(std::string* err) {
  std::vector<WorkerEntry> reg;
  if (!load_registry(&reg, err)) return false;
  struct stat st;
  if (stat(o_.registry.c_str(), &st) == 0) registry_mtime_ = static_cast<double>(st.st_mtime) + st.st_size;
  reconcile(reg);
  sup_ = std::thread([this] { supervise_loop(); });
  builds_.prewarm();
  return true;
}

void FleetService::stop() {
  if (stop_.exchange(true)) return;
  if (sup_.joinable()) sup_.join();
  std::vector<std::unique_ptr<Node>> all;
  {
    std::lock_guard<std::mutex> g(mu_);
    for (auto& kv : nodes_) all.push_back(std::move(kv.second));
    nodes_.clear();
  }
  for (auto& n : all) n->stop = true;
  for (auto& n : all) n->wake_all();
  for (auto& n : all) { if (n->th.joinable()) n->th.join(); if (n->streamer.joinable()) n->streamer.join(); }
}

// The nodes that should exist: the registry plus the alive mesh members it does not list.
void FleetService::reconcile(const std::vector<WorkerEntry>& registry) {
  std::vector<WorkerEntry> want = registry;
  std::map<std::string, std::string> src;
  std::set<std::string> names, eps;
  for (const auto& w : registry) { names.insert(w.name); eps.insert(w.endpoint); src[w.name] = "registry"; }
  {
    std::lock_guard<std::mutex> g(mu_);
    registry_ = registry;
    if (o_.follow_mesh)
      for (const auto& kv : mesh_found_)
        if (!names.count(kv.first) && !eps.count(kv.second.endpoint)) { want.push_back(kv.second); src[kv.first] = "mesh"; }
  }
  std::vector<std::string> added, removed;
  model_->set_nodes(want, src, &added, &removed);
  std::vector<std::unique_ptr<Node>> gone;
  {
    std::lock_guard<std::mutex> g(mu_);
    for (const auto& n : removed) { auto it = nodes_.find(n); if (it != nodes_.end()) { gone.push_back(std::move(it->second)); nodes_.erase(it); } }
  }
  for (auto& n : gone) n->stop = true;
  for (auto& n : gone) n->wake_all();
  for (auto& n : gone) { if (n->th.joinable()) n->th.join(); if (n->streamer.joinable()) n->streamer.join(); }
  for (const auto& n : added) start_node(n);
}

void FleetService::start_node(const std::string& name) {
  std::lock_guard<std::mutex> g(mu_);
  if (stop_ || nodes_.count(name)) return;
  auto n = std::make_unique<Node>();
  n->name = name;
  Node* raw = n.get();
  n->th = std::thread([this, raw] { node_loop(raw); });
  nodes_[name] = std::move(n);
}

void FleetService::discover_mesh() {
  Json fl = model_->fleet_json();
  std::map<std::string, WorkerEntry> found;
  bool any = false;
  for (const auto& w : fl.get("workers").arr()) {
    if (!has_feature(w.get("features"), "mesh") || !w.get("reachable").as_bool()) continue;
    WorkerEntry e;
    if (!model_->endpoint_of(w.get("name").str(), &e)) continue;
    FarmClient c(e.endpoint, read_first_line(e.token_file), o_.request_timeout);
    Reply r = c.call("GET", "/v1/mesh/members");
    if (!r.ok()) continue;
    any = true;
    for (const auto& m : r.body.get("members").arr()) {
      if (m.get("state").str() != "alive" || m.get("endpoint").str().empty() || m.get("name").str().empty()) continue;
      WorkerEntry me;
      me.name = m.get("name").str(); me.endpoint = m.get("endpoint").str();
      found[me.name] = me;
    }
  }
  if (!any) return;   // nobody could say: keep what we knew
  bool changed;
  {
    std::lock_guard<std::mutex> g(mu_);
    changed = found.size() != mesh_found_.size();
    for (const auto& kv : found) { auto it = mesh_found_.find(kv.first); if (it == mesh_found_.end() || it->second.endpoint != kv.second.endpoint) changed = true; }
    mesh_found_ = found;
  }
  if (changed) { std::vector<WorkerEntry> reg; { std::lock_guard<std::mutex> g(mu_); reg = registry_; } reconcile(reg); }
}

void FleetService::supervise_loop() {
  double next_reg = mono() + o_.registry_interval, next_mesh = mono() + 2;
  while (!stop_) {
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    double t = mono();
    if (t >= next_reg) {
      next_reg = t + o_.registry_interval;
      struct stat st;
      if (stat(o_.registry.c_str(), &st) == 0) {
        double sig = static_cast<double>(st.st_mtime) + st.st_size;
        if (sig != registry_mtime_) {
          std::vector<WorkerEntry> reg;
          std::string err;
          if (load_registry(&reg, &err)) { registry_mtime_ = sig; reconcile(reg); }   // a half-written file is retried at the next tick
        }
      }
    }
    if (o_.follow_mesh && (t >= next_mesh || model_->take_mesh_changed())) { next_mesh = t + o_.mesh_interval; discover_mesh(); }
  }
}

// ---- one node: snapshots and polling here, the event stream in stream_loop ----
void FleetService::node_loop(Node* n) {
  bool first = true;
  double next_full = 0, last_deep = 0, backoff = 1;
  while (!n->stop && !stop_) {
    WorkerEntry e;
    if (!model_->endpoint_of(n->name, &e)) break;
    FarmClient c(e.endpoint, read_first_line(e.token_file), o_.request_timeout);
    if (first && !n->streamer.joinable()) n->streamer = std::thread([this, n] { stream_loop(n); });   // open the stream before the snapshot: nothing falls between them
    double t = mono();
    bool full = first || model_->take_resync(n->name) || t >= next_full;
    if (full) {
      double taken = model_->now();
      Reply st = c.status();
      if (!st.ok()) {
        model_->on_failure(n->name, st.unreachable() ? st.transport_error : "HTTP " + std::to_string(st.status));
        first = false;
        n->nap(backoff);
        backoff = std::min(backoff * 2, 10.0);
        next_full = 0;
        continue;
      }
      backoff = 1;
      Json caps, finished;   // Null unless fetched: the capabilities and the finished lists change slowly
      bool deep = first || t - last_deep >= 30;
      if (deep) {
        Reply cr = c.capabilities();
        if (cr.ok()) caps = cr.body;
        Json fin = Json::array();
        for (const char* s : {"failed", "succeeded", "cancelled"}) { Reply l = c.list(s, "", 30); if (l.ok()) for (const auto& x : l.body.get("tasks").arr()) fin.push(x); }
        finished = fin;
        last_deep = t;
      }
      Json active = Json::array();
      for (const char* s : {"running", "queued"}) { Reply l = c.list(s, "", 200); if (l.ok()) for (const auto& x : l.body.get("tasks").arr()) active.push(x); }
      model_->on_snapshot(n->name, st.body, caps, active, finished, taken);
      first = false;
      Json wj = model_->worker_json(n->name);
      bool up = wj.is_object() && wj.get("via").str() == "events";
      next_full = t + (up ? o_.resync_interval : o_.poll_interval);
    }
    for (const auto& id : model_->need_detail(n->name, 8)) {   // events carry neither the arguments nor the creation time
      Reply r = c.get(id);
      if (r.ok()) model_->on_task_detail(n->name, r.body);
      else if (r.status == 404) model_->on_task_detail(n->name, Json(Json::Obj{{"id", Json(id)}}));
    }
    double wait = std::max(0.2, std::min(next_full - mono(), 1.0));
    n->nap(wait);
  }
}

// One long-lived SSE connection per node, with reconnect and replay from the last sequence applied.
void FleetService::stream_loop(Node* n) {
  double backoff = 1;
  while (!n->stop && !stop_) {
    if (mono() < n->no_stream_until.load()) { n->snap_nap(1); continue; }
    WorkerEntry e;
    if (!model_->endpoint_of(n->name, &e)) break;
    std::map<std::string, std::string> h{{"Accept", "text/event-stream"}};
    std::string tok = read_first_line(e.token_file);
    if (!tok.empty()) h["Authorization"] = "Bearer " + tok;
    long long after = model_->seq_of(n->name);
    std::string buf;
    bool sniffed = false, sse = false;
    double began = mono();
    long long got = 0;
    BodySink sink = [&](const char* p, size_t len) {
      if (n->stop || stop_) return false;
      buf.append(p, len);
      if (!sniffed) {
        size_t i = buf.find_first_not_of(" \t\r\n");
        if (i == std::string::npos) return true;
        sniffed = true;
        sse = buf[i] != '{' && buf[i] != '[';   // a farmd that predates the stream answers /v1/events with JSON
        if (!sse) return false;
      }
      size_t at;
      while ((at = buf.find("\n\n")) != std::string::npos) {
        std::string msg = buf.substr(0, at);
        buf.erase(0, at + 2);
        std::string type, data;
        size_t i = 0;
        while (i < msg.size()) {
          size_t j = msg.find('\n', i);
          if (j == std::string::npos) j = msg.size();
          std::string line = msg.substr(i, j - i);
          i = j + 1;
          if (!line.empty() && line.back() == '\r') line.pop_back();
          if (line.empty() || line[0] == ':') continue;
          size_t c = line.find(':');
          std::string k = line.substr(0, c), v = c == std::string::npos ? "" : line.substr(c + 1);
          if (!v.empty() && v[0] == ' ') v.erase(0, 1);
          if (k == "event") type = v; else if (k == "data") data += v;
        }
        if (type.empty() && data.empty()) continue;   // a comment or a ping
        Json env;
        std::string perr;
        if (!Json::parse(data, &env, &perr) || !env.is_object()) { model_->count_malformed(n->name); continue; }
        if (type.empty()) type = env.get("type").str();
        if (type.empty()) { model_->count_malformed(n->name); continue; }
        got++;
        if (type == "hello") {
          const Json& d = env.get("data").is_object() ? env.get("data") : env;
          model_->set_mode(n->name, "events");
          model_->on_stream(n->name, true);
          if (model_->on_hello(n->name, d)) n->poke();
        } else if (type == "stream.gap") {
          model_->on_gap(n->name, env.get("data").is_object() ? env.get("data") : env);
          n->poke();
        } else {
          model_->on_event(n->name, type, env);
          if (type == "task.queued" || type == "task.started") n->poke();   // fetch its arguments
        }
      }
      if (buf.size() > (1 << 20)) { buf.clear(); model_->count_malformed(n->name); return false; }   // one message that never ends
      return true;
    };
    Response resp;
    std::string err;
    std::string path = "/v1/events?after=" + std::to_string(after);
    bool ok = http_request(e.endpoint, "GET", path, h, "", &resp, &err, std::max(1, o_.stream_timeout), &sink);
    model_->on_stream(n->name, false);
    if (n->stop || stop_) break;
    if (sniffed && !sse) {   // plain JSON: no stream on this farmd; poll it, and look again in ten minutes (an update may bring it)
      model_->set_mode(n->name, "polling");
      n->no_stream_until = mono() + 600;
      continue;
    }
    if (!ok && err.empty()) err = "connection failed";
    if (resp.status == 404 || resp.status == 405 || resp.status == 400) { model_->set_mode(n->name, "polling"); n->no_stream_until = mono() + 600; continue; }
    double retry = backoff;
    if (resp.status == 503 || resp.status == 429) retry = 30;
    if (got > 0 && mono() - began > 10) backoff = 1; else backoff = std::min(backoff * 2, 15.0);
    n->snap_nap(retry);
  }
}

// ---- HTTP ----
bool FleetService::authorized(const Request& rq) {
  if (!o_.controls) return false;
  if (!o_.controls_token.empty() && bearer_ok(rq.header("authorization"), o_.controls_token)) return true;
  auto t = rq.query.find("ticket");
  if (rq.method != "GET" || t == rq.query.end()) return o_.controls_token.empty();
  std::lock_guard<std::mutex> l(tmu_);
  auto it = tickets_.find(t->second);
  if (it == tickets_.end() || it->second.second < mono() || it->second.first != ticket_subject(rq.path, rq.query)) return false;
  tickets_.erase(it);
  return true;
}

// POST {"path": "/api/...", "query": {...}} -> {"url"}: the same request, once, within a minute.
Response FleetService::ticket(const Request& rq) {
  Json b;
  std::string err;
  if (!Json::parse(rq.body, &b, &err)) return err_resp(400, "bad JSON");
  const std::string path = b.get("path").str();
  if (path.rfind("/api/", 0) != 0) return err_resp(400, "no such download");
  std::map<std::string, std::string> q;
  for (const auto& kv : b.get("query").obj()) q[kv.first] = kv.second.str();
  unsigned char raw[24];
  std::ifstream rnd("/dev/urandom", std::ios::binary);
  if (!rnd.read(reinterpret_cast<char*>(raw), sizeof raw)) return err_resp(500, "no random numbers");
  std::string id;
  for (unsigned char ch : raw) { static const char* hex = "0123456789abcdef"; id += hex[ch >> 4]; id += hex[ch & 15]; }
  {
    std::lock_guard<std::mutex> l(tmu_);
    for (auto it = tickets_.begin(); it != tickets_.end();) it = it->second.second < mono() ? tickets_.erase(it) : std::next(it);
    if (tickets_.size() > 200) return err_resp(429, "too many downloads waiting");
    tickets_[id] = {ticket_subject(path, q), mono() + 60};
  }
  std::string url = path + "?ticket=" + id;
  for (const auto& kv : q) url += "&" + url_encode(kv.first) + "=" + url_encode(kv.second);
  return json_resp(200, Json(Json::Obj{{"ok", Json(true)}, {"url", Json(url)}}));
}

std::shared_ptr<const std::map<std::string, std::set<std::string>>> FleetService::graph_file(const std::string& path) {
  struct stat st;
  if (stat(path.c_str(), &st) != 0) return nullptr;
  std::lock_guard<std::mutex> l(gmu_);
  auto& slot = graphs_[path];
  if (!slot.second || slot.first != static_cast<double>(st.st_mtime)) {
    slot.first = static_cast<double>(st.st_mtime);
    slot.second = std::make_shared<const std::map<std::string, std::set<std::string>>>(dag::parse_graph_tsv(read_all(path)));
  }
  return slot.second;
}

Json FleetService::runs_json() {
  drv::release::FeedOptions f;
  f.dirs = o_.progress_dirs.empty() ? std::vector<std::string>{drv::release::default_progress_dir()} : o_.progress_dirs;
  f.keep_finished = 7 * 24 * 3600;
  f.keep_stale = 7 * 24 * 3600;
  return drv::release::load_progress(f, static_cast<double>(time(nullptr))).get("runs");
}

// A driver writes its run's snapshot as it goes, whether or not it publishes to this service, and knows what the tasks cannot: whether it is still
// running between two of them, and how it ended. So its word replaces the state the tasks suggest, and a running release shows with no task at all.
Json FleetService::builds_view() {
  Json out = model_->builds_json();
  const Json runs = runs_json();
  std::vector<Json> v = out.get("builds").arr();
  for (const auto& run : runs.arr()) {
    const std::string id = run.get("run_id").str(), stage = run.get("stage").str();
    const bool live = run.get("live").as_bool(false), stale = run.get("stale").as_bool(false);
    const std::string state = live ? "running" : stale ? "not heard from" : stage == "finished" ? "done" : stage == "failed" ? "failed" : stage == "interrupted" ? "cancelled" : "";
    if (id.empty() || state.empty()) continue;
    size_t k = 0;
    while (k < v.size() && v[k].get("name").str() != id) k++;
    if (k == v.size()) {
      if (!live && !stale) continue;   // a finished run with no task left here is history, not a build of this farm now
      Json b = Json::object();
      b["name"] = id;
      b["tasks"] = Json(Json::Obj{{"running", Json(0LL)}, {"queued", Json(0LL)}, {"succeeded", Json(0LL)}, {"failed", Json(0LL)}, {"tasks", Json(0LL)}});
      b["started"] = run.get("started");
      v.push_back(b);
    }
    v[k]["state"] = state;
    v[k]["updated"] = run.get("updated");
    if (!run.get("component").str().empty()) v[k]["kind"] = "component";
    Json abis = Json::object();   // of the manifests of one ABI, the largest: they hold each other
    for (const auto& m : run.get("manifests").arr()) {
      const std::string abi = m.get("abi").str();
      if (abi.empty() || abis.get(abi).get("total").as_int() >= m.get("targets").as_int()) continue;
      abis[abi] = Json(Json::Obj{{"total", m.get("targets")}, {"done", m.get("built")}, {"running", m.get("running")}, {"failed_count", m.get("failed")}});
    }
    if (!abis.obj().empty()) v[k]["abis"] = abis;
  }
  std::stable_sort(v.begin(), v.end(), [](const Json& a, const Json& b) {
    const bool ar = a.get("state").str() == "running", br = b.get("state").str() == "running";
    if (ar != br) return ar;
    return std::max(a.get("started").as_double(), a.get("updated").as_double()) > std::max(b.get("started").as_double(), b.get("updated").as_double());
  });
  out["builds"] = Json(Json::Arr(v));
  return out;
}

Json FleetService::run_dag(const Json& run, const std::string& abi, const std::string& focus, size_t max_nodes, bool with_built) {
  auto fail = [](const std::string& why) { return Json(Json::Obj{{"ok", Json(false)}, {"error", Json(why)}}); };
  std::string ledger_path = drv::release::ledger_path_for(run.get("report").str());
  const std::string ledger = read_all(ledger_path);
  if (ledger.empty()) return fail("this run's record of built nodes is not on this host");
  const std::string dir = o_.graph_dir.empty() ? drv::release::graph_cache_dir() : o_.graph_dir;
  std::string file = run.get("graph_files").get(abi).str();
  std::shared_ptr<const std::map<std::string, std::set<std::string>>> g;
  bool guessed = false;
  // A build of named components keeps no graph of its own: it is the components it was asked for and what they depend on. A built component
  // has its dependencies built too, though the ledger names only the components.
  const auto& manifests = run.get("manifests").arr();
  bool named = !manifests.empty();
  for (const auto& m : manifests) named = named && m.get("name").str() == "targets";
  std::set<std::string> asked, done;
  std::string note;
  if (named) {
    std::string err;
    const auto x = builds_.index(&err);
    if (!x) return fail(err);
    std::set<std::string> wanted = dag::labels_in(ledger, abi);
    const std::string component = run.get("component").str();   // "//a:b" or "//a:b +N"
    if (!component.empty()) wanted.insert(component.substr(0, component.find(' ')));
    std::set<std::string> built_roots;
    const auto built = dag::built_in(ledger, abi);
    for (const auto& i : x->items) {
      if (wanted.count(i.label)) asked.insert(i.label);
      if (built.count(i.label)) built_roots.insert(i.label);
    }
    const auto shown = query::with_dependencies(*x, asked);
    const auto with = query::with_dependencies(*x, built_roots);
    done.insert(with.begin(), with.end());
    auto deps = std::make_shared<std::map<std::string, std::set<std::string>>>();
    for (const auto& i : x->items)
      if (shown.count(i.label)) (*deps)[i.label] = std::set<std::string>(i.deps.begin(), i.deps.end());
    for (const auto& w : wanted) {   // a kernel, say, is not among the listed components: its targets are still shown, without what they depend on
      if (asked.count(w)) continue;
      (*deps)[w];
      asked.insert(w);
      note = "some of these targets are not in the component list, so what they depend on is not drawn";
      if (built.count(w)) done.insert(w);
    }
    if (deps->empty()) return fail("this run has not recorded what it is building yet");
    g = deps;
  }
  if (!g && !file.empty() && file.rfind(dir + "/", 0) == 0) g = graph_file(file);
  if (!g) {   // a run made by a driver that did not say where its graph is: the cached graph that holds most of what the run built
    const auto built = dag::built_in(ledger, abi);
    std::vector<std::string> files;
    if (DIR* d = opendir(dir.c_str())) {
      while (dirent* e = readdir(d)) {
        const std::string n = e->d_name;
        if (n.rfind("graph-", 0) == 0 && n.size() > 4 && n.compare(n.size() - 4, 4, ".tsv") == 0) files.push_back(dir + "/" + n);
      }
      closedir(d);
    }
    size_t best = 0, best_size = 0;
    for (const auto& path : files) {
      auto x = graph_file(path);
      if (!x) continue;
      size_t hit = 0;
      for (const auto& b : built) hit += x->count(b);
      if (hit > best || (hit == best && hit && x->size() < best_size)) { best = hit; best_size = x->size(); g = x; guessed = true; }
    }
  }
  if (!g) return fail("no dependency graph of this run is cached on this host");
  std::set<std::string> running;
  const std::string id = run.get("run_id").str();
  if (run.get("live").as_bool(false)) {
    const Json tasks = model_->tasks_json({{"state", "running"}, {"limit", "2000"}});
    for (const auto& t : tasks.get("tasks").arr()) {
      if (t.get("labels").get("build").str() != id) continue;
      for (const auto& a : t.get("args").arr()) {
        std::istringstream words(a.str());
        for (std::string w; words >> w;) {
          while (!w.empty() && (w.back() == ';' || w.back() == '\'')) w.pop_back();
          if (g->count(w)) running.insert(w);
        }
      }
    }
  }
  size_t built = 0;
  dag::Graph rest = dag::remaining(*g, ledger, abi, running, true, &built);
  built = 0;
  for (auto& kv : rest.state) {
    if (done.count(kv.first)) kv.second = "built";
    if (kv.second == "built") built++;
  }
  // Only what is left to build, unless asked for all of it or nothing is left: a finished run still has a graph to look at.
  const bool all = with_built || built == rest.deps.size();
  if (!all)
    for (auto it = rest.state.begin(); it != rest.state.end();) {
      if (it->second != "built") { ++it; continue; }
      rest.deps.erase(it->first);
      it = rest.state.erase(it);
    }
  for (const auto& a : asked) if (rest.deps.count(a)) rest.selected.insert(a);
  Json out = dag::aggregate(rest, focus, max_nodes);
  out["ok"] = true;
  out["built"] = static_cast<long long>(built);
  out["graph_nodes"] = static_cast<long long>(g->size());
  out["inferred"] = guessed;
  if (!note.empty()) out["note"] = note;
  return out;
}

Response FleetService::dag_response(const Request& rq) {
  auto arg = [&](const char* k) { auto it = rq.query.find(k); return it == rq.query.end() ? std::string() : it->second; };
  auto fail = [](const std::string& why) { return json_resp(200, Json(Json::Obj{{"ok", Json(false)}, {"error", Json(why)}})); };
  const std::string focus = arg("focus");
  if (focus.size() > 400) return err_resp(400, "no such place");
  const long long n = atoll(arg("max").c_str());
  const size_t max_nodes = n > 0 ? static_cast<size_t>(std::min(std::max(n, 10LL), 400LL)) : 90;
  if (arg("source") == "run") {
    const std::string id = arg("run");
    const Json runs = runs_json();   // named: a range-for over a temporary's member would dangle
    for (const auto& run : runs.arr())
      if (run.get("run_id").str() == id) {
        std::string abi = arg("abi");
        bool has = false;   // an architecture the run does not build is answered with one it does
        for (const auto& m : run.get("manifests").arr()) has = has || m.get("abi").str() == abi;
        if (!has && !run.get("manifests").arr().empty()) abi = run.get("manifests").arr()[0].get("abi").str();
        if (abi != "amd64" && abi != "aarch64") return fail("choose an architecture");
        Json o = run_dag(run, abi, focus, max_nodes, arg("built") == "1");
        o["abi"] = abi;
        return json_resp(200, o);
      }
    return fail("no such run");
  }
  std::string err;
  const auto x = builds_.index(&err);
  if (!x) return fail(err);
  std::set<std::string> selected;
  std::vector<std::string> notes;
  if (!builds_.select(*x, arg("q"), &selected, &notes, &err)) return fail(err);
  const std::set<std::string> shown = query::with_dependencies(*x, selected);
  dag::Graph g;
  for (const auto& i : x->items)
    if (shown.count(i.label)) g.deps[i.label] = std::set<std::string>(i.deps.begin(), i.deps.end());
  if (!arg("q").empty() && arg("q") != "*") g.selected = selected;
  Json o = dag::aggregate(g, focus, max_nodes);
  o["ok"] = true;
  o["matched"] = static_cast<long long>(selected.size());
  return json_resp(200, o);
}

// GET /api/tasklog?worker=W&id=ID[&all=1]: the end of a task's log, or all of it, from the worker that holds it.
Response FleetService::task_log(const Request& rq) {
  auto arg = [&](const char* k) { auto it = rq.query.find(k); return it == rq.query.end() ? std::string() : it->second; };
  WorkerEntry e;
  const std::string id = arg("id");
  if (!plain_name(id) || !model_->endpoint_of(arg("worker"), &e)) return err_resp(404, "no such task");
  FarmClient c(e.endpoint, read_first_line(e.token_file), 20);
  long long skipped = 0;
  Reply r = arg("all") == "1" ? c.log_all(id) : c.log_tail(id, 256 * 1024, &skipped);
  if (!r.ok()) return err_resp(r.unreachable() ? 503 : r.status, r.unreachable() ? r.transport_error : "no such task");
  Response out;
  out.ctype = "text/plain; charset=utf-8";
  out.body = r.raw;
  out.headers["Cache-Control"] = "no-store";
  out.headers["X-Content-Type-Options"] = "nosniff";
  out.headers["X-Log-Skipped"] = std::to_string(skipped);
  if (arg("all") == "1") out.headers["Content-Disposition"] = "attachment; filename=\"" + id + ".log\"";
  return out;
}

Json FleetService::action(const Json& b) {
  Json o = Json::object();
  std::string worker = b.get("worker").str(), op = b.get("op").str(), id = b.get("id").str();
  WorkerEntry e;
  if (!model_->endpoint_of(worker, &e)) { o["ok"] = false; o["error"] = "no such worker"; return o; }
  FarmClient c(e.endpoint, read_first_line(e.token_file), 5);
  Reply r;
  if ((op == "cancel" || op == "rm") && !plain_name(id)) { o["ok"] = false; o["error"] = "no such task"; return o; }
  if (op == "cancel") r = c.cancel(id);
  else if (op == "rm") r = c.remove(id);
  else if (op == "drain" || op == "undrain") r = c.call("POST", "/v1/" + op);
  else { o["ok"] = false; o["error"] = "unknown operation"; return o; }
  o["ok"] = r.ok();
  o["status"] = r.status;
  if (!r.ok()) o["error"] = r.unreachable() ? r.transport_error : r.body.get("message").str("refused");
  return o;
}

Response FleetService::stream_response(const Request&) {
  if (static_cast<size_t>(sse_.fetch_add(1)) >= o_.max_sse) {   // counted here, before the stream runs, so a burst cannot all pass the check
    sse_--;
    Response r = err_resp(503, "too many browsers on /events"); r.headers["Retry-After"] = "10"; return r;
  }
  Response r;
  r.ctype = "text/event-stream";
  r.headers["X-Accel-Buffering"] = "no";
  r.stream = [this](const std::function<bool(const std::string&)>& write) {
    long long last = -1;
    double last_send = 0, last_io = mono();
    if (write("retry: 3000\n\n")) {
      while (!stop_) {
        double t = mono();
        long long rev = model_->revision();
        if (last < 0 || (rev != last && t - last_send >= 1.0) || t - last_send >= 5.0) {
          Json o = Json::object();
          o["fleet"] = model_->fleet_json();
          o["fleet"]["controls"] = o_.controls; o["fleet"]["title"] = o_.title; o["fleet"]["publish"] = o_.allow_publish;
          o["builds"] = builds_view();
          o["tasks"] = model_->tasks_json({{"limit", "400"}});
          if (!write("event: snapshot\ndata: " + o.dump() + "\n\n")) break;
          last = rev; last_send = last_io = mono();
        } else if (t - last_io >= 15) {
          if (!write(": ping\n\n")) break;
          last_io = t;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(200));
      }
    }
    sse_--;
  };
  return r;
}

Response FleetService::handle(const Request& rq) {
  const std::string& p = rq.path;
  if (rq.method == "GET" && (p == "/" || p == "/index.html" || p == "/tasks" || p == "/builds" || p == "/components" || p == "/graph" || p.rfind("/worker/", 0) == 0 || p.rfind("/build/", 0) == 0)) {
    Response r;
    r.ctype = "text/html; charset=utf-8";
    r.body = ui_fleet_service_page();
    r.headers["Cache-Control"] = "no-store";
    return r;
  }
  if (rq.method == "GET" && p == "/events") return stream_response(rq);
  if (rq.method == "GET" && p == "/healthz") return json_resp(200, Json(Json::Obj{{"ok", Json(true)}}));
  if (rq.method == "GET" && p == "/metrics") {
    Response r;
    r.ctype = "text/plain; version=0.0.4; charset=utf-8";
    r.body = model_->metrics_text() + "# TYPE farmd_fleet_sse_clients gauge\nfarmd_fleet_sse_clients " + std::to_string(sse_.load()) + "\n";
    return r;
  }
  if (rq.method == "GET" && p == "/api/fleet") {
    Json j = model_->fleet_json();
    j["controls"] = o_.controls; j["title"] = o_.title; j["publish"] = o_.allow_publish;
    return json_resp(200, j);
  }
  if (rq.method == "GET" && p == "/api/tasks") {
    std::map<std::string, std::string> f;
    for (const auto& kv : rq.query) f[kv.first] = kv.second;
    return json_resp(200, model_->tasks_json(f));
  }
  if (rq.method == "GET" && p == "/api/builds") return json_resp(200, builds_view());
  if (rq.method == "GET" && p.rfind("/api/builds/", 0) == 0) {
    const Json all = builds_view();   // what the run says of itself, as in the list
    for (const auto& b : all.get("builds").arr())
      if (b.get("name").str() == p.substr(12)) return json_resp(200, b);
    Json b = model_->build_json(url_decode(p.substr(12)));
    return b.is_null() ? err_resp(404, "no such build") : json_resp(200, b);
  }
  if (rq.method == "GET" && (p.rfind("/api/worker/", 0) == 0 || p.rfind("/api/fleet/worker/", 0) == 0)) {
    Json w = model_->worker_json(url_decode(p.substr(p[5] == 'w' ? 12 : 18)));
    if (w.is_null()) return err_resp(404, "no such worker");
    w["controls"] = o_.controls;
    return json_resp(200, w);
  }
  if (rq.method == "GET" && p == "/.well-known/farmd-fleet") {
    Json o = Json::object();
    std::string host = rq.header("host");
    o["service"] = "farmd-fleet"; o["title"] = o_.title; o["version"] = kVersion; o["read_only"] = !o_.controls; o["workers"] = static_cast<long long>(model_->names().size());
    o["mode"] = "events"; o["api"] = "/api/fleet"; o["events"] = "/events";
    if (!host.empty()) o["url"] = "http://" + host + "/";
    return json_resp(200, o);
  }
  auto arg = [&](const char* k) { auto it = rq.query.find(k); return it == rq.query.end() ? std::string() : it->second; };
  if (rq.method == "GET" && p == "/api/components") {
    const long long limit = atoll(arg("limit").c_str());
    const long long offset = atoll(arg("offset").c_str());
    std::vector<std::string> parts;   // one expression to a line
    { std::istringstream is(arg("parts")); for (std::string l; parts.size() < 60 && std::getline(is, l);) parts.push_back(l); }
    return json_resp(200, builds_.components(arg("q"), offset > 0 ? static_cast<size_t>(offset) : 0, limit > 0 ? static_cast<size_t>(std::min(limit, 2000LL)) : 200,
                                             o_.controls && arg("refresh") == "1", parts));
  }
  if (rq.method == "GET" && p == "/api/values") {
    auto arg = [&](const char* k) { auto it = rq.query.find(k); return it == rq.query.end() ? std::string() : it->second; };
    return json_resp(200, builds_.values(arg("prop"), arg("q").substr(0, 200), 300));
  }
  if (rq.method == "GET" && p == "/api/uibuilds") return json_resp(200, builds_.list());
  const Json needs_token(Json::Obj{{"ok", Json(false)}, {"error", Json(o_.controls ? "this needs the controls token" : "controls are off; start with --controls")}});
  if (rq.method == "GET" && p.rfind("/api/uibuilds/", 0) == 0) {
    std::string id = p.substr(14), what;
    const size_t slash = id.find('/');
    if (slash != std::string::npos) { what = id.substr(slash + 1); id.resize(slash); }
    const bool full = arg("full") == "1";
    if (what.empty() && !full) {   // the steps: as open as the rest of the page; what recipes print needs the token
      Json b = builds_.get(id, 400, false);
      if (!authorized(rq)) b["log_tail"] = "";
      return json_resp(200, b);
    }
    if (!authorized(rq)) return json_resp(o_.controls ? 401 : 403, needs_token);
    if (what.empty()) return json_resp(200, builds_.get(id, 2000, true));
    Response r;
    r.headers["Cache-Control"] = "no-store";
    r.headers["X-Content-Type-Options"] = "nosniff";
    if (what == "log") {
      r.ctype = "text/plain; charset=utf-8";
      r.body = builds_.log_text(id);
      if (r.body.empty()) return err_resp(404, "no such build");
      r.headers["Content-Disposition"] = "attachment; filename=\"" + id + ".log\"";
      return r;
    }
    std::string name;
    const std::string path = what == "package" ? builds_.package_path(id, &name) : "";
    if (path.empty()) return err_resp(404, "no such package");
    r.ctype = "application/gzip";
    r.body_file = path;
    r.headers["Content-Disposition"] = "attachment; filename=\"" + name + "\"";
    return r;
  }
  if (rq.method == "GET" && p == "/api/runs") return json_resp(200, Json(Json::Obj{{"ok", Json(true)}, {"runs", runs_json()}}));
  if (rq.method == "GET" && p == "/api/dag") return dag_response(rq);
  if (rq.method == "GET" && p == "/api/tasklog") return authorized(rq) ? task_log(rq) : json_resp(o_.controls ? 401 : 403, needs_token);
  if (rq.method == "POST" && (p == "/api/ticket" || p == "/api/cancelbuild")) {
    if (!authorized(rq)) return json_resp(o_.controls ? 401 : 403, needs_token);
    if (p == "/api/ticket") return ticket(rq);
    Json b;
    std::string err;
    if (!Json::parse(rq.body, &b, &err)) return json_resp(400, Json(Json::Obj{{"ok", Json(false)}, {"error", Json("bad JSON")}}));
    return json_resp(200, builds_.cancel(b.get("id").str()));
  }
  if (rq.method == "POST" && p == "/api/build") {   // starting a build is a control, like drain and cancel
    if (!o_.controls) return json_resp(403, Json(Json::Obj{{"ok", Json(false)}, {"error", Json("controls are off; start with --controls")}}));
    if (!o_.controls_token.empty() && !bearer_ok(rq.header("authorization"), o_.controls_token))
      return json_resp(401, Json(Json::Obj{{"ok", Json(false)}, {"error", Json("controls need the controls token")}}));
    if (rq.header("content-type").find("application/json") != 0) return json_resp(415, Json(Json::Obj{{"ok", Json(false)}, {"error", Json("send JSON")}}));
    Json b;
    std::string err;
    if (!Json::parse(rq.body, &b, &err)) return json_resp(400, Json(Json::Obj{{"ok", Json(false)}, {"error", Json("bad JSON")}}));
    return json_resp(200, builds_.start(b));
  }
  if (rq.method == "POST" && p == "/api/action") {
    if (!o_.controls) return json_resp(403, Json(Json::Obj{{"ok", Json(false)}, {"error", Json("controls are off; start with --controls")}}));
    if (!o_.controls_token.empty() && !bearer_ok(rq.header("authorization"), o_.controls_token))
      return json_resp(401, Json(Json::Obj{{"ok", Json(false)}, {"error", Json("controls need the controls token")}}));
    Json b;
    std::string err;
    if (!Json::parse(rq.body, &b, &err)) return json_resp(400, Json(Json::Obj{{"ok", Json(false)}, {"error", Json("bad JSON")}}));
    return json_resp(200, action(b));
  }
  if (p.rfind("/v1/builds/", 0) == 0 && (rq.method == "POST" || rq.method == "PUT" || rq.method == "DELETE")) {
    // Build progress published by a driver (farmctl build ports, release builds): data for the page, never a control. Off unless asked for.
    if (!o_.allow_publish) return err_resp(403, "publishing is off; start farmd-fleet with --allow-publish or --publish-token-file");
    if (!o_.publish_token.empty() && !bearer_ok(rq.header("authorization"), o_.publish_token)) return err_resp(401, "publishing needs the publish token");
    std::string name = url_decode(p.substr(11));
    if (rq.method == "DELETE") return model_->delete_build(name) ? json_resp(200, Json(Json::Obj{{"ok", Json(true)}})) : err_resp(404, "no such published build");
    Json b;
    std::string err;
    if (!Json::parse(rq.body.empty() ? "{}" : rq.body, &b, &err)) return err_resp(400, "body is not JSON");
    if (!model_->publish_build(name, b, &err)) return err_resp(400, err);
    return json_resp(200, Json(Json::Obj{{"ok", Json(true)}}));
  }
  return err_resp(404, "not found");
}

}  // namespace farmd
