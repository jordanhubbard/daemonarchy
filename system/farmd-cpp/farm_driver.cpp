// SPDX-License-Identifier: BSD-2-Clause
// `farmctl farm`: build farm driver, static partitioning of the monorepo targets over workers sharing a Bazel cache (was scripts/fleet/farm.py).
//
// This is not remote execution. Each worker builds and tests its own share with its own Bazel server and uploads unsigned results to the
// shared, unauthenticated, dev-only cache. Hosts, jump hosts, users and key paths come from an untracked local config (fleet/farm.example.json);
// nothing about them is stored in the repository.
#include <strings.h>
#include <unistd.h>

#include <algorithm>
#include <chrono>
#include <set>
#include <cstdarg>
#include <cmath>
#include <ctime>
#include <fstream>
#include <regex>
#include <sstream>
#include <condition_variable>
#include <set>
#include <thread>

#include "client.hpp"
#include "config_file.hpp"
#include "farm_args.hpp"
#include "farm_driver.hpp"
#include "farm_gc.hpp"
#include "scrape.hpp"

namespace farmd {
namespace drv {

namespace {
const char* kPathTail = "/usr/local/bin:/usr/bin:/bin:/usr/sbin:/sbin";

std::string tail(const std::string& s, size_t n) { return s.size() > n ? s.substr(s.size() - n) : s; }
std::string trim(const std::string& s) {
  size_t a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n");
  return a == std::string::npos ? "" : s.substr(a, b - a + 1);
}
std::vector<std::string> lines_of(const std::string& t) {
  std::vector<std::string> v;
  std::istringstream is(t);
  std::string l;
  while (std::getline(is, l)) v.push_back(l);
  return v;
}
std::vector<std::string> words_of(const std::string& t) {
  std::vector<std::string> v;
  std::istringstream is(t);
  std::string w;
  while (is >> w) v.push_back(w);
  return v;
}
std::string join(const std::vector<std::string>& v, const std::string& sep) {
  std::string o;
  for (size_t i = 0; i < v.size(); i++) o += (i ? sep : "") + v[i];
  return o;
}
std::string fmt(const char* f, ...) __attribute__((format(printf, 1, 2)));
std::string fmt(const char* f, ...) {
  char b[2048];
  va_list ap;
  va_start(ap, f);
  vsnprintf(b, sizeof b, f, ap);
  va_end(ap);
  return b;
}
std::string read_file(const std::string& p, bool* ok = nullptr) {
  std::ifstream f(p, std::ios::binary);
  if (ok) *ok = static_cast<bool>(f);
  std::stringstream s;
  s << f.rdbuf();
  return s.str();
}

class RealEnv : public Env {
 public:
  explicit RealEnv(const std::string& r) { repo = r; }
  ExecResult rsh(const Worker& w, const std::string& script, const std::string* in, int timeout_s) override {
    std::vector<std::string> av = w.ssh;
    av.push_back("sh -c " + sh_quote(script));
    return exec_capture(av, in, timeout_s);
  }
  FarmdReply farmd(const Worker& w, const std::string& method, const std::string& path, const std::string& body) override {
    FarmdReply o;
    if (w.farmd.empty()) { o.error = "the worker has no farmd endpoint"; return o; }
    Reply r = FarmClient(w.farmd, "", 60).call(method, path, body, body.empty() ? std::map<std::string, std::string>() : std::map<std::string, std::string>{{"Content-Type", "application/json"}});
    if (r.unreachable()) { o.error = r.transport_error; return o; }
    o.answered = true;
    o.status = r.status;
    o.body = r.raw;
    return o;
  }
  ExecResult git(const std::vector<std::string>& args, const std::string* in) override {
    std::vector<std::string> av = {"git", "-C", repo};
    av.insert(av.end(), args.begin(), args.end());
    return exec_capture(av, in);
  }
  ExecResult archive_to(const Worker& w, const std::string& commit, const std::string& script) override {
    int fd = -1;
    pid_t pid = spawn_stdout_pipe({"git", "-C", repo, "archive", commit}, &fd);
    if (pid < 0) { ExecResult r; r.err = "cannot start git archive"; return r; }
    std::vector<std::string> av = w.ssh;
    av.push_back("sh -c " + sh_quote(script));
    ExecResult r = exec_capture(av, nullptr, 0, fd);
    close(fd);
    int arc = reap(pid);
    if (arc != 0 && r.rc == 0) { r.rc = arc; r.err += "git archive failed"; }
    return r;
  }
  long long room(const Worker& w) override {
    if (w.farmd.empty()) return -1;
    Reply r = FarmClient(w.farmd, "", 8).status();   // a busy worker that cannot answer in 8 s is away for this round
    if (!r.ok() || !r.body.is_object()) return -1;
    if (r.body.get("accepting").str() == "reject") return 0;
    // What the worker will still take: its own advertised backlog limit less what is queued (farmd refuses with 503 beyond it and "reject" says it is
    // over its load threshold). A running task does not count: farmd starts queued tasks as its own load measurement allows.
    const Json& bl = r.body.get("backlog");
    if (r.body.get("draining").as_bool()) return 0;
    long long len = bl.get("length").as_int();
    // Up to the advertised limit, but never more than backlog_target queued: farmd starts a queued chunk only when its own load allows, and a deep queue on a
    // worker that is already saturated (several Bazel servers at once) only made it slow to answer and tied up chunks that another worker could build.
    return std::max(0LL, std::min(bl.get("max").as_int(32), std::max(1LL, w.backlog_target)) - len);
  }
  Submitted submit(const Worker& w, const std::string& key, long long wall, const std::string& lk, const std::string& lv, const std::string& script) override {
    return submit_prio(w, key, wall, lk, lv, script, 0);
  }
  Utilization utilization(const Worker& w) override {
    Utilization u;
    if (w.farmd.empty()) return u;
    Reply r = FarmClient(w.farmd, "", 8).status();
    if (!r.ok() || !r.body.is_object()) return u;
    const Json& j = r.body.get("utilization");
    if (j.get("disk").is_number()) u.disk = j.get("disk").as_double();
    if (j.get("mem").is_number()) u.mem = j.get("mem").as_double();
    if (j.get("cpu").is_number()) u.cpu = j.get("cpu").as_double();
    return u;
  }
  void cancel(const Worker& w, const std::string& id) override { FarmClient(w.farmd, "", 30).cancel(id); }
  Submitted submit_prio(const Worker& w, const std::string& key, long long wall, const std::string& lk, const std::string& lv, const std::string& script, int priority) override {
    return submit_labeled(w, key, wall, lk, lv, script, priority, {});
  }
  Submitted submit_labeled(const Worker& w, const std::string& key, long long wall, const std::string& lk, const std::string& lv, const std::string& script, int priority,
                           const std::map<std::string, std::string>& extra) override {
    return submit_requiring(w, key, wall, lk, lv, script, priority, extra, {});
  }
  Submitted submit_requiring(const Worker& w, const std::string& key, long long wall, const std::string& lk, const std::string& lv, const std::string& script, int priority,
                             const std::map<std::string, std::string>& extra, const std::vector<std::string>& packages) override {
    Submitted s;
    ensure_watch(w);
    Json spec = Json::object();
    spec["kind"] = "sh";
    spec["args"] = Json(Json::Arr{Json(script)});
    Json res = Json::object();
    res["wall_seconds"] = wall;
    long long disk = chunk_disk_bytes(w, advertised_disk_limit(w));
    if (disk > 0) res["disk_bytes"] = disk;   // a task's files are capped by this (RLIMIT_FSIZE too): the 4 GiB default stopped big ports
    spec["resources"] = res;
    Json labels = Json::object();
    labels[lk] = lv;
    for (const auto& kv : extra) labels[kv.first] = kv.second;
    if (!build_label.empty()) labels["build"] = build_label;
    spec["labels"] = labels;
    if (priority != 0) spec["priority"] = static_cast<long long>(priority);
    if (!packages.empty()) {
      Json pk = Json::array();
      for (const auto& x : packages) pk.push(x);
      spec["requires"] = Json(Json::Obj{{"packages", pk}});
    }
    spec["on_stall"] = "retry";   // a chunk is safe to run again, so a worker that finds it stuck does that itself (docs/farm-usage.md)
    Reply r = FarmClient(w.farmd, "", 30).submit(spec, key);
    if (r.ok()) { s.kind = Sub::Ok; s.id = r.body.get("id").str(); if (s.id.empty()) s.kind = Sub::Away; return s; }
    if (r.back_pressure()) { s.kind = Sub::Refused; return s; }
    if (!r.unreachable() && r.status == 400 && r.body.get("error").str() == "bad_request") {   // the request itself is wrong: no other worker will take it either
      s.kind = Sub::Error;
      s.error = "farmctl: 400 bad_request: " + r.body.get("message").str();
      return s;
    }
    s.kind = Sub::Away;
    return s;
  }
  TaskInfo task(const Worker& w, const std::string& id) override {
    TaskInfo t;
    Reply r = FarmClient(w.farmd, "", 15).get(id);
    if (!r.ok() || !r.body.has("state")) return t;
    t.answered = true;
    t.state = r.body.get("state").str();
    t.error = r.body.get("error").str();
    if (r.body.has("log_age_s")) t.quiet_s = r.body.get("log_age_s").as_int(-1);
    return t;
  }
  std::string read_from(const Worker& w, const std::string& path, long long offset) override {
    ExecResult r = rsh(w, "tail -c +" + std::to_string(offset + 1) + " " + path + " 2>/dev/null | head -c 4194304", nullptr, 30);
    return r.rc == 0 && !r.timed_out ? r.out : "";
  }
  std::string task_log(const Worker& w, const std::string& id) override {
    // The end of the log, at most 1 MiB: a Bazel log is long, its errors and summary are at the end, and farmd returns the first megabyte by default.
    FarmClient c(w.farmd, "", 30);
    long long size = 0;
    Reply probe = c.logs(id, 1LL << 50);
    if (probe.ok()) for (const auto& kv : probe.headers) if (strcasecmp(kv.first.c_str(), "x-farmd-log-size") == 0) size = atoll(kv.second.c_str());
    Reply r = c.logs(id, std::max(0LL, size - (1LL << 20)));
    return r.ok() ? r.raw : "";
  }
  double now() override { return std::chrono::duration<double>(std::chrono::system_clock::now().time_since_epoch()).count(); }
  // The largest disk quota the worker's farmd advertises for a task (capabilities.limits.disk_bytes), asked once; 0 when it does not say.
  std::mutex caps_mu_;
  std::map<std::string, long long> disk_limit_;
  long long advertised_disk_limit(const Worker& w) {
    if (w.farmd.empty()) return 0;
    { std::lock_guard<std::mutex> l(caps_mu_); auto it = disk_limit_.find(w.name); if (it != disk_limit_.end()) return it->second; }
    Reply r = FarmClient(w.farmd, "", 10).capabilities();
    if (!r.ok()) return 0;   // asked again at the next submit
    long long v = r.body.get("limits").get("disk_bytes").as_int(0);
    std::lock_guard<std::mutex> l(caps_mu_);
    return disk_limit_[w.name] = v;
  }

