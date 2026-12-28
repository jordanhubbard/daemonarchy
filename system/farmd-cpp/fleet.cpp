// SPDX-License-Identifier: BSD-2-Clause
#include "fleet.hpp"

#include <sys/stat.h>
#include <sys/utsname.h>

#include <algorithm>
#include <cstring>
#include <ctime>
#include <fstream>
#include <set>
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
  if (a.size() >= 24) {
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

namespace {
long long file_stamp(const std::string& p) {
  struct stat st;
  return ::stat(p.c_str(), &st) == 0 ? static_cast<long long>(st.st_mtime) * 1000000000LL + static_cast<long long>(st.st_mtim.tv_nsec) : -1;
}
bool parse_registry(const Json& j, std::vector<WorkerEntry>* out, std::string* err) {
  out->clear();
  for (const auto& w : j.get("workers").arr()) {
    WorkerEntry e;
    e.name = w.get("name").str(); e.endpoint = w.get("endpoint").str(); e.token_file = w.get("token_file").str(); e.note = w.get("note").str();
    e.pin = w.get("pin").as_bool();
    if (e.name.empty() || e.endpoint.empty()) { *err = "every worker needs a name and an endpoint"; return false; }
    out->push_back(e);
  }
  if (out->empty()) { *err = "the registry lists no workers"; return false; }
  return true;
}
bool static_env() { const char* e = getenv("FARMD_FLEET_STATIC"); return e && *e && std::string(e) != "0"; }
}  // namespace

bool Fleet::load(const std::string& path, std::string* err) {
  Json j;
  if (!load_config_file(path, &j, err)) return false;
  std::vector<WorkerEntry> ws;
  if (!parse_registry(j, &ws, err)) return false;
  if (j.has("discover")) discovery.enabled = j.get("discover").as_bool(true);
  if (j.get("token_file").is_string()) discovery.token_file = j.get("token_file").str();
  if (j.has("discover_ttl")) discovery.ttl = j.get("discover_ttl").as_double(discovery.ttl);
  if (j.has("forget_after")) discovery.forget_after = j.get("forget_after").as_double(discovery.forget_after);
  std::lock_guard<std::mutex> g(st_->mu);
  st_->base = ws; st_->view = ws; st_->file_n = ws.size();
  st_->path = path; st_->mtime = file_stamp(path); st_->refreshed = -1e18;
  return true;
}

void Fleet::add(const WorkerEntry& w) {
  std::lock_guard<std::mutex> g(st_->mu);
  st_->base.push_back(w); st_->view.push_back(w);
}

void Fleet::set_workers(std::vector<WorkerEntry> w) {
  std::lock_guard<std::mutex> g(st_->mu);
  st_->base = w; st_->view = std::move(w); st_->file_n = 0; st_->path.clear();
}

void Fleet::set_note(const std::string& name, const std::string& note) {
  std::lock_guard<std::mutex> g(st_->mu);
  for (auto& w : st_->base) if (w.name == name) w.note = note;
  for (auto& w : st_->view) if (w.name == name) w.note = note;
}

std::vector<WorkerEntry> Fleet::workers() const {
  refresh(false);
  std::lock_guard<std::mutex> g(st_->mu);
  return st_->view;
}

bool Fleet::find(const std::string& name, WorkerEntry* out) const {
  std::lock_guard<std::mutex> g(st_->mu);
  for (const auto& w : st_->view) if (w.name == name) { *out = w; return true; }
  return false;
}

namespace {
struct MeshView { std::string endpoint, state; long long inc = -1, hb = -1; };
int rank_state(const std::string& s) { return s == "alive" ? 2 : s == "suspect" ? 1 : 0; }

// One seed's view of the mesh: {name -> member}. An empty result when the seed does not answer or runs no mesh.
std::map<std::string, MeshView> mesh_of(const WorkerEntry& seed, const std::string& default_token, int timeout) {
  std::map<std::string, MeshView> out;
  FarmClient c(seed.endpoint, read_first_line(seed.token_file.empty() ? default_token : seed.token_file), timeout);
  Reply r = c.call("GET", "/v1/mesh/members");
  if (!r.ok()) return out;
  for (const auto& m : r.body.get("members").arr()) {
    MeshView v;
    v.endpoint = m.get("endpoint").str(); v.state = m.get("state").str(); v.inc = m.get("inc").as_int(); v.hb = m.get("hb").as_int();
    if (!m.get("name").str().empty()) out[m.get("name").str()] = v;
  }
  return out;
}
}  // namespace

bool Fleet::refresh(bool force) const {
  std::vector<WorkerEntry> base, prior;
  std::map<std::string, Seen> seen;
  std::string path;
  long long stamp = 0;
  size_t file_n = 0;
  double t = now();
  {
    std::lock_guard<std::mutex> g(st_->mu);
    if (st_->busy) return false;
    if (force ? t - st_->forced < discovery.min_retry : t - st_->refreshed < discovery.ttl) return false;
    st_->busy = true; st_->refreshed = t;
    if (force) st_->forced = t;
    base = st_->base; prior = st_->view; seen = st_->seen; path = st_->path; stamp = st_->mtime; file_n = st_->file_n;
  }
  // hot add and remove: the registry file changed (farmctl fleet join/leave, an editor)
  if (!path.empty()) {
    long long now_stamp = file_stamp(path);
    if (now_stamp != stamp && now_stamp >= 0) {
      Json j;
      std::string err;
      std::vector<WorkerEntry> ws;
      if (load_config_file(path, &j, &err) && parse_registry(j, &ws, &err)) {
        std::vector<WorkerEntry> nb = ws;
        for (size_t i = file_n; i < base.size(); i++) nb.push_back(base[i]);
        base = nb; file_n = ws.size(); stamp = now_stamp;
      }
    }
  }
  const bool off = !discovery.enabled || static_env();
  std::vector<WorkerEntry> view;
  if (off) {
    view = base;
  } else {
    // 1. every reachable seed's mesh view, merged: the newest incarnation of a member gives its endpoint, the best state anyone reports stands
    std::vector<WorkerEntry> seeds = prior;
    for (const auto& b : base) { bool have = false; for (const auto& s : seeds) have = have || s.endpoint == b.endpoint; if (!have) seeds.push_back(b); }
    std::vector<std::map<std::string, MeshView>> got(seeds.size());
    {
      std::vector<std::thread> th;
      for (size_t i = 0; i < seeds.size(); i++) th.emplace_back([&, i] { got[i] = mesh_of(seeds[i], discovery.token_file, discovery.probe_timeout); });
      for (auto& x : th) x.join();
    }
    std::map<std::string, MeshView> mesh;
    for (const auto& g : got)
      for (const auto& kv : g) {
        auto it = mesh.find(kv.first);
        if (it == mesh.end()) { mesh[kv.first] = kv.second; continue; }
        MeshView& m = it->second;
        if (kv.second.inc > m.inc || (kv.second.inc == m.inc && kv.second.hb > m.hb)) { m.inc = kv.second.inc; m.hb = kv.second.hb; if (!kv.second.endpoint.empty()) m.endpoint = kv.second.endpoint; }
        if (rank_state(kv.second.state) > rank_state(m.state)) m.state = kv.second.state;
      }
    // 2. the candidates of every worker: its registry endpoint (the override), where it was last reached, where the mesh says it is
    struct Job { WorkerEntry w; bool in_registry = false; std::vector<std::string> cands; std::string found; };
    std::vector<Job> jobs;
    auto prior_of = [&](const std::string& n) -> const WorkerEntry* { for (const auto& p : prior) if (p.name == n) return &p; return nullptr; };
    auto push = [](Job& j, const std::string& ep) { if (!ep.empty() && std::find(j.cands.begin(), j.cands.end(), ep) == j.cands.end()) j.cands.push_back(ep); };
    std::set<std::string> names;
    for (const auto& b : base) {
      if (!names.insert(b.name).second) continue;
      Job j; j.w = b; j.in_registry = true;
      push(j, b.endpoint);
      if (!b.pin) {
        if (const WorkerEntry* p = prior_of(b.name)) push(j, p->endpoint);
        auto m = mesh.find(b.name);
        if (m != mesh.end()) push(j, m->second.endpoint);
      }
      jobs.push_back(j);
    }
    for (const auto& kv : mesh) {
      if (!names.insert(kv.first).second) continue;
      Job j; j.w.name = kv.first; j.w.token_file = discovery.token_file;
      if (const WorkerEntry* p = prior_of(kv.first)) push(j, p->endpoint);
      push(j, kv.second.endpoint);
      jobs.push_back(j);
    }
    for (const auto& p : prior) {   // found through the mesh earlier, not in any view now (the seeds that knew it are down): keep trying it
      auto sn = seen.find(p.name);
      if (sn == seen.end() || !sn->second.in_mesh) continue;   // a registry entry that was removed from the file is gone
      if (!names.insert(p.name).second) continue;
      Job j; j.w = p; push(j, p.endpoint);
      jobs.push_back(j);
    }
    // 3. the first candidate that answers HTTP wins, whatever gossip says about the worker
    {
      std::vector<std::thread> th;
      for (auto& j : jobs)
        th.emplace_back([&, pj = &j] {
          for (const auto& ep : pj->cands) {
            FarmClient c(ep, read_first_line(pj->w.token_file.empty() ? discovery.token_file : pj->w.token_file), discovery.probe_timeout);
            if (!c.status().unreachable()) { pj->found = ep; return; }
          }
        });
      for (auto& x : th) x.join();
    }
    std::set<std::string> taken;
    for (const auto& j : jobs) if (j.in_registry) taken.insert(j.found.empty() ? j.w.endpoint : j.found);
    for (auto& j : jobs) {
      Seen& s = seen[j.w.name];
      auto m = mesh.find(j.w.name);
      s.mesh_state = m == mesh.end() ? "" : m->second.state;
      if (m != mesh.end()) s.in_mesh = true;
      if (s.first == 0) s.first = t;
      if (!j.found.empty()) s.last_ok = t;
      if (!j.in_registry) {
        // only known from the mesh: an alias of a registry worker, a ghost that never answered, or one gone for good, is not listed
        if (!j.found.empty() && taken.count(j.found)) continue;
        bool listed = prior_of(j.w.name) != nullptr;
        if (j.found.empty() && !listed && (s.mesh_state == "dead" || s.mesh_state.empty())) continue;
        double last = s.last_ok > 0 ? s.last_ok : s.first;
        if (j.found.empty() && t - last > discovery.forget_after) { seen.erase(j.w.name); continue; }
        if (!j.found.empty()) taken.insert(j.found);
      }
      WorkerEntry e = j.w;
      if (!j.found.empty()) e.endpoint = j.found;
      else if (const WorkerEntry* p = prior_of(j.w.name)) e.endpoint = p->endpoint;   // none answered: keep where it was last reached
      if (e.endpoint.empty() && !j.cands.empty()) e.endpoint = j.cands.front();
      if (e.endpoint.empty()) continue;
      view.push_back(e);
    }
  }
  bool changed = view.size() != prior.size();
  for (size_t i = 0; !changed && i < view.size(); i++) changed = view[i].name != prior[i].name || view[i].endpoint != prior[i].endpoint;
  std::lock_guard<std::mutex> g(st_->mu);
  st_->base = base; st_->file_n = file_n; st_->mtime = stamp;
  // a note set meanwhile (set_note) stays
  for (auto& e : view) for (const auto& b : st_->base) if (b.name == e.name) e.note = b.note;
  st_->view = view; st_->seen = seen; st_->busy = false;
  return changed;
}

// A worker did not answer: look where else it may be (new address after a reboot, new name resolution, a different seed's view), at most
// every discovery.min_retry seconds. True when one of the named workers now has another endpoint.
bool Fleet::reresolve_failed(const std::vector<std::string>& names) const {
  std::vector<std::string> before;
  for (const auto& n : names) { WorkerEntry w; before.push_back(find(n, &w) ? w.endpoint : ""); }
  refresh(true);
  for (size_t i = 0; i < names.size(); i++) { WorkerEntry w; if (find(names[i], &w) && w.endpoint != before[i]) return true; }
  return false;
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
  std::vector<WorkerEntry> ws = workers();
  std::vector<Json> res(ws.size());
  {
    std::vector<std::thread> th;
    for (size_t i = 0; i < ws.size(); i++) th.emplace_back([&, i] { res[i] = query_worker(ws[i], timeout_s); });
    for (auto& t : th) t.join();
  }
  // refresh on connect failure: a worker that does not answer may have moved (reboot, new address); ask the mesh and probe again once
  std::vector<std::string> failed;
  for (size_t i = 0; i < ws.size(); i++) if (!res[i].get("reachable").as_bool()) failed.push_back(ws[i].name);
  if (!failed.empty()) {
    refresh(true);
    std::vector<WorkerEntry> w2 = workers();
    std::vector<Json> r2(w2.size());
    std::vector<std::thread> th;
    for (size_t i = 0; i < w2.size(); i++) {
      size_t old = ws.size();
      for (size_t k = 0; k < ws.size(); k++) if (ws[k].name == w2[i].name) old = k;
      if (old < ws.size() && res[old].get("reachable").as_bool()) { r2[i] = res[old]; continue; }
      if (old < ws.size() && ws[old].endpoint == w2[i].endpoint) { r2[i] = res[old]; continue; }
      th.emplace_back([&, i] { r2[i] = query_worker(w2[i], timeout_s); });
    }
    for (auto& t : th) t.join();
    res = r2;
  }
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
  std::vector<WorkerEntry> ws = workers();
  std::vector<Json> res(ws.size());
  std::vector<std::thread> th;
  for (size_t i = 0; i < ws.size(); i++)
    th.emplace_back([&, i] {
      WorkerEntry w = ws[i];
      Json r = query_worker(w, poll_timeout);
      if (!r.get("reachable").as_bool()) r = query_worker(w, poll_timeout);   // one immediate retry: a single dropped poll must not show
      if (!r.get("reachable").as_bool()) {
        // still nothing: the worker may have moved (reboot, new address). Ask the mesh and, if it is somewhere else now, poll it there at once.
        std::string was = w.endpoint;
        refresh(true);
        WorkerEntry w2;
        if (find(w.name, &w2) && w2.endpoint != was) r = query_worker(w2, poll_timeout);
      }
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
  return o;
}

Json Fleet::worker_detail(const std::string& name, int timeout_s) const {
  WorkerEntry w;
  if (find(name, &w)) { Json o = query_worker(w, timeout_s, true); o["controls"] = controls; return o; }
  return Json(Json::Obj{{"error", Json("no such worker")}});
}

Json Fleet::action(const std::string& worker, const std::string& op, const std::string& id) const {
  Json o = Json::object();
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
