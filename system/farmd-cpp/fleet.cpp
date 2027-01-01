// SPDX-License-Identifier: BSD-2-Clause
#include "fleet.hpp"

#include <regex>
#include <sys/utsname.h>

#include <algorithm>
#include <cstring>
#include <ctime>
#include <fstream>
#include <thread>

#include "client.hpp"
#include "config_file.hpp"
#include "release_progress.hpp"
#include "ui.hpp"
#include "version.hpp"

namespace farmd {
namespace {

std::string read_first_line(const std::string& path) {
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

std::string lower(std::string s) { for (auto& ch : s) ch = static_cast<char>(tolower(static_cast<unsigned char>(ch))); return s; }

bool secret_word(const std::string& k) {
  std::string l = lower(k);
  for (const char* w : {"token", "secret", "passw", "key", "auth", "credential", "bearer", "cookie", "session"})
    if (l.find(w) != std::string::npos) return true;
  return false;
}

// A release run's id is long and mixed, like an opaque secret, but it has a shape of its own: NAME-...-YYYYMMDD-HHMMSS (a named run) or
// build|release|world|ports-<12 hex of the commit>[-<pid>] (the driver's default).
bool run_id(const std::string& s) {
  static const std::regex id("(?:[a-z][a-z0-9]*(?:-[a-z0-9]+)*-20[0-9]{6}-[0-9]{4,6})|(?:(?:build|release|world|ports)-[0-9a-f]{12}(?:-[0-9]{1,10})?)");
  return s.size() <= 80 && std::regex_match(s, id);
}

}  // namespace

std::string redact_arg(const std::string& arg, const std::string& previous) {
  std::string a = arg;
  // the value of a flag that names a secret: `--token VALUE`
  if (previous.size() > 1 && previous[0] == '-' && secret_word(previous)) return "***";
  // KEY=VALUE where the key names a secret
  size_t eq = a.find('=');
  if (eq != std::string::npos && eq > 0 && secret_word(a.substr(0, eq))) return a.substr(0, eq + 1) + "***";
  std::string l = lower(a);
  if (l.find("bearer ") != std::string::npos || l.find("authorization:") != std::string::npos || l.find("authorization=") != std::string::npos) return "***";
  // credentials inside a URL
  size_t sch = a.find("://");
  if (sch != std::string::npos) {
    size_t at = a.find('@', sch + 3), slash = a.find('/', sch + 3);
    if (at != std::string::npos && (slash == std::string::npos || at < slash)) a = a.substr(0, sch + 3) + "***" + a.substr(at);
  }
  // well-known token prefixes, and long opaque strings (letters and digits, no path or dot)
  for (const char* p : {"ghp_", "gho_", "github_pat_", "glpat-", "xox", "akia", "sk-", "eyj", "pat_"})
    if (l.rfind(p, 0) == 0 && a.size() >= 16) return "***";
  if (a.size() >= 24 && !run_id(a) && !(a.rfind("build=", 0) == 0 && run_id(a.substr(6)))) {
    bool letter = false, digit = false, plain = true;
    for (unsigned char ch : a) {
      if (isalpha(ch)) letter = true; else if (isdigit(ch)) digit = true;
      else if (!strchr("+_=-", ch)) plain = false;
    }
    if (plain && letter && digit) return "***";
  }
  if (a.size() > 120) a = a.substr(0, 120) + "...";
  return a;
}

namespace {

// The few task fields the pages need. Nothing else of the task (environment, inputs, internals) leaves the worker's API.
Json safe_task(const Json& t) {
  Json o = Json::object();
  for (const char* k : {"id", "kind", "state", "client", "priority", "created", "started", "finished", "exit_code", "signal"}) if (t.has(k)) o[k] = t.get(k);
  Json args = Json::array();
  std::string prev;
  size_t n = 0;
  for (const auto& a : t.get("args").arr()) {
    if (++n > 16) { args.push("..."); break; }
    args.push(redact_arg(a.str(), prev));
    prev = a.str();
  }
  o["args"] = args;
  Json labels = Json::object();
  for (const auto& kv : t.get("labels").obj()) labels[kv.first] = secret_word(kv.first) ? Json("***") : Json(redact_arg(kv.second.str(), ""));
  o["labels"] = labels;
  std::string e = t.get("error").str();
  if (!e.empty()) o["error"] = redact_arg(e.substr(0, 200), "");
  return o;
}

Json query_worker(const WorkerEntry& w, int timeout_s, bool detail = false) {
  Json o = Json::object();
  o["name"] = w.name;
  if (!w.note.empty()) o["note"] = w.note;
  FarmClient c(w.endpoint, read_first_line(w.token_file), timeout_s);
  Reply st = c.status();
  if (!st.ok()) {
    o["reachable"] = false;
    o["error"] = st.unreachable() ? st.transport_error : "HTTP " + std::to_string(st.status);
    return o;
  }
  o["reachable"] = true;
  o["status"] = st.body;
  Reply caps = c.capabilities();
  if (caps.ok()) {
    o["os"] = caps.body.get("os"); o["arch"] = caps.body.get("arch"); o["node"] = caps.body.get("node");
    o["version"] = caps.body.get("farmd_version");
    o["resources"] = caps.body.get("resources");
    bool has_mesh = false;
    for (const auto& f : caps.body.get("features").arr()) has_mesh = has_mesh || f.str() == "mesh";
    if (has_mesh) {   // the node's own view of the mesh: peers by liveness and the jobs it owns
      Json m = Json::object();
      Reply mem = c.call("GET", "/v1/mesh/members");
      if (mem.ok()) {
        long long alive = 0, suspect = 0, dead = 0;
        for (const auto& p : mem.body.get("members").arr()) {
          if (p.get("name").str() == mem.body.get("self").str()) continue;
          std::string s = p.get("state").str();
          if (s == "alive") ++alive; else if (s == "suspect") ++suspect; else ++dead;
        }
        m["alive"] = alive; m["suspect"] = suspect; m["dead"] = dead;
        Reply jb = c.call("GET", "/v1/mesh/jobs?local=1");
        long long owned = 0;
        if (jb.ok())
          for (const auto& j : jb.body.get("jobs").arr()) {
            std::string st2 = j.get("state").str();
            if (j.get("owner").str() == mem.body.get("self").str() && st2 != "succeeded" && st2 != "failed" && st2 != "cancelled" && st2 != "retries-exhausted") ++owned;
          }
        m["owned"] = owned;
        o["mesh"] = m;
      }
    }
    if (detail) {
      Json cj = Json::object();
      cj["kinds"] = Json::array();
      for (const auto& k : caps.body.get("kinds").arr()) cj["kinds"].push(k.get("name"));
      cj["features"] = caps.body.get("features"); cj["limits"] = caps.body.get("limits"); cj["runner"] = caps.body.get("runner"); cj["auth"] = caps.body.get("auth");
      o["capabilities"] = cj;
    }
  }
  Json tasks = Json::array();
  for (const char* state : {"running", "queued"}) {
    Reply l = c.list(state, "", 200);
    if (l.ok()) for (const auto& t : l.body.get("tasks").arr()) tasks.push(safe_task(t));
  }
  o["tasks"] = tasks;
  if (detail) {
    Json recent = Json::array();
    for (const char* state : {"failed", "succeeded", "cancelled"}) {
      Reply l = c.list(state, "", 15);
      if (l.ok()) for (const auto& t : l.body.get("tasks").arr()) recent.push(safe_task(t));
    }
    o["recent"] = recent;
  }
  return o;
}

}  // namespace

double fleet_mean(const Json& u, const std::string& k) {
  const Json& m = u.get("mean_1m");
  return m.is_object() && m.get(k).is_number() ? m.get(k).as_double() : u.get(k).as_double();
}

double fleet_peak(const Json& u, const std::string& k) {
  const Json& n = u.get("now");
  return n.is_object() && n.get(k).is_number() ? n.get(k).as_double() : u.get(k).as_double();
}

std::string normalize_arch(const std::string& a) {
  if (a == "x86_64" || a == "amd64") return "amd64";
  if (a == "arm64" || a == "aarch64") return "aarch64";
  return a;
}

std::vector<Candidate> rank_workers(const Json& snapshot, const PlaceOptions& opt, std::vector<std::string>* skipped) {
  std::vector<Candidate> out;
  auto skip = [&](const std::string& n, const std::string& why) { if (skipped) skipped->push_back(n + ": " + why); };
  std::string want = normalize_arch(opt.arch);
  for (const auto& w : snapshot.get("workers").arr()) {
    std::string name = w.get("name").str();
    if (std::find(opt.exclude.begin(), opt.exclude.end(), name) != opt.exclude.end()) { skip(name, "excluded"); continue; }
    if (!w.get("reachable").as_bool()) { skip(name, "unreachable"); continue; }
    const Json& s = w.get("status");
    if (s.get("draining").as_bool()) { skip(name, "draining"); continue; }
    if (!s.get("accepting").as_bool(true)) { skip(name, "not accepting"); continue; }
    if (!want.empty() && normalize_arch(w.get("arch").str()) != want) { skip(name, "arch " + w.get("arch").str()); continue; }
    const Json& disk = w.get("resources").get("disk_free");
    if (disk.is_number() && disk.as_int() < opt.min_disk_free) { skip(name, "low disk"); continue; }
    long long qlen = s.get("backlog").get("length").as_int(), qmax = s.get("backlog").get("max").as_int();
    if (qmax > 0 && qlen >= qmax) { skip(name, "backlog full"); continue; }
    Candidate c;
    c.name = name;
    c.free_slots = s.get("max_running").as_int() - s.get("running").as_int() - qlen;
    c.cpu = fleet_mean(s.get("utilization"), "cpu"); c.mem = fleet_mean(s.get("utilization"), "mem");
    out.push_back(c);
  }
  std::stable_sort(out.begin(), out.end(), [](const Candidate& a, const Candidate& b) {
    if (a.free_slots != b.free_slots) return a.free_slots > b.free_slots;
    if (a.cpu != b.cpu) return a.cpu < b.cpu;
    if (a.mem != b.mem) return a.mem < b.mem;
    return a.name < b.name;
  });
  return out;
}

bool read_registry(const std::string& path, std::vector<WorkerEntry>* out, std::string* err) {
  Json j;
  if (!load_config_file(path, &j, err)) return false;
  std::vector<WorkerEntry> ws;
  for (const auto& w : j.get("workers").arr()) {
    WorkerEntry e;
    e.name = w.get("name").str(); e.endpoint = w.get("endpoint").str(); e.token_file = w.get("token_file").str(); e.note = w.get("note").str();
    if (e.name.empty() || e.endpoint.empty()) { *err = "every worker needs a name and an endpoint"; return false; }
    ws.push_back(e);
  }
  *out = std::move(ws);
  return true;
}

std::vector<WorkerEntry> merge_workers(const std::vector<WorkerEntry>& registry, const std::vector<WorkerEntry>& base,
                                       const std::map<std::string, std::string>& notes) {
  std::vector<WorkerEntry> out = registry;
  for (const auto& b : base) {
    bool found = false;
    for (auto& r : out)
      if (r.name == b.name) { found = true; if (r.note.empty()) r.note = b.note; }
    if (!found) out.push_back(b);
  }
  for (auto& w : out) { auto n = notes.find(w.name); if (n != notes.end()) w.note = n->second; }
  return out;
}

Fleet::WorkerSource registry_source(const std::string& registry_path, std::vector<WorkerEntry> base, std::map<std::string, std::string> notes) {
  return [registry_path, base, notes](std::vector<WorkerEntry>* out, std::string* err) {
    std::vector<WorkerEntry> reg;
    if (!registry_path.empty() && !read_registry(registry_path, &reg, err)) return false;
    *out = merge_workers(reg, base, notes);
    return true;
  };
}

bool Fleet::load(const std::string& path, std::string* err) {
  std::vector<WorkerEntry> ws;
  if (!read_registry(path, &ws, err)) return false;
  if (ws.empty()) { *err = "the registry lists no workers"; return false; }
  set_workers(std::move(ws));
  return true;
}

void Fleet::add(const WorkerEntry& w) { std::lock_guard<std::mutex> g(st_->wmu); workers_.push_back(w); }
void Fleet::set_workers(std::vector<WorkerEntry> w) { std::lock_guard<std::mutex> g(st_->wmu); workers_ = std::move(w); }
std::vector<WorkerEntry> Fleet::workers() const { std::lock_guard<std::mutex> g(st_->wmu); return workers_; }
void Fleet::set_source(WorkerSource s) { source_ = std::move(s); refresh(); }

void Fleet::refresh() const {
  if (!source_) return;
  std::vector<WorkerEntry> ws;
  std::string err;
  bool ok = source_(&ws, &err);
  {
    std::lock_guard<std::mutex> g(st_->wmu);
    st_->source_error = ok ? "" : err;
    if (ok) workers_ = ws;
  }
  if (!ok) return;
  std::lock_guard<std::mutex> g(st_->mu);   // forget the workers that left, so one that returns starts fresh
  for (auto it = st_->w.begin(); it != st_->w.end();) {
    bool known = false;
    for (const auto& w : ws) known = known || w.name == it->first;
    it = known ? std::next(it) : st_->w.erase(it);
  }
}

// bazel-remote's /status (disk tier) and, when it has /metrics, its S3-tier counters. Never fails the snapshot.
static Json query_cache(const std::string& url, int timeout_s) {
  Json o = Json::object();
  o["url"] = url;
  FarmClient c(url, "", timeout_s);
  Reply st = c.call("GET", "/status");
  if (!st.ok()) { o["reachable"] = false; return o; }
  o["reachable"] = true;
  o["curr_size"] = st.body.get("CurrSize"); o["max_size"] = st.body.get("MaxSize"); o["num_files"] = st.body.get("NumFiles");
  o["uncompressed_size"] = st.body.get("UncompressedSize");
  Reply mt = c.call("GET", "/metrics");
  if (mt.ok()) {
    auto val = [&](const char* name) -> long long {
      size_t p = mt.raw.find(std::string("\n") + name + " ");
      return p == std::string::npos ? -1 : atoll(mt.raw.c_str() + p + strlen(name) + 2);
    };
    long long h = val("bazel_remote_s3_cache_hits"), m = val("bazel_remote_s3_cache_misses");
    if (h >= 0 || m >= 0) {
      Json s3 = Json::object();
      s3["hits"] = std::max(0LL, h); s3["misses"] = std::max(0LL, m);
      o["s3"] = s3;
    }
  }
  return o;
}

Json Fleet::snapshot(int timeout_s) const {
  refresh();
  const std::vector<WorkerEntry> ws = workers();
  std::vector<Json> res(ws.size());
  std::vector<std::thread> th;
  for (size_t i = 0; i < ws.size(); i++) th.emplace_back([&, i] { res[i] = query_worker(ws[i], timeout_s); });
  for (auto& t : th) t.join();
  Json arr = Json::array();
  for (auto& r : res) arr.push(r);
  Json o = Json::object();
  o["workers"] = arr;
  Json cs = Json::array();
  for (const auto& u : caches) cs.push(query_cache(u, timeout_s));
  o["caches"] = cs;
  o["controls"] = controls;
  o["time"] = static_cast<long long>(time(nullptr));
  return o;
}

Json Fleet::monitor_snapshot() const {
  auto now = [this] { return clock ? clock() : static_cast<double>(time(nullptr)); };
  refresh();
  const std::vector<WorkerEntry> ws = workers();
  std::vector<Json> res(ws.size());
  std::vector<std::thread> th;
  for (size_t i = 0; i < ws.size(); i++)
    th.emplace_back([&, i] {
      const WorkerEntry& w = ws[i];
      Json r = query_worker(w, poll_timeout);
      if (!r.get("reachable").as_bool()) r = query_worker(w, poll_timeout);   // one immediate retry: a single dropped poll must not show
      double t = now();
      std::lock_guard<std::mutex> g(st_->mu);
      WState& s = st_->w[w.name];
      Json out;
      if (r.get("reachable").as_bool()) {
        s.fails = 0; s.last_ok = t;
        const Json& status = r.get("status");
        bool refusing = status.get("accepting").str() == "reject" && !status.get("draining").as_bool();
        if (refusing) { if (s.refusing_since < 0) s.refusing_since = t; } else s.refusing_since = -1;
        s.last_good = r;
        out = r;
        out["stale"] = 0LL;
      } else {
        if (s.fails == 0) s.first_fail = t;
        ++s.fails;
        double since = s.last_ok > 0 ? s.last_ok : s.first_fail;
        bool down = s.fails >= fail_polls && t - since > unreachable_after;
        if (!down && s.last_good.is_object()) {
          out = s.last_good;   // dimmed on the page, never blank
          out["stale"] = std::max(1LL, static_cast<long long>(t - s.last_ok + 0.5));
          out["stale_error"] = r.get("error");
        } else {
          out = r;
          if (down) { out["reachable"] = false; if (s.last_ok > 0) out["last_seen_ago"] = static_cast<long long>(t - s.last_ok); }
          else out["pending"] = true;   // no data yet and not failed long enough to say so
        }
        s.refusing_since = down ? -1 : s.refusing_since;
        out["stale"] = out.get("stale").is_number() ? out.get("stale") : Json(0LL);
      }
      out["fail_polls"] = static_cast<long long>(s.fails);
      double rf = s.refusing_since >= 0 ? t - s.refusing_since : 0;
      out["refusing_for"] = static_cast<long long>(rf);
      std::string state;
      if (!out.get("reachable").as_bool()) state = out.get("pending").as_bool() ? "connecting" : "unreachable";
      else {
        const Json& status = out.get("status");
        const Json& u = status.get("utilization");
        double busy = std::max({fleet_mean(u, "cpu"), fleet_mean(u, "mem"), fleet_mean(u, "io")});
        if (status.get("draining").as_bool()) state = "draining";
        else if (status.get("backlog").get("max").as_int() > 0 && status.get("backlog").get("length").as_int() >= status.get("backlog").get("max").as_int()) state = "full";
        else if (rf >= refuse_after) state = "overloaded";
        else if (busy > busy_above) state = "busy";
        else state = "accepting";
      }
      out["state"] = state;
      res[i] = out;
    });
  for (auto& t : th) t.join();
  Json arr = Json::array();
  for (auto& r : res) arr.push(r);
  Json o = Json::object();
  o["workers"] = arr;
  Json cs = Json::array();
  for (const auto& u : caches) cs.push(query_cache(u, std::min(poll_timeout, 5)));
  o["caches"] = cs;
  o["controls"] = controls;
  o["time"] = static_cast<long long>(time(nullptr));
  Json pol = Json::object();
  pol["poll_timeout"] = poll_timeout; pol["fail_polls"] = fail_polls; pol["unreachable_after"] = unreachable_after; pol["refuse_after"] = refuse_after;
  o["policy"] = pol;
  { std::lock_guard<std::mutex> g(st_->wmu); if (!st_->source_error.empty()) o["registry_error"] = st_->source_error; }
  return o;
}

Json Fleet::worker_detail(const std::string& name, int timeout_s) const {
  refresh();
  for (const auto& w : workers()) if (w.name == name) { Json o = query_worker(w, timeout_s, true); o["controls"] = controls; return o; }
  return Json(Json::Obj{{"error", Json("no such worker")}});
}

Json Fleet::action(const std::string& worker, const std::string& op, const std::string& id) const {
  Json o = Json::object();
  refresh();
  for (const auto& w : workers()) {
    if (w.name != worker) continue;
    FarmClient c(w.endpoint, read_first_line(w.token_file), 5);
    Reply r;
    if (op == "cancel" && !id.empty()) r = c.cancel(id);
    else if (op == "drain" || op == "undrain") r = c.call("POST", "/v1/" + op);
    else { o["ok"] = false; o["error"] = "unknown operation"; return o; }
    o["ok"] = r.ok();
    o["status"] = r.status;
    if (!r.ok()) o["error"] = r.unreachable() ? r.transport_error : r.body.get("message").str("refused");
    return o;
  }
  o["ok"] = false; o["error"] = "no such worker";
  return o;
}

Json Fleet::progress() const {
  drv::release::FeedOptions o;
  o.dirs = progress_dirs;
  o.files = progress_files;
  if (o.dirs.empty() && o.files.empty()) o.dirs.push_back(drv::release::default_progress_dir());
  return drv::release::load_progress(o, clock ? clock() : static_cast<double>(std::time(nullptr)));
}

Response Fleet::handle(const Request& rq) const {
  if (rq.method == "GET" && (rq.path == "/" || rq.path == "/index.html")) {
    Response r;
    r.ctype = "text/html; charset=utf-8";
    r.body = ui_fleet_page();
    r.headers["Cache-Control"] = "no-store";
    return r;
  }
  if (rq.method == "GET" && rq.path == "/api/fleet") return json_resp(200, monitor_snapshot());
  if (rq.method == "GET" && rq.path == "/api/progress") return json_resp(200, progress());
  if (rq.method == "GET" && rq.path == "/.well-known/farmd-fleet") {
    Json o = Json::object();
    std::string host = rq.header("host");
    o["service"] = "farmd-fleet"; o["title"] = title; o["version"] = kVersion; o["read_only"] = !controls; o["workers"] = static_cast<long long>(workers().size());
    if (!host.empty()) o["url"] = "http://" + host + "/";
    o["api"] = "/api/fleet";
    return json_resp(200, o);
  }
  if (rq.method == "GET" && rq.path.rfind("/worker/", 0) == 0) {
    Response r;
    r.ctype = "text/html; charset=utf-8";
    r.body = ui_worker_page();
    r.headers["Cache-Control"] = "no-store";
    return r;
  }
  if (rq.method == "GET" && rq.path.rfind("/api/fleet/worker/", 0) == 0) {
    Json d = worker_detail(rq.path.substr(18), poll_timeout);
    return json_resp(d.has("reachable") ? 200 : 404, d);
  }
  if (rq.method == "POST" && rq.path == "/api/fleet/action") {
    if (!controls) return json_resp(403, Json(Json::Obj{{"ok", Json(false)}, {"error", Json("controls are off; start with --controls")}}));
    if (!controls_token.empty() && rq.header("authorization") != "Bearer " + controls_token)
      return json_resp(401, Json(Json::Obj{{"ok", Json(false)}, {"error", Json("controls need the controls token")}}));
    Json b;
    std::string err;
    if (!Json::parse(rq.body, &b, &err)) return json_resp(400, Json(Json::Obj{{"ok", Json(false)}, {"error", Json("bad JSON")}}));
    return json_resp(200, action(b.get("worker").str(), b.get("op").str(), b.get("id").str()));
  }
  return json_resp(404, Json(Json::Obj{{"error", Json("not found")}}));
}

}  // namespace farmd