  // ---- completion push: one long-poll thread per worker on GET /v1/events ----
  struct Watch {
    std::mutex mu;
    std::condition_variable cv;
    std::set<std::string> finished;
    std::set<std::string> live, unsupported;   // workers with a running watcher; workers whose farmd has no /v1/events
    bool stop = false;
  };
  std::shared_ptr<Watch> watch_ = std::make_shared<Watch>();
  ~RealEnv() override { std::lock_guard<std::mutex> l(watch_->mu); watch_->stop = true; watch_->cv.notify_all(); }
  // Starts the watcher of a worker (once). The current sequence is read before the caller submits, so no end of a task submitted afterwards is missed.
  void ensure_watch(const Worker& w) {
    if (w.farmd.empty()) return;
    {
      std::lock_guard<std::mutex> l(watch_->mu);
      if (watch_->live.count(w.name) || watch_->unsupported.count(w.name)) return;
    }
    Reply r = FarmClient(w.farmd, "", 10).events(-1, 0);
    std::lock_guard<std::mutex> l(watch_->mu);
    if (r.status == 404) { watch_->unsupported.insert(w.name); return; }
    if (!r.ok() || !r.body.has("last")) return;   // not now; the next submit tries again
    watch_->live.insert(w.name);
    std::shared_ptr<Watch> st = watch_;
    std::string name = w.name, ep = w.farmd, epoch = r.body.get("epoch").str();
    long long last = r.body.get("last").as_int();
    std::thread([st, name, ep, epoch, last]() mutable {
      auto stopped = [&] { std::lock_guard<std::mutex> l(st->mu); return st->stop; };
      auto note = [&](const std::string& what) { std::lock_guard<std::mutex> l(st->mu); st->finished.insert(name + "/" + what); st->cv.notify_all(); };
      while (!stopped()) {
        double t0 = std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
        // The event stream of the worker's farmd (docs/roadmap/farm-service.md): a finished task names the task, a gap or a changed epoch asks about all of
        // them, and a change of the admission level or a drain only wakes the driver (its room changed).
        std::string why = FarmClient(ep, "", 45).follow_events(last, "task.finished,node.accepting,node.drain", [&](const std::string& type, long long id, const Json& d) {
          if (stopped()) return false;
          if (type == "hello") { if (d.get("epoch").str() != epoch) { epoch = d.get("epoch").str(); note("*"); } return true; }
          if (type == "stream.gap") { note("*"); return true; }
          if (id > last) last = id;
          if (type == "task.finished") note(d.get("data").get("id").str());
          else note("~");
          return true;
        });
        if (stopped()) break;
        if (!why.empty()) note("*");   // unreachable or restarting: ask about all of its tasks
        double t1 = std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
        if (!why.empty() || t1 - t0 < 1) { std::unique_lock<std::mutex> l(st->mu); st->cv.wait_for(l, std::chrono::seconds(3), [&] { return st->stop; }); }
      }
    }).detach();
  }
  bool watching(const Worker& w) override { std::lock_guard<std::mutex> l(watch_->mu); return watch_->live.count(w.name) != 0; }
  bool wait(double s, std::set<std::string>* finished) override {
    std::unique_lock<std::mutex> l(watch_->mu);
    if (watch_->live.empty()) { l.unlock(); sleep(s); return false; }
    for (double left = s; left > 0 && !g_interrupted; left -= 0.25) {
      if (!watch_->finished.empty()) break;
      watch_->cv.wait_for(l, std::chrono::duration<double>(std::min(left, 0.25)));
    }
    if (watch_->finished.empty()) return false;
    finished->insert(watch_->finished.begin(), watch_->finished.end());
    watch_->finished.clear();
    return true;
  }
  void sleep(double s) override {   // in slices, so that a Ctrl-C is noticed within a quarter of a second
    for (double left = s; left > 0 && !g_interrupted; left -= 0.25) std::this_thread::sleep_for(std::chrono::duration<double>(std::min(left, 0.25)));
  }
  void log(const std::string& line) override { fprintf(stderr, "%s\n", line.c_str()); }
};

}  // namespace

volatile std::sig_atomic_t g_interrupted = 0;

std::unique_ptr<Env> make_real_env(const std::string& repo) { return std::unique_ptr<Env>(new RealEnv(repo)); }

long long chunk_disk_bytes(const Worker& w, long long advertised_max) {
  (void)w;
  const long long kWanted = 24LL << 30, kFarmdDefault = 4LL << 30;
  if (advertised_max <= kFarmdDefault) return 0;
  return std::min(kWanted, advertised_max);
}

// ---- configuration -----------------------------------------------------------------------------------------------------------------------
bool parse_config(const Json& j, FarmConfig* c, std::string* err) {
  if (!j.is_object() || !j.get("workers").is_array()) { *err = "the farm config needs a \"workers\" list"; return false; }
  c->cache_url = j.get("cache_url").str();
  if (j.has("workdir")) c->workdir = j.get("workdir").str();
  if (j.has("out_root")) c->out_root = j.get("out_root").str();
  c->wall_seconds = j.get("wall_seconds").as_int(c->wall_seconds);
  c->lost_after = j.get("lost_after").as_int(c->lost_after);
  if (j.has("incremental_sync")) c->incremental_sync = j.get("incremental_sync").as_bool(true);
  c->srcsync = j.get("srcsync");
  c->farm = j.get("farm");
  std::set<std::string> seen;
  for (const auto& wj : j.get("workers").arr()) {
    for (const char* key : {"name", "abi", "ssh"})
      if (!wj.has(key)) { *err = std::string("worker lacks '") + key + "': " + wj.dump(); return false; }
    Worker w;
    w.name = wj.get("name").str();
    w.abi = wj.get("abi").str();
    if (w.abi != "amd64" && w.abi != "aarch64") { *err = "unknown abi '" + w.abi + "'"; return false; }
    if (!seen.insert(w.name).second) { *err = "duplicate worker '" + w.name + "'"; return false; }
    for (const auto& a : wj.get("ssh").arr()) w.ssh.push_back(a.str());
    for (const auto& a : wj.get("bazel_flags").arr()) w.bazel_flags.push_back(a.str());
    w.farmd = wj.get("farmd").str();
    w.cache_url = wj.has("cache_url") ? wj.get("cache_url").str() : c->cache_url;
    w.workdir = wj.has("workdir") ? wj.get("workdir").str() : c->workdir;
    w.out_root = wj.has("out_root") ? wj.get("out_root").str() : c->out_root;
    w.peer_url = wj.get("peer_url").str();
    w.mesh = wj.get("mesh").str();
    w.store_endpoint = wj.get("store_endpoint").str();
    w.git_url = wj.get("git_url").str();
    w.cpus = wj.get("cpus").as_int(1);
    if (wj.has("jobs")) w.jobs = wj.get("jobs").as_int(-1);
    w.mem_gib = wj.get("mem_gib").as_double(0);
    w.gib_per_job = wj.get("gib_per_job").as_double(2);
    w.fanout_slots = wj.get("fanout_slots").as_int(0);
    w.backlog_target = wj.get("backlog_target").as_int(4);
    c->workers.push_back(w);
  }
  return true;
}

bool load_config(const std::string& path, FarmConfig* c, std::string* err) {
  Json j;
  if (!load_config_file(path, &j, err)) return false;
  return parse_config(j, c, err);
}

bool load_profile(const std::string& repo, Profile* p, std::string* err) {
  bool ok = false;
  std::string text = read_file(repo + "/fleet/config.json", &ok);
  Json j;
  std::string perr;
  if (!ok || !Json::parse(text, &j, &perr)) { *err = "cannot read " + repo + "/fleet/config.json (run from the checkout or pass --repo DIR)"; return false; }
  const Json& b = j.get("bazel");
  p->config = b.get("config").str("freebsd");
  p->jobs = b.get("jobs").as_int(8);
  p->host_packages.clear();
  for (const auto& x : j.get("packages").arr()) p->host_packages.push_back(x.str());
  for (const auto& t : b.get("excluded_tests").arr()) p->excluded_tests.insert(t.str());
  return true;
}

// ---- helpers -----------------------------------------------------------------------------------------------------------------------------
std::string tilde_home(const std::string& p) { return !p.empty() && p[0] == '~' ? "$HOME" + p.substr(1) : p; }   // sh does not expand a tilde after "="

std::pair<std::string, std::string> dirs(const FarmConfig& c, const Worker& w, const std::string& commit) {
  (void)c;
  return {tilde_home(w.workdir) + "/" + commit.substr(0, 12), tilde_home(w.out_root)};
}

std::string pick_base(const std::vector<std::string>& have, const std::string& commit, const LocalCommitFn& local_commit, const ChangedFilesFn& changed_files, size_t limit) {
  std::string best;
  long long best_n = 1LL << 30;
  for (size_t i = 0; i < have.size() && i < limit; i++) {
    std::string full = local_commit(have[i]);
    if (full.empty() || full == commit) continue;
    long long n = changed_files(full, commit);
    if (n < best_n) { best = full; best_n = n; }
  }
  return best;
}

std::string resolve_commit(Env& env, const std::string& ref) {
  ExecResult r = env.git({"rev-parse", ref + "^{commit}"});
  if (r.rc != 0) throw std::runtime_error("cannot resolve " + ref + " in " + env.repo + ": " + trim(r.err));
  return trim(r.out);
}

namespace {
void pretty_to(const Json& j, int indent, int depth, std::string* o) {
  std::string pad(static_cast<size_t>(indent * (depth + 1)), ' '), end(static_cast<size_t>(indent * depth), ' ');
  if (j.is_array()) {
    if (j.arr().empty()) { *o += "[]"; return; }
    *o += "[\n";
    for (size_t i = 0; i < j.arr().size(); i++) { *o += pad; pretty_to(j.arr()[i], indent, depth + 1, o); *o += i + 1 < j.arr().size() ? ",\n" : "\n"; }
    *o += end + "]";
  } else if (j.is_object()) {
    if (j.obj().empty()) { *o += "{}"; return; }
    *o += "{\n";
    size_t i = 0;
    for (const auto& kv : j.obj()) { *o += pad + Json(kv.first).dump() + ": "; pretty_to(kv.second, indent, depth + 1, o); *o += ++i < j.obj().size() ? ",\n" : "\n"; }
    *o += end + "}";
  } else *o += j.dump();
}
}  // namespace

std::string pretty(const Json& j, int indent) {
  std::string o;
  pretty_to(j, indent, 0, &o);
  return o;
}

long long bazel_jobs(const Worker& w, const Profile& p) {
  // The CPU-based default, capped by memory. A C++ compile or a test link takes a gigabyte or more, and the kernel kills the largest process (the
  // Bazel server) when the host runs out of swap: msibsd (31 GiB) lost its server at 20 jobs, an 11 GiB VM at 6. mem_gib is the worker's RAM;
  // gib_per_job (default 2) is what one action may need.
  long long jobs = w.jobs > 0 ? w.jobs : p.jobs;
  if (w.mem_gib > 0) jobs = std::min(jobs, std::max(1LL, static_cast<long long>(w.mem_gib / w.gib_per_job)));
  return jobs;
}

void must_rsh(Env& env, const Worker& w, const std::string& script, const std::string* in, int timeout_s) {
  ExecResult r = env.rsh(w, script, in, timeout_s);
  if (r.rc != 0) throw std::runtime_error(fmt("%s: exit %d: %s", w.name.c_str(), r.rc, tail(trim(r.err), 400).c_str()));
}

// ---- partition ---------------------------------------------------------------------------------------------------------------------------
namespace {
double target_cost(const std::string& label, const Costs& costs) {
  // Relative cost of a target: the largest cost whose key is a substring of the label, else 1.
  double best = 0;
  bool any = false;
  for (const auto& kv : costs) if (label.find(kv.first) != std::string::npos) { best = any ? std::max(best, kv.second) : kv.second; any = true; }
  return any ? best : 1;
}
}  // namespace

std::map<std::string, std::vector<std::string>> partition(const std::vector<std::string>& targets, const std::vector<Worker>& workers, const Costs& costs) {
  // Deterministic weighted greedy: costliest first onto the worker with the least load per CPU. With no costs every target costs 1 and this is
  // a weighted round robin. Same input, same shares.
  std::vector<const Worker*> ws;
  for (const auto& w : workers) ws.push_back(&w);
  std::sort(ws.begin(), ws.end(), [](const Worker* a, const Worker* b) { return a->name < b->name; });
  std::map<std::string, double> load;
  std::map<std::string, std::vector<std::string>> shares;
  for (const Worker* w : ws) { load[w->name] = 0; shares[w->name]; }
  std::vector<std::string> order = targets;
  std::sort(order.begin(), order.end());
  std::stable_sort(order.begin(), order.end(), [&](const std::string& a, const std::string& b) { return target_cost(a, costs) > target_cost(b, costs); });
  for (const auto& t : order) {
    double c = target_cost(t, costs);
    const Worker* pick = nullptr;
    double pick_key = 0;
    for (const Worker* w : ws) {
      double key = (load[w->name] + c) / static_cast<double>(std::max(1LL, w->cpus));
      if (!pick || key < pick_key) { pick = w; pick_key = key; }   // ws is sorted by name, so the first of equals wins
    }
    load[pick->name] += c;
    shares[pick->name].push_back(t);
  }
  for (auto& kv : shares) std::sort(kv.second.begin(), kv.second.end());
  return shares;
}

std::map<std::string, std::vector<const Worker*>> group_by_abi(const std::vector<Worker>& workers) {
  std::map<std::string, std::vector<const Worker*>> g;
  for (const auto& w : workers) g[w.abi].push_back(&w);
  return g;
}

// ---- parsing a Bazel log -----------------------------------------------------------------------------------------------------------------
Json parse_log(const std::string& text) {
  long long actions = 0, hits = 0, local = 0, executed = -1, total = 0, pass = 0, cached = 0;
  bool have_proc = false, have_elapsed = false;
  double elapsed = 0;
  std::set<std::string> failed;
  Json skipped = Json::array();
  static const std::regex proc_re("INFO: (\\d+) processes?: (.*)"), elapsed_re("Elapsed time: ([0-9.]+)s"), exec_re("Executed (\\d+) out of (\\d+) tests?: (\\d+) tests? pass"),
      kind_re("(\\d+) ([a-z][\\w -]*?)(,|\\.?$)");
  bool have_exec = false;
  for (const auto& line : lines_of(text)) {
    std::smatch m;
    if (!have_proc && line.find("processes") != std::string::npos && std::regex_search(line, m, proc_re)) {
      have_proc = true;
      actions = atoll(m[1].str().c_str());
      std::string rest = m[2].str();
      for (std::sregex_iterator it(rest.begin(), rest.end(), kind_re), end; it != end; ++it) {
        std::string kind = trim((*it)[2].str());
        long long n = atoll((*it)[1].str().c_str());
        if (kind == "remote cache hit") hits = n; else local += n;
      }
    }
    if (!have_elapsed && line.find("Elapsed time:") != std::string::npos && std::regex_search(line, m, elapsed_re)) { have_elapsed = true; elapsed = atof(m[1].str().c_str()); }
    if (!have_exec && line.find("Executed ") != std::string::npos && std::regex_search(line, m, exec_re)) {
      have_exec = true;
      executed = atoll(m[1].str().c_str()); total = atoll(m[2].str().c_str()); pass = atoll(m[3].str().c_str());
    }
    for (size_t p = line.find("(cached)"); p != std::string::npos; p = line.find("(cached)", p + 8)) cached++;
    // an action wrote to one of its inputs: Bazel keeps its outputs out of the cache, and every later build does the work again
    if (line.find("Skipping uploading outputs") != std::string::npos && skipped.arr().size() < 100) skipped.push(trim(line).substr(0, 500));
    if (line.rfind("//", 0) == 0) {   // ^(//\S+)\s+.*FAILED
      size_t sp = line.find_first_of(" \t\r");
      if (sp != std::string::npos && line.find("FAILED", sp + 1) != std::string::npos) failed.insert(line.substr(0, sp));
    }
  }
  Json r = Json::object();
  r["actions"] = actions;
  r["remote_cache_hit"] = hits;
  r["local_actions"] = local;
  r["bazel_elapsed_s"] = have_elapsed ? Json(elapsed) : Json();
  if (have_exec) { r["tests_executed"] = executed; r["tests_total"] = total; r["tests_pass"] = pass; }
  r["tests_cached_hits"] = cached;
  Json f = Json::array();
  for (const auto& x : failed) f.push(x);
  r["failed"] = f;
  r["skipped_uploads"] = skipped;
  r["hit_rate"] = actions ? Json(std::round(static_cast<double>(hits) / static_cast<double>(actions) * 1e4) / 1e4) : Json();
  return r;
}

std::pair<std::string, std::string> run_script(const FarmConfig& c, const Worker& w, const Profile& p, const std::string& commit, const std::string& run_id, const std::string& mode) {
  auto d = dirs(c, w, commit);
  std::string tree = d.first, rundir = d.second + "/" + run_id;
  // --config=freebsd-<abi> names the worker's CPU in the execution platform, which keeps amd64 and aarch64 results apart in the shared remote cache
  // (build/platforms/BUILD.bazel); without it the two architectures share entries and a build links the other one's libraries.
  std::vector<std::string> flags = {"--config=" + p.config + "-" + w.abi};
  if (!w.cache_url.empty()) { flags.push_back("--remote_cache=" + w.cache_url); flags.push_back("--remote_timeout=60s"); }
  for (const char* f : {"--keep_going", "--skip_incompatible_explicit_targets"}) flags.push_back(f);
  flags.push_back(fmt("--jobs=%lld", bazel_jobs(w, p)));
  for (const std::string& f : {std::string("--local_resources=memory=HOST_RAM*.7"), std::string("--curses=no"), std::string("--color=no"), std::string("--show_progress_rate_limit=10"),
                              std::string("--test_env=PATH=$HOME/bz/bin:") + kPathTail, "--target_pattern_file=" + rundir + "/targets.txt"})
    flags.push_back(f);
  if (mode == "fill") { flags.push_back("--remote_upload_local_results"); flags.push_back("--noremote_accept_cached"); }
  else if (mode == "topup") { flags.push_back("--remote_upload_local_results"); flags.push_back("--remote_accept_cached"); }
  else { flags.push_back("--noremote_upload_local_results"); flags.push_back("--remote_accept_cached"); }
  for (const auto& f : w.bazel_flags) flags.push_back(f);
  std::string fl = join(flags, " ");
  std::string script = "#!/bin/sh\n"
                       "cd " + tree + " || exit 97\n"
                       "start=$(date +%s)\n"
                       "bazel --output_user_root=" + rundir + "/root test " + fl + " >" + rundir + "/bazel.log 2>&1\n"
                       "echo $? >" + rundir + "/exit\n"
                       "echo $(( $(date +%s) - start )) >" + rundir + "/seconds\n"
                       "bazel --output_user_root=" + rundir + "/root shutdown >/dev/null 2>&1\n"
                       "touch " + rundir + "/done\n";
  return {rundir, script};
}

void parallel(const std::vector<Worker>& workers, const std::function<Json(const Worker&)>& fn, std::map<std::string, Json>* results, std::map<std::string, std::string>* errors) {
  std::mutex mu;
  std::vector<std::thread> ts;
  for (const auto& w : workers)
    ts.emplace_back([&, wp = &w] {
      try { Json r = fn(*wp); std::lock_guard<std::mutex> l(mu); (*results)[wp->name] = r; }
      catch (const std::exception& e) { std::lock_guard<std::mutex> l(mu); (*errors)[wp->name] = e.what(); }   // report every worker, not just the first failure
    });
  for (auto& t : ts) t.join();
}

// ---- putting the tree on a worker --------------------------------------------------------------------------------------------------------
namespace {
long long changed_files(Env& env, const std::string& a, const std::string& b) {
  ExecResult r = env.git({"diff", "--name-only", "--no-renames", a, b});
  if (r.rc != 0) return 1LL << 30;
  return static_cast<long long>(std::count(r.out.begin(), r.out.end(), '\n')) + 1;
}
std::string local_commit(Env& env, const std::string& ref) {
  ExecResult r = env.git({"rev-parse", "--verify", "-q", ref + "^{commit}"});
  return r.rc == 0 ? trim(r.out) : "";
}
std::string base_for(Env& env, const std::vector<std::string>& have, const std::string& commit) {
  return pick_base(have, commit, [&](const std::string& r) { return local_commit(env, r); }, [&](const std::string& a, const std::string& b) { return changed_files(env, a, b); });
}
}  // namespace

Json sync_one(Env& env, const FarmConfig& c, const Worker& w, const std::string& commit) {
  // The first time it is a full git archive over ssh; after that a copy of the closest tree the worker already has plus the diff between the two
  // commits (a few files, not the whole multi-gigabyte tree). Falls back to the full archive if the diff cannot be applied.
  std::string tree = dirs(c, w, commit).first;
  if (env.rsh(w, "test -f " + tree + "/.synced" + (c.lazy_shards ? " || test -f " + tree + "/.synced-partial" : "")).rc == 0) return Json("present");
  std::string base_dir = tree.substr(0, tree.rfind('/'));
  if (c.shards) {
    try {
      auto have = words_of(env.rsh(w, "cd " + base_dir + " 2>/dev/null && for d in $(ls -1t); do [ -f $d/.shards.json ] && echo $d; done").out);
      return Json(shard_sync(env, c, w, base_dir, commit.substr(0, 12), base_for(env, have, commit).substr(0, 12),
                                  c.lazy_shards ? LazyTrees::baseline_shards(c) : std::set<std::string>()));
    } catch (const std::exception& e) {   // the shard path is an accelerator, never a single point of failure
      env.log(w.name + ": shard sync failed (" + tail(e.what(), 200) + "); falling back");
    }
  }
  auto listing = words_of(env.rsh(w, "cd " + base_dir + " 2>/dev/null && for d in $(ls -1t); do [ -f $d/.synced ] && echo $d; done").out);
  std::string base = c.incremental_sync ? base_for(env, listing, commit) : "";
  if (!base.empty()) {
    ExecResult diff = env.git({"diff", "--binary", "--full-index", "--no-renames", base, commit});
    const std::string& t = tree;
    // GIT_CEILING_DIRECTORIES: inside a git repository (a worker whose $HOME is one) `git apply` silently skips every file outside the repository root's
    // path and still exits 0, which left a tree without its diff.
    std::string bd = base_dir + "/" + base.substr(0, 12);
    std::string script = "set -e; rm -rf " + t + ".partial; mkdir -p " + t + ".partial; cp -R " + bd + "/. " + t + ".partial/; rm -f " + t + ".partial/.synced; "
                         "cd " + t + ".partial && GIT_CEILING_DIRECTORIES=" + base_dir + " git apply --whitespace=nowarn --binary - && cd .. && rm -rf " + t + " && mv " + t + ".partial " + t + " && touch " + t + "/.synced";
    ExecResult r = env.rsh(w, script, &diff.out);
    if (r.rc == 0) return Json(fmt("incremental from %s (%zu bytes of diff)", base.substr(0, 12).c_str(), diff.out.size()));
    env.log(w.name + ": incremental sync from " + base.substr(0, 12) + " failed (" + tail(trim(r.err), 200) + "); sending the whole tree");
    env.rsh(w, "rm -rf " + tree + ".partial");
  }
  must_rsh(env, w, "mkdir -p " + tree);
  if (!w.git_url.empty()) {
    // A cloud worker has no route to the object store, and a git archive over ssh runs at about 0.5 MB/s (hours for the 6.8 GB tree): it fetches the exact
    // commit from the repository's own host instead, and drops the pack (only the working files are kept: the disk of such a node is small).
    const std::string t = tree;
    std::string script = "set -e; rm -rf " + t + ".partial; mkdir -p " + t + ".partial; cd " + t + ".partial; git init -q; git fetch -q --depth 1 '" + w.git_url + "' " + commit +
                         "; git -c advice.detachedHead=false checkout -q FETCH_HEAD; rm -rf .git; cd ..; rm -rf " + t + "; mv " + t + ".partial " + t + "; touch " + t + "/.synced";
    ExecResult g = env.rsh(w, script, nullptr, 3600);
    if (g.rc == 0) return Json("cloned");
    env.log(w.name + ": fetching the commit from " + w.git_url + " failed (" + tail(trim(g.err), 200) + "); sending the archive");
    env.rsh(w, "rm -rf " + t + ".partial");
  }
  ExecResult r = env.archive_to(w, commit, "tar -x -C " + tree + " && touch " + tree + "/.synced");
  if (r.rc != 0) throw std::runtime_error(w.name + ": sync failed: " + tail(trim(r.err), 400));
  return Json("synced");
}

// ---- running a share ---------------------------------------------------------------------------------------------------------------------
namespace {
// Run run.sh through the worker's farmd (queued with back-pressure, cancellable) when the worker has a "farmd" endpoint (for example
// http://127.0.0.1:17391 through an ssh tunnel). Returns the farmd task id, or "" to fall back to the ssh path. No --wait: a blocking connection to
// farmd would drop when farmd restarts (an update, a rolling restart) and read as "farmd unavailable" while the task, re-adopted by the new farmd,
// goes on. The caller polls run.sh's "done" file. The key makes a repeated submit of the same run on the same worker the same task. --wall asks for
// the longest run the node allows: a share is a whole build, and the default four hours killed a kernel and LLVM build.
std::string submit_farmd(Env& env, const FarmConfig& c, const Worker& w, const std::string& rundir, const std::string& run_id) {
  if (w.farmd.empty()) return "";
  Submitted s = env.submit(w, "farm-" + run_id + "-" + w.name, c.wall_seconds, "farm.run", run_id, "cd " + rundir + " && exec sh run.sh");
  if (s.kind == Sub::Refused || s.kind == Sub::Away) { env.log(w.name + ": farmd unavailable, using ssh"); return ""; }
  return s.kind == Sub::Ok ? s.id : "";
}
long long to_int(const std::string& s, long long dflt) { std::string t = trim(s); return t.empty() ? dflt : atoll(t.c_str()); }
}  // namespace

Json run_one(Env& env, const FarmConfig& c, const Profile& p, const Worker& w, const std::string& commit, const std::string& run_id, const std::vector<std::string>& targets,
             const std::string& mode, double poll) {
  auto rs = run_script(c, w, p, commit, run_id, mode);
  const std::string& rundir = rs.first;
  must_rsh(env, w, "mkdir -p " + rundir);
  std::string tbody = join(targets, "\n") + "\n";
  must_rsh(env, w, "cat > " + rundir + "/targets.txt", &tbody);
  must_rsh(env, w, "cat > " + rundir + "/run.sh", &rs.second);
  std::string task_id = submit_farmd(env, c, w, rundir, run_id);
  if (task_id.empty()) {
    if (c.farmd_only) throw std::runtime_error(w.name + ": farmd did not take the run and --farmd-only forbids the ssh path");
    // the shell expands $HOME inside run.sh's flags; nohup detaches the build from this ssh session
    must_rsh(env, w, "cd " + rundir + " && nohup sh run.sh >/dev/null 2>&1 </dev/null & echo started");
  }
  double down_since = -1;
  int ended_without_done = 0;
  std::string killed;
  for (;;) {
    ExecResult t = env.rsh(w, "test -f " + rundir + "/done", nullptr, 90);
    int rc = t.timed_out ? 255 : t.rc;
    if (rc == 0) break;
    if (rc == 255) {   // ssh could not reach the worker (a worker that is up answers 0 or 1)
      if (down_since < 0) down_since = env.now();
      if (env.now() - down_since > static_cast<double>(c.lost_after)) throw WorkerLost(fmt("lost: %s unreachable for %lld s", w.name.c_str(), c.lost_after));
    } else {
      down_since = -1;
      if (!task_id.empty()) {   // run.sh writes "done" last unless it is killed: farmd's wall limit, a cancel, an OOM
        TaskInfo ti = env.task(w, task_id);
        if (ti.answered && (ti.state == "failed" || ti.state == "cancelled" || ti.state == "succeeded")) {
          if (++ended_without_done >= 2) {   // two polls, so a "done" written just now is not missed
            killed = "farmd task " + task_id + " " + ti.state + " without finishing run.sh: " + (ti.error.empty() ? "no reason given" : ti.error);
            break;
          }
        } else ended_without_done = 0;
      }
    }
    env.sleep(poll);
  }
  auto cat = [&](const std::string& n) { return env.rsh(w, "cat " + rundir + "/" + n).out; };
  std::string log = env.rsh(w, "cat " + rundir + "/bazel.log", nullptr, 300).out;
  Json res = parse_log(log);
  long long exit_code = to_int(cat("exit"), -1);
  res["name"] = w.name;
  res["abi"] = w.abi;
  res["targets"] = static_cast<long long>(targets.size());
  res["mode"] = mode;
  res["seconds"] = to_int(cat("seconds"), 0);
  res["exit_code"] = exit_code;
  res["passed"] = exit_code == 0 && res.get("skipped_uploads").arr().empty();
  if (!res.get("skipped_uploads").arr().empty())
    env.log(fmt("%s: FAILED: Bazel did not upload the outputs of %zu actions that wrote to their inputs (see skipped_uploads in the report and %s/bazel.log)", w.name.c_str(),
                res.get("skipped_uploads").arr().size(), rundir.c_str()));
  res["log"] = rundir + "/bazel.log";
  if (!killed.empty()) { res["killed"] = killed; res["passed"] = false; }
  return res;
}

const Worker* Failover::heir(const Worker& lost) {
  std::lock_guard<std::mutex> l(mu_);
  lost_.insert(lost.name);
  std::vector<const Worker*> ok;
  for (const auto& w : workers_) if (w.abi == lost.abi && !lost_.count(w.name)) ok.push_back(&w);
  if (ok.empty()) return nullptr;
  std::sort(ok.begin(), ok.end(), [](const Worker* a, const Worker* b) { return a->name < b->name; });
  size_t n = turn_[lost.abi]++;
  const Worker* h = ok[n % ok.size()];
  moved_[lost.name] = h->name;
  return h;
}

Json Failover::run(const Worker& w) {
  try {
    return run_(w, run_id_, shares_.at(w.name));
  } catch (const WorkerLost& e) {
    const Worker* h = heir(w);
    if (!h) throw;
    fprintf(stderr, "%s; its share goes to %s now\n", e.what(), h->name.c_str());
    Json r = run_(*h, run_id_ + "-" + w.name, shares_.at(w.name));
    r["name"] = h->name + " (for " + w.name + ")";
    return r;
  }
}

// ---- the command -------------------------------------------------------------------------------------------------------------------------
namespace {

const char* kFarmUsage =
    "usage: farmctl farm CONFIG sync|targets|plan|run|stop COMMIT [--mode fill|topup|proof] [--worker NAME]... [--report FILE] [--costs FILE]\n"
    "                    [--poll S] [--farmd-only] [--repo DIR]\n"
    "       farmctl farm sync|targets|plan|run|stop --config CONFIG COMMIT ...\n"
    "\n"
    "  sync    put the tree of COMMIT on every worker (shards through the object store when configured, else a diff or a git archive)\n"
    "  targets print the sorted target list per ABI\n"
    "  plan    print each worker's share\n"
    "  run     fill: all workers at once, each with its share, fresh output root, uploads results, ignores cached results\n"
    "          topup: like fill but reads the cache too, so it builds and uploads only what is missing\n"
    "          proof: one worker (--worker), the whole list for its ABI, fresh output root, no uploads; every action should be a hit\n"
    "  stop    bazel shutdown on every worker\n"
    "       farmctl farm gc [--worker NAME]... [--dry-run] ...   clean the workers' disks (farmctl farm gc --help)\n";

int die(const std::string& m) { fprintf(stderr, "farmctl: %s\n", m.c_str()); return 1; }

std::vector<std::string> query_targets(Env& env, const FarmConfig& c, const Profile& p, const Worker& w, const std::string& commit) {
  // Sorted target labels for this worker's ABI: //:world members plus tests, minus excluded tests.
  auto d = dirs(c, w, commit);
  std::string root = fmt("%s/query-%lld", d.second.c_str(), static_cast<long long>(env.now()));
  std::string q = "labels(members, //:world) + kind(test, //tests:all)";
  std::string script = "cd " + d.first + " && bazel --output_user_root=" + root + " query --config=" + p.config + " --keep_going --output=label '" + q + "' 2>/dev/null; "
                       "bazel --output_user_root=" + root + " shutdown >/dev/null 2>&1; true";
  ExecResult r = env.rsh(w, script);
  if (r.rc != 0) throw std::runtime_error(fmt("%s: exit %d: %s", w.name.c_str(), r.rc, tail(trim(r.err), 400).c_str()));
  std::set<std::string> labels;
  for (const auto& l : lines_of(r.out)) { std::string t = trim(l); if (t.rfind("//", 0) == 0 && !p.excluded_tests.count(t)) labels.insert(t); }
  if (labels.empty()) throw std::runtime_error(w.name + ": bazel query returned no targets: " + tail(r.err, 300));
  return {labels.begin(), labels.end()};
}

Json strings_json(const std::vector<std::string>& v) { Json a = Json::array(); for (const auto& s : v) a.push(s); return a; }
Json errors_json(const std::map<std::string, std::string>& m) { Json o = Json::object(); for (const auto& kv : m) o[kv.first] = kv.second; return o; }
Json results_json(const std::map<std::string, Json>& m) { Json o = Json::object(); for (const auto& kv : m) o[kv.first] = kv.second; return o; }

std::string run_id_now(Env& env) {
  time_t t = static_cast<time_t>(env.now());
  struct tm tmv;
  localtime_r(&t, &tmv);
  char b[32];
  strftime(b, sizeof b, "%Y%m%d-%H%M%S", &tmv);
  return b;
}

}  // namespace

int farm_command(Env& env, const std::vector<std::string>& args) {
  if (!args.empty() && args[0] == "gc") return gc::command(env, std::vector<std::string>(args.begin() + 1, args.end()));   // farmctl farm gc
  ParsedArgs a;
  std::string err;
  if (!parse_args(args, {"config", "mode", "worker", "report", "costs", "poll", "repo"}, {"farmd-only", "help", "h"}, false, &a, &err)) { fprintf(stderr, "farmctl: %s\n%s", err.c_str(), kFarmUsage); return 2; }
  if (a.has("help") || a.has("h")) { fputs(kFarmUsage, stdout); return 0; }
  static const std::set<std::string> cmds = {"sync", "targets", "plan", "run", "stop"};
  std::string config = a.get("config"), command, commit_ref;
  std::vector<std::string> pos = a.pos;
  if (config.empty() && pos.size() == 3 && cmds.count(pos[1])) { config = pos[0]; pos.erase(pos.begin()); }   // the order farm.py took: CONFIG COMMAND COMMIT
  if (pos.size() != 2 || !cmds.count(pos[0]) || config.empty()) { fputs(kFarmUsage, stderr); return 2; }
  command = pos[0]; commit_ref = pos[1];
  std::string mode = a.get("mode", "fill");
  if (mode != "fill" && mode != "topup" && mode != "proof") { fprintf(stderr, "farmctl: --mode must be fill, topup or proof\n"); return 2; }
  double poll = atof(a.get("poll", "30").c_str());

  FarmConfig cfg;
  Profile prof;
  if (!load_config(config, &cfg, &err) || !load_profile(env.repo, &prof, &err)) return die(err);
  if (a.has("farmd-only")) cfg.farmd_only = true;
  std::string commit;
  try { commit = resolve_commit(env, commit_ref); } catch (const std::exception& e) { return die(e.what()); }
  std::vector<Worker> workers;
  const auto& want = a.all("worker");
  for (const auto& w : cfg.workers) if (want.empty() || std::find(want.begin(), want.end(), w.name) != want.end()) workers.push_back(w);
  if (workers.empty()) return die("no matching workers");

  auto sync_all = [&](std::map<std::string, Json>* res, std::map<std::string, std::string>* errs) {
    parallel(workers, [&](const Worker& w) { return sync_one(env, cfg, w, commit); }, res, errs);
  };
  if (command == "sync") {
    prepare_shards(env, cfg, commit);
    std::map<std::string, Json> res; std::map<std::string, std::string> errs;
    sync_all(&res, &errs);
    Json o = Json::object();
    o["commit"] = commit; o["results"] = results_json(res); o["errors"] = errors_json(errs);
    printf("%s\n", pretty(o).c_str());
    return errs.empty() ? 0 : 1;
  }
  if (command == "stop") {
    std::map<std::string, Json> res; std::map<std::string, std::string> errs;
    parallel(workers, [&](const Worker& w) {
      return Json(static_cast<long long>(env.rsh(w, "for d in " + dirs(cfg, w, commit).second + "/*/root; do bazel --output_user_root=$d shutdown >/dev/null 2>&1; done; true").rc));
    }, &res, &errs);
    Json o = Json::object();
    o["results"] = results_json(res); o["errors"] = errors_json(errs);
    printf("%s\n", o.dump().c_str());
    return errs.empty() ? 0 : 1;
  }
  prepare_shards(env, cfg, commit);
  {
    std::map<std::string, Json> res; std::map<std::string, std::string> errs;
    sync_all(&res, &errs);   // a no-op when the tree is already there
    if (!errs.empty()) {
      std::vector<Worker> keep;
      for (const auto& w : workers) if (!errs.count(w.name)) keep.push_back(w);   // an unreachable worker sits this run out; the rest carry its share
      workers = keep;
      if (workers.empty()) return die("sync failed everywhere: " + errors_json(errs).dump());
      env.log("left out (sync failed): " + errors_json(errs).dump());
    }
  }
  auto by_abi = group_by_abi(workers);
  std::map<std::string, std::vector<std::string>> lists;
  try { for (const auto& kv : by_abi) lists[kv.first] = query_targets(env, cfg, prof, *kv.second[0], commit); } catch (const std::exception& e) { return die(e.what()); }
  if (command == "targets") {
    Json o = Json::object();
    for (const auto& kv : lists) o[kv.first] = strings_json(kv.second);
    printf("%s\n", pretty(o).c_str());
    return 0;
  }
  Costs costs;
  std::string cpath = a.has("costs") ? a.get("costs") : env.repo + "/fleet/farm.costs.json";
  { bool ok = false; std::string text = read_file(cpath, &ok); Json cj; std::string perr;
    if (ok && Json::parse(text, &cj, &perr)) for (const auto& kv : cj.obj()) if (kv.second.is_number()) costs[kv.first] = kv.second.as_double(); }
  std::map<std::string, std::vector<std::string>> shares;
  if (mode == "proof" || (mode == "topup" && workers.size() == 1)) {
    if (workers.size() != 1) return die("proof mode needs exactly one --worker");
    shares[workers[0].name] = lists[workers[0].abi];
  } else {
    for (const auto& kv : by_abi) {
      std::vector<Worker> ws;
      for (const Worker* w : kv.second) ws.push_back(*w);
      for (auto& s : partition(lists[kv.first], ws, costs)) shares[s.first] = s.second;
    }
  }
  if (command == "plan") {
    Json o = Json::object();
    for (const auto& kv : shares) {
      Json e = Json::object();
      e["count"] = static_cast<long long>(kv.second.size());
      e["first"] = strings_json(std::vector<std::string>(kv.second.begin(), kv.second.begin() + static_cast<long>(std::min<size_t>(3, kv.second.size()))));
      o[kv.first] = e;
    }
    printf("%s\n", pretty(o).c_str());
    return 0;
  }
  std::string run_id = run_id_now(env);
  double t0 = env.now();
  Failover fo(workers, run_id, shares, [&](const Worker& w, const std::string& rid, const std::vector<std::string>& share) { return run_one(env, cfg, prof, w, commit, rid, share, mode, poll); });
  std::map<std::string, Json> res; std::map<std::string, std::string> errs;
  parallel(workers, [&](const Worker& w) { return fo.run(w); }, &res, &errs);
  Json rep = Json::object();
  rep["commit"] = commit; rep["mode"] = mode; rep["run_id"] = run_id;
  rep["wall_seconds"] = static_cast<long long>(env.now() - t0);
  Json wl = Json::array();
  bool all_passed = errs.empty();
  for (const auto& kv : res) { wl.push(kv.second); all_passed = all_passed && kv.second.get("passed").as_bool(); }
  rep["workers"] = wl;
  rep["errors"] = errors_json(errs);
  Json moved = Json::object();
  for (const auto& kv : fo.moved()) moved[kv.first] = kv.second;
  rep["reassigned"] = moved;
  rep["all_passed"] = all_passed;
  std::string text = pretty(rep);
  if (a.has("report")) { std::ofstream f(a.get("report")); f << text << "\n"; }
  printf("%s\n", text.c_str());
  return all_passed ? 0 : 1;
}

}  // namespace drv

int farm_driver_main(const std::string& which, const std::vector<std::string>& args) {
  if (which == "scrape") return scrape_main(args);
  std::string repo;
  for (size_t i = 0; i < args.size(); i++) {
    if (args[i] == "--repo" && i + 1 < args.size()) repo = args[i + 1];
    else if (args[i].rfind("--repo=", 0) == 0) repo = args[i].substr(7);
  }
  if (repo.empty()) {   // the checkout the command runs in
    ExecResult r = exec_capture({"git", "rev-parse", "--show-toplevel"});
    repo = r.rc == 0 ? drv::trim(r.out) : ".";
  }
  auto env = drv::make_real_env(repo);
  return which == "fanout" ? drv::fanout::command(*env, args) : drv::farm_command(*env, args);
}

}  // namespace farmd
