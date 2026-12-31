// SPDX-License-Identifier: BSD-2-Clause
#include "fleet_service.hpp"

#include <sys/stat.h>

#include <algorithm>
#include <chrono>
#include <cstring>
#include <fstream>

#include "client.hpp"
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
Json FleetService::action(const Json& b) {
  Json o = Json::object();
  std::string worker = b.get("worker").str(), op = b.get("op").str(), id = b.get("id").str();
  WorkerEntry e;
  if (!model_->endpoint_of(worker, &e)) { o["ok"] = false; o["error"] = "no such worker"; return o; }
  FarmClient c(e.endpoint, read_first_line(e.token_file), 5);
  Reply r;
  if (op == "cancel" && !id.empty()) r = c.cancel(id);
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
          o["builds"] = model_->builds_json();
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
  if (rq.method == "GET" && (p == "/" || p == "/index.html" || p == "/tasks" || p == "/builds" || p == "/components" || p.rfind("/worker/", 0) == 0 || p.rfind("/build/", 0) == 0)) {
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
  if (rq.method == "GET" && p == "/api/builds") return json_resp(200, model_->builds_json());
  if (rq.method == "GET" && p.rfind("/api/builds/", 0) == 0) {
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
    return json_resp(200, builds_.components(arg("q"), limit > 0 ? static_cast<size_t>(std::min(limit, 2000LL)) : 500, o_.controls && arg("refresh") == "1"));
  }
  if (rq.method == "GET" && p == "/api/uibuilds") return json_resp(200, builds_.list());
  if (rq.method == "GET" && p.rfind("/api/uibuilds/", 0) == 0) return json_resp(200, builds_.get(p.substr(14)));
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
