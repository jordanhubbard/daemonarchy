// SPDX-License-Identifier: BSD-2-Clause
#include "farm.hpp"
#include "mesh.hpp"
#include "srcsync_service.hpp"
#include "update.hpp"

#include <dirent.h>
#include <fcntl.h>
#include <grp.h>
#include <pwd.h>
#include <signal.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/utsname.h>
#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <chrono>
#include <cstring>
#include <fstream>
#include <regex>
#include <sstream>

#include "system/common/posix.hpp"
#include "version.hpp"

namespace farmd {
namespace {

std::mutex g_log_mu;
bool g_log_json = true;

double wall() { using namespace std::chrono; return duration<double>(system_clock::now().time_since_epoch()).count(); }
double mono() { using namespace std::chrono; return duration<double>(steady_clock::now().time_since_epoch()).count(); }

bool is_hex(char c) { return isdigit(static_cast<unsigned char>(c)) || (c >= 'a' && c <= 'f'); }
bool valid_id(const std::string& s) {
  if (s.size() != 19 || s[10] != '-') return false;
  for (int i = 0; i < 10; ++i) if (!isdigit(static_cast<unsigned char>(s[i]))) return false;
  for (int i = 11; i < 19; ++i) if (!is_hex(s[i])) return false;
  return true;
}

std::string new_id() {
  unsigned char r[4] = {0};
  FILE* f = fopen("/dev/urandom", "rb");
  if (f) { if (fread(r, 1, 4, f) != 4) memset(r, 0, 4); fclose(f); }
  char b[32];
  snprintf(b, sizeof b, "%010lld-%02x%02x%02x%02x", static_cast<long long>(wall()), r[0], r[1], r[2], r[3]);
  return b;
}

bool mkdirs(const std::string& p, mode_t mode = 0700) {
  std::string cur;
  std::istringstream is(p);
  std::string part;
  if (!p.empty() && p[0] == '/') cur = "";
  while (std::getline(is, part, '/')) {
    if (part.empty()) { if (cur.empty()) cur = ""; continue; }
    cur += "/" + part;
    if (mkdir(cur.c_str(), mode) != 0 && errno != EEXIST) return false;
  }
  return true;
}

bool read_file(const std::string& path, std::string* out) {
  std::ifstream f(path, std::ios::binary);
  if (!f) return false;
  std::stringstream ss;
  ss << f.rdbuf();
  *out = ss.str();
  return true;
}

bool write_atomic(const std::string& path, const std::string& data) {
  dposix::WriteOptions opt;
  opt.mode = 0600;
  opt.fsync_file = true;
  return dposix::write_file_atomic(path, data, opt);
}

void remove_tree(const std::string& path) {  // never follows symlinks
  struct stat st;
  if (lstat(path.c_str(), &st) != 0) return;
  if (S_ISDIR(st.st_mode)) {
    DIR* d = opendir(path.c_str());
    if (d) {
      std::vector<std::string> names;
      while (struct dirent* e = readdir(d)) if (strcmp(e->d_name, ".") && strcmp(e->d_name, "..")) names.push_back(e->d_name);
      closedir(d);
      for (const auto& n : names) remove_tree(path + "/" + n);
    }
    rmdir(path.c_str());
  } else {
    unlink(path.c_str());
  }
}

void chown_tree(const std::string& path, uid_t u, gid_t g) {
  lchown(path.c_str(), u, g);
  struct stat st;
  if (lstat(path.c_str(), &st) != 0 || !S_ISDIR(st.st_mode)) return;
  DIR* d = opendir(path.c_str());
  if (!d) return;
  std::vector<std::string> names;
  while (struct dirent* e = readdir(d)) if (strcmp(e->d_name, ".") && strcmp(e->d_name, "..")) names.push_back(e->d_name);
  closedir(d);
  for (const auto& n : names) chown_tree(path + "/" + n, u, g);
}

bool b64decode(const std::string& in, std::string* out) {
  static const std::string tbl = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  int val = 0, bits = -8;
  size_t pad = 0;
  for (unsigned char c : in) {
    if (c == '=') { ++pad; continue; }
    if (pad) return false;
    size_t i = tbl.find(static_cast<char>(c));
    if (i == std::string::npos) return false;
    val = (val << 6) | static_cast<int>(i);
    bits += 6;
    if (bits >= 0) { out->push_back(static_cast<char>((val >> bits) & 0xFF)); bits -= 8; }
  }
  return in.size() % 4 == 0;
}

[[noreturn]] void bad(const std::string& m) { throw ApiError{400, "bad_request", m}; }

bool is_pos_int(const Json& j) { return j.is_int() && j.as_int() > 0; }

}  // namespace

bool safe_relpath(const std::string& p) {
  if (p.empty() || p.size() > 200 || p[0] == '/' || p.find('\0') != std::string::npos) return false;
  size_t start = 0;
  while (start <= p.size()) {
    size_t e = p.find('/', start);
    std::string part = p.substr(start, e == std::string::npos ? std::string::npos : e - start);
    if (part.empty() || part == "." || part == "..") return false;
    for (unsigned char c : part)
      if (!isalnum(c) && !strchr("._+=@,-", c)) return false;
    if (e == std::string::npos) break;
    start = e + 1;
  }
  return true;
}

void log_configure(bool json) { g_log_json = json; }

void log_event(const std::string& name, const Json& fields) {
  Json rec = Json::object();
  rec["ts"] = wall(); rec["event"] = name;
  for (const auto& kv : fields.obj()) rec[kv.first] = kv.second;
  std::lock_guard<std::mutex> g(g_log_mu);
  if (g_log_json) {
    fprintf(stderr, "%s\n", rec.dump().c_str());
  } else {
    std::string line = "farmd: " + name;
    for (const auto& kv : fields.obj()) line += " " + kv.first + "=" + (kv.second.is_string() ? kv.second.as_string() : kv.second.dump());
    fprintf(stderr, "%s\n", line.c_str());
  }
  fflush(stderr);
}

Farm::Farm(const Config& cfg, UtilFn util, ClockFn clock)
    : cfg_(cfg), clock_(clock ? clock : ClockFn(wall)), res_(cfg.state_dir, cfg.metrics),
      util_(util ? util : UtilFn([this] { return res_.utilization(); })),
      sched_(cfg.sched, [this] { return util_(); }, nullptr,
             [this] {
               HostTotals t = res_.totals();
               Totals o; o.mem_total = t.mem_total; o.cpus = t.cpus;
               long long total = 0, avail = 0;
               if (mem_info(&total, &avail)) o.mem_avail = avail;
               for (const auto& kv : rt_) {   // under mu_, which the scheduler shares
                 auto it = tasks_.find(kv.first);
                 if (it == tasks_.end()) continue;
                 long long est = mem_estimate(it->second->kind, it->second->res.mem_bytes);
                 o.mem_growth += std::max(0LL, est - kv.second->rss_now);
               }
               return o;
             }, &mu_),
      started_at_(clock_()), last_tick_(clock_()) {
  res_.set_windows(cfg.sched.mean_window_1m, cfg.sched.mean_window_5m, cfg.sched.reject_window);
  res_.sample();   // so the first status already carries the configured windows
  sched_.set_mem_need([this](const TaskPtr& t) { return mem_estimate(t->kind, t->res.mem_bytes); });
  log_configure(cfg.log_json);
  { std::string rerr; runner_ = Runner::make(cfg_.runner, &rerr); if (!runner_) throw std::runtime_error(rerr); }
  bool any_submitter = false;
  for (const auto& kv : cfg_.kinds) if (kv.second.run_as_submitter) any_submitter = true;
  mkdirs(cfg_.state_dir);
  chmod(cfg_.state_dir.c_str(), geteuid() == 0 && (!cfg_.run_as.empty() || any_submitter) ? 0711 : 0700);   // root with run_as: the task user must traverse to its own directory
  char rp[4096];
  root_ = realpath(cfg_.state_dir.c_str(), rp) ? rp : cfg_.state_dir;
  std::string marker = root_ + "/.farmd-owned";
  struct stat st;
  if (stat(marker.c_str(), &st) != 0) write_atomic(marker, "created by farmd; only task directories below tasks/ are ever removed\n");
  tasks_dir_ = root_ + "/tasks";
  mkdirs(tasks_dir_);
  if (geteuid() == 0 && (!cfg_.run_as.empty() || any_submitter)) chmod(tasks_dir_.c_str(), 0711);   // task directories stay 0700 and owned by their task user
  pools_.reset(new pool::PoolRegistry(root_ + "/pools"));
  {
    PoolGate::Hooks ph;
    ph.kick = [this] { pump(); };
    ph.cancel = [this](const std::string& id, const std::string& why) { std::lock_guard<std::recursive_mutex> g(mu_); stop_task(id, why, "cancelled"); };
    ph.token = [this] {
      std::string s;
      if (cfg_.mesh.token_file.empty() || !read_file(cfg_.mesh.token_file, &s)) return std::string();
      while (!s.empty() && (s.back() == '\n' || s.back() == '\r')) s.pop_back();
      return s;
    };
    ph.clock = [] { return mono(); };
    pool_gate_.reset(new PoolGate(ph));
    PackageGate::Hooks gh;
    gh.kick = [this] { pump(); };
    package_gate_.reset(new PackageGate(cfg_.packages, gh));
    sched_.set_start_gate([this](const TaskPtr& t, int budget) {
      std::string why;   // first what the host lacks: a task that cannot run here must not claim anything
      switch (package_gate_->check(t->host_packages, &why)) {
        case PackageGate::Out::Defer: return 1;
        case PackageGate::Out::Refuse: t->error = kRefusedPrefix + why; return 2;
        case PackageGate::Out::Start: break;
      }
      if (!PoolGate::is_pool_task(*t)) return 0;
      PoolGate::Out o = pool_gate_->check(t, budget);
      return o == PoolGate::Out::Start ? 0 : o == PoolGate::Out::Defer ? 1 : 2;
    });
  }
  {
    char hn[256] = {0};
    gethostname(hn, sizeof hn - 1);
    bus_.set_node(hn);
    bus_.set_hello(Json(Json::Obj{{"version", Json(std::string(kVersion))}, {"features", Json(Json::Arr{Json("events"), Json("events-sse")})}}));
  }
  recover();
  maint_ = std::thread([this] { maintenance(); });
  state_size();   // first measurement
}

Farm::~Farm() { package_gate_.reset(); if (pool_gate_) pool_gate_->stop(); shutdown(); srcsync_.reset(); }

SrcService& Farm::srcsync() {
  std::lock_guard<std::mutex> l(srcsync_mu_);
  if (!srcsync_) srcsync_.reset(new SrcService(*this));
  return *srcsync_;
}

std::string Farm::task_dir(const std::string& id) const {
  if (!valid_id(id)) throw ApiError{404, "not_found", "no such task"};
  return tasks_dir_ + "/" + id;
}

bool Farm::account(const TaskPtr& t) {
  static const double kBuckets[8] = {1, 10, 60, 300, 900, 3600, 14400, 1e300};
  auto observe = [&](Hist& h, double v) {
    if (v < 0) v = 0;
    for (int i = 0; i < 8; ++i) if (v <= kBuckets[i]) { ++h.b[i]; break; }   // stored per bucket, cumulated when printed
    h.sum += v; ++h.count;
  };
  std::lock_guard<std::mutex> g(stat_mu_);
  if (!accounted_.insert(t->id).second) return false;
  ++finished_total_[t->kind + "|" + t->state];
  if (t->error.rfind("lost", 0) == 0) ++lost_total_;
  if (t->started > 0) {
    observe(run_hist_[t->kind], t->finished - t->started);
    observe(wait_hist_[t->kind], t->started - t->created);
  } else {
    observe(wait_hist_[t->kind], t->finished - t->created);   // left the queue without running: cancelled, lease expired
  }
  cpu_user_[t->kind] += t->usage.get("cpu_user").as_double();
  cpu_sys_[t->kind] += t->usage.get("cpu_sys").as_double();
  io_read_bytes_[t->kind] += t->usage.get("io_read_blocks").as_int() * 512;
  io_write_bytes_[t->kind] += t->usage.get("io_write_blocks").as_int() * 512;
  out_bytes_[t->kind] += t->usage.get("disk_bytes").as_int();
  if (t->state == "succeeded" || t->state == "failed") {
    long long peak = t->usage.get("peak_rss_bytes").as_int();
    if (peak > 0) {
      auto& d = peak_by_kind_[t->kind];
      d.push_back(peak);
      if (d.size() > 8) d.pop_front();
    }
  }
  return true;
}

// What the next task of this kind will probably need at its peak: the largest of the last few finished ones, else the declared limit.
long long Farm::mem_estimate(const std::string& kind, long long declared) {
  std::lock_guard<std::mutex> g(stat_mu_);
  auto it = peak_by_kind_.find(kind);
  if (it == peak_by_kind_.end() || it->second.empty()) return declared;
  return *std::max_element(it->second.begin(), it->second.end());
}

long long Farm::state_size() {
  if (mono() - state_at_.load() > cfg_.state_scan_interval) {   // stale: ask the maintenance thread, answer with what it last measured
    { std::lock_guard<std::mutex> g(maint_mu_); scan_due_ = true; }
    maint_cv_.notify_one();
  }
  return state_bytes_.load();
}

// Walks the store off every request path. Each pass publishes its result atomically; a stalled disk only makes the numbers stale.
void Farm::maintenance() {
  for (;;) {
    bool scan, gc;
    {
      std::unique_lock<std::mutex> l(maint_mu_);
      maint_cv_.wait_for(l, std::chrono::seconds(5), [this] { return halt_.load() || gc_due_ || scan_due_; });
      if (halt_) return;
      scan = scan_due_; gc = gc_due_;
      scan_due_ = gc_due_ = false;
    }
    try {
      if (scan) { long long n = tree_size(tasks_dir_); state_bytes_ = n; state_at_ = mono(); }
      if (gc) collect();
    } catch (const std::exception& e) { log_event("maintenance.error", Json(Json::Obj{{"error", std::string(e.what())}})); }
  }
}

void Farm::save(const TaskPtr& t) {
  if (t->terminal()) {
    if (account(t)) publish_task("task.finished", t);   // the first time this task is seen finished
    if (pool_gate_) pool_gate_->finished(t);
  }
  std::lock_guard<std::mutex> g(save_mu_);  // saves come from request, scheduler and waiter threads
  mkdirs(task_dir(t->id));
  write_atomic(task_dir(t->id) + "/task.json", t->to_json(true).dump());
}

int Farm::read_exit(const std::string& dir) {
  std::string s;
  if (!read_file(dir + "/exit", &s)) return -1000;
  return atoi(s.c_str());
}

void Farm::recover() {
  DIR* d = opendir(tasks_dir_.c_str());
  if (!d) return;
  std::vector<std::string> names;
  while (struct dirent* e = readdir(d)) if (valid_id(e->d_name)) names.push_back(e->d_name);
  closedir(d);
  std::sort(names.begin(), names.end());
  for (const auto& n : names) {
    std::string txt;
    Json j;
    std::string err;
    if (!read_file(tasks_dir_ + "/" + n + "/task.json", &txt) || !Json::parse(txt, &j, &err)) continue;
    auto t = std::make_shared<Task>();
    if (!Task::from_json(j, t.get()) || t->id != n) continue;
    seq_ = std::max(seq_, t->seq);
    tasks_[t->id] = t;
    if (t->terminal()) { std::lock_guard<std::mutex> sg(stat_mu_); accounted_.insert(t->id); }
    if (t->state == "running") reconcile(t);
    else if (t->state == "queued") sched_.add_queued(t);
  }
}

// A task recorded as running: re-adopt it if the very same process is alive, else settle it from its exit file.
void Farm::reconcile(const TaskPtr& t) {
  if (t->pid > 0 && !t->proc_start.empty() && proc_start_matches(t->pid, t->proc_start)) {
    auto rt = std::make_shared<Runtime>();
    rt->pid = t->pid; rt->adopted = true;
    rt_[t->id] = rt;
    sched_.add_running(t);
    if (pool_gate_) pool_gate_->adopt(t);
    spawn_waiter(t, rt);
    { std::lock_guard<std::mutex> sg(stat_mu_); ++adopted_total_; }
    log_event("task.adopted", Json(Json::Obj{{"task", t->id}, {"pid", t->pid}}));
    return;
  }
  int code = read_exit(task_dir(t->id));
  t->finished = clock_();
  if (code == -1000) { t->state = "failed"; t->error = "lost: process gone and exit status unknown after restart"; }
  else {
    t->state = code == 0 ? "succeeded" : "failed";
    if (code < 128) t->exit_code = code;
    if (code != 0) t->error = "exit status " + std::to_string(code);
  }
  save(t);
  log_event("task.settled", Json(Json::Obj{{"task", t->id}, {"state", t->state}}));
}

TaskPtr Farm::find(const std::string& id) {
  std::lock_guard<std::recursive_mutex> g(mu_);
  auto it = tasks_.find(id);
  return it == tasks_.end() ? nullptr : it->second;
}

TaskPtr Farm::owned(const Client& c, const std::string& id) {
  auto t = valid_id(id) ? find(id) : nullptr;
  if (!t || (t->client != c.name && !c.admin())) throw ApiError{404, "not_found", "no such task"};  // do not reveal other clients' ids
  return t;
}

Json Farm::public_view(const TaskPtr& t) {
  Json o = t->to_json(false);
  if (t->state == "running") {   // how long since it last wrote anything: what tells a slow task from a silent one
    struct stat st;
    double last = stat((task_dir(t->id) + "/log").c_str(), &st) == 0 ? static_cast<double>(st.st_mtime) : t->started;
    last = std::max(last, t->started);
    if (last > 0) o["log_age_s"] = static_cast<long long>(std::max(0.0, static_cast<double>(::time(nullptr)) - last));
  }
  if (!cfg_.artifact_base_url.empty() && t->terminal()) {
    std::string b = cfg_.artifact_base_url;
    while (!b.empty() && b.back() == '/') b.pop_back();
    o["artifacts_url"] = b + "/" + t->id;
  }
  return o;
}

Limits Farm::limits_from(const Json& req, const Limits& base, const Limits& mx) {
  Limits L = base;
  struct F { const char* k; long long* v; long long mx; };
  F fs[] = {{"wall_seconds", &L.wall_seconds, mx.wall_seconds}, {"cpu_seconds", &L.cpu_seconds, mx.cpu_seconds},
            {"mem_bytes", &L.mem_bytes, mx.mem_bytes}, {"disk_bytes", &L.disk_bytes, mx.disk_bytes},
            {"log_bytes", &L.log_bytes, mx.log_bytes}};
  for (auto& f : fs) {
    if (!req.has(f.k)) continue;
    if (!is_pos_int(req.get(f.k))) bad(std::string("resources.") + f.k + " must be a positive integer");
    if (req.get(f.k).as_int() > f.mx) {
      ApiError e{422, "exceeds_capacity", std::string("resources.") + f.k + " above this node's maximum"};
      e.extra["maximum"] = f.mx;
      throw e;
    }
    *f.v = req.get(f.k).as_int();
  }
  if (req.has("cpus")) {
    if (!is_pos_int(req.get("cpus"))) bad("resources.cpus must be a positive integer");
    L.cpus = static_cast<int>(req.get("cpus").as_int());
  }
  HostTotals tot = res_.totals();
  if (L.cpus > tot.cpus || (tot.mem_total && L.mem_bytes > tot.mem_total) || L.disk_bytes > tot.disk_total) {
    ApiError e{422, "exceeds_capacity", "resource hints exceed this node's totals"};
    Json r = Json::object();
    r["cpus"] = tot.cpus; r["mem_total"] = tot.mem_total; r["disk_total"] = tot.disk_total; r["disk_free"] = tot.disk_free;
    e.extra["resources"] = r;
    throw e;
  }
  return L;
}

double Farm::grace_for(const std::string& task_id) {
  auto t = find(task_id);
  if (t) { auto k = cfg_.kinds.find(t->kind); if (k != cfg_.kinds.end() && k->second.kill_grace >= 0) return k->second.kill_grace; }
  return cfg_.kill_grace;
}

bool Farm::may_run(const Client& c, const std::string& kind) const {
  auto k = cfg_.kinds.find(kind);
  if (k == cfg_.kinds.end() || !c.kind_ok(kind)) return false;
  if (!k->second.run_as_root) return true;
  return c.root_kinds.count("*") || c.root_kinds.count(kind) || c.kinds.count(kind);   // a token must name a root kind; "*" is not enough
}

static std::vector<gid_t> user_groups(const struct passwd* pw) {
  if (!pw) return {};
#ifdef __APPLE__
  int n = 64;
  std::vector<int> raw(static_cast<size_t>(n));
  while (getgrouplist(pw->pw_name, static_cast<int>(pw->pw_gid), raw.data(), &n) < 0) raw.resize(static_cast<size_t>(n));
  raw.resize(static_cast<size_t>(n));
  std::vector<gid_t> out;
  out.reserve(raw.size());
  for (int g : raw) out.push_back(static_cast<gid_t>(g));
  return out;
#else
  int n = 64;
  std::vector<gid_t> out(static_cast<size_t>(n));
  while (getgrouplist(pw->pw_name, pw->pw_gid, out.data(), &n) < 0) out.resize(static_cast<size_t>(n));
  out.resize(static_cast<size_t>(n));
  return out;
#endif
}

Client Farm::unix_client(long uid) const {
  Client c;
  struct passwd* pw = getpwuid(static_cast<uid_t>(uid));
  std::string user = pw ? pw->pw_name : std::to_string(uid);
  c.name = "unix:" + user;
  c.uid = uid;
  if (uid == 0 || static_cast<uid_t>(uid) == geteuid()) { c.scopes = {"admin"}; c.root_kinds = {"*"}; return c; }
  c.scopes = {"read", "submit"};
  if (pw) {
    std::vector<gid_t> gs = user_groups(pw);
    for (const auto& kv : cfg_.kinds) {
      if (!kv.second.run_as_root) continue;
      for (const auto& gn : kv.second.allow_unix_groups) {
        struct group* g = getgrnam(gn.c_str());
        if (g && std::find(gs.begin(), gs.end(), g->gr_gid) != gs.end()) c.root_kinds.insert(kv.first);
      }
    }
  }
  return c;
}

Json Farm::submit(const Client& c, const Json& body) {
  if (!body.is_object()) bad("body must be an object");
  std::string kind = body.get("kind").str();
  auto kit = cfg_.kinds.find(kind);
  if (kit == cfg_.kinds.end()) throw ApiError{422, "unknown_kind", "unsupported task kind"};
  if (kit->second.run_as_root) {
    if (geteuid() != 0) throw ApiError{503, "misconfigured", "this kind runs as root and farmd does not"};
  } else if (geteuid() == 0 && kit->second.run_as_submitter && c.uid > 0) {
    // runs as the unix-socket peer itself: it needs an account (uid -> user, primary group)
    if (!getpwuid(static_cast<uid_t>(c.uid))) throw ApiError{403, "forbidden", "the submitting user has no account on this host"};
  } else if (geteuid() == 0 && cfg_.run_as.empty()) {
    throw ApiError{503, "misconfigured", "running as root without run_as; tasks refused"};
  }
  if (!may_run(c, kind)) throw ApiError{403, "forbidden", kit->second.run_as_root ? "this client may not run that root kind" : "this token may not run that kind"};
  if (!kit->second.verbs.empty()) {
    const Json& va = body.get("args");
    if (!va.is_array() || va.arr().empty() || !va.arr()[0].is_string() ||
        std::find(kit->second.verbs.begin(), kit->second.verbs.end(), va.arr()[0].as_string()) == kit->second.verbs.end())
      bad("the first argument of kind " + kind + " must be one of its verbs");
  }
  const Json& a = body.get("args");
  std::vector<std::string> args;
  if (body.has("args") && !a.is_array()) bad("args must be a list of strings");
  for (const auto& x : a.arr()) {
    if (!x.is_string() || x.as_string().size() > 4096 || x.as_string().find('\0') != std::string::npos) bad("args must be a list of strings");
    args.push_back(x.as_string());
  }
  if (static_cast<int>(args.size()) > kit->second.max_args) bad("too many args for kind " + kind);
  if (!kit->second.arg_pattern.empty()) {
    std::regex re(kit->second.arg_pattern);
    for (size_t i = kit->second.verbs.empty() ? 0 : 1; i < args.size(); i++)   // with verbs, the verb itself is already checked
      if (!std::regex_match(args[i], re)) bad("an argument does not match this kind's pattern");
  }
  long long prio = body.has("priority") ? (body.get("priority").is_int() ? body.get("priority").as_int() : 1000) : 0;
  if (prio < -100 || prio > 100) bad("priority must be an integer from -100 to 100");
  std::map<std::string, std::string> labels;
  if (body.has("labels")) {
    const Json& l = body.get("labels");
    if (!l.is_object() || l.obj().size() > 32) bad("labels must be an object of short strings");
    for (const auto& kv : l.obj()) {
      if (!kv.second.is_string() || kv.first.empty() || kv.first.size() > 64 || kv.second.as_string().size() > 256) bad("labels must be an object of short strings");
      labels[kv.first] = kv.second.as_string();
    }
  }
  std::string rid = body.has("idempotency_key") ? body.get("idempotency_key").str() : body.get("request_id").str();
  if (body.has("idempotency_key") || body.has("request_id")) {
    static const std::regex ridre("[A-Za-z0-9_.-]{1,64}");
    if (!std::regex_match(rid, ridre)) bad("bad request_id");
  }
  std::map<std::string, std::string> inputs;
  if (body.has("inputs")) {
    if (!body.get("inputs").is_object()) bad("inputs must be an object");
    long long total = 0;
    for (const auto& kv : body.get("inputs").obj()) {
      std::string data;
      if (!safe_relpath(kv.first) || !kv.second.is_string()) bad("bad input name");
      if (!b64decode(kv.second.as_string(), &data)) bad("input is not base64");
      total += static_cast<long long>(data.size());
      if (total > cfg_.max_inputs_bytes) throw ApiError{422, "exceeds_capacity", "inputs too large"};
      inputs[kv.first] = data;
    }
  }
  long long lease = 0;
  std::string on_stall;
  if (body.has("on_stall")) {
    on_stall = body.get("on_stall").str();
    if (on_stall != "retry" && on_stall != "fail") bad("on_stall must be \"retry\" or \"fail\"");
  }
  if (body.has("lease_seconds")) {
    const Json& l = body.get("lease_seconds");
    if (!l.is_int() || l.as_int() < 1 || l.as_int() > cfg_.lease_max_seconds) bad("lease_seconds must be an integer from 1 to lease_max_seconds");
    lease = l.as_int();
  }
  std::vector<std::string> packages;
  if (body.has("requires")) {
    const Json& pk = body.get("requires").get("packages");
    if (!body.get("requires").is_object() || !pk.is_array() || pk.arr().size() > 256) bad("requires must be {\"packages\": [names]}");
    for (const auto& x : pk.arr()) {
      if (!x.is_string() || !valid_package_name(x.as_string())) bad("bad package name in requires");
      packages.push_back(x.as_string());
    }
  }
  const Kind& kd = cfg_.kinds.at(kind);
  Limits res = limits_from(body.get("resources"), kd.has_limits ? kd.def : cfg_.def, kd.has_limits ? kd.max : cfg_.max);

  std::lock_guard<std::recursive_mutex> g(mu_);
  if (!rid.empty()) {
    for (const auto& kv : tasks_) {
      if (kv.second->client == c.name && kv.second->request_id == rid) {
        Json d = public_view(kv.second);
        d["idempotent_replay"] = true;
        return d;
      }
    }
  }
  auto t = std::make_shared<Task>();
  t->id = new_id(); t->client = c.name; t->kind = kind; t->args = args; t->host_packages = packages; t->priority = static_cast<int>(prio); t->labels = labels;
  if (geteuid() == 0 && kd.run_as_submitter && c.uid > 0) {
    struct passwd* pw = getpwuid(static_cast<uid_t>(c.uid));
    if (pw) { t->submit_uid = static_cast<long>(pw->pw_uid); t->submit_gid = static_cast<long>(pw->pw_gid); }
  }
  t->res = res; t->created = clock_(); t->request_id = rid; t->seq = ++seq_; t->on_stall = on_stall;
  t->lease_seconds = lease; t->lease_expires = lease ? clock_() + static_cast<double>(lease) : 0;
  if (auto r = sched_.admit(t)) {
    ++rejected_;
    log_event("task.rejected", Json(Json::Obj{{"client", c.name}, {"code", r->code}, {"utilization", r->util.max}}));
    ApiError e{r->status, r->code, r->reason};
    e.extra["state"] = "rejected"; e.extra["reason"] = r->reason; e.extra["retry_after"] = r->retry_after;
    e.extra["utilization"] = r->util.to_json();
    Json th = Json::object();
    th["run"] = cfg_.sched.run; th["reject"] = cfg_.sched.reject;
    e.extra["thresholds"] = th;
    Json bl = Json::object();
    bl["length"] = r->backlog_length; bl["max"] = r->backlog_max;
    e.extra["backlog"] = bl;
    throw e;
  }
  std::string d = task_dir(t->id);
  for (const char* sub : {"", "/in", "/out", "/work", "/tmp"}) mkdirs(d + sub);
  for (const auto& kv : inputs) {
    std::string p = d + "/in/" + kv.first;
    size_t sl = p.rfind('/');
    mkdirs(p.substr(0, sl));
    write_atomic(p, kv.second);
  }
  save(t);
  tasks_[t->id] = t;
  ++submitted_;
  log_event("task.submitted", Json(Json::Obj{{"task", t->id}, {"client", c.name}, {"kind", kind}, {"priority", t->priority}}));
  publish_task("task.queued", t);
  pump();
  return public_view(t);
}

void Farm::publish_task(const char* type, const TaskPtr& t) {
  Json labels = Json::object();
  for (const auto& kv : t->labels) labels[kv.first] = kv.second;
  Json d = Json::object();
  d["id"] = t->id; d["kind"] = t->kind; d["labels"] = labels; d["created"] = t->created;
  std::string ty = type;
  if (ty == "task.queued") {
    d["state"] = "queued"; d["priority"] = static_cast<long long>(t->priority);
    d["resources"] = Json(Json::Obj{{"cpu_seconds", Json(t->res.cpu_seconds)}, {"mem_bytes", Json(t->res.mem_bytes)}, {"disk_bytes", Json(t->res.disk_bytes)}, {"wall_seconds", Json(t->res.wall_seconds)}});
  } else if (ty == "task.started") {
    d["pid"] = static_cast<long long>(t->pid);
  } else {
    d["state"] = t->state; d["exit_code"] = static_cast<long long>(t->exit_code); d["error"] = t->error;
    d["wall_seconds"] = t->started > 0 && t->finished >= t->started ? t->finished - t->started : 0.0;
  }
  bus_.publish(ty, t->client, d);
}

// Once a tick: a status sample every 10 s (and at once when the admission level changes), mesh membership changes.
void Farm::publish_tick() {
  double n = clock_();
  std::string acc = sched_.accepting();
  bool changed = !accepting_seen_.empty() && acc != accepting_seen_;
  if (changed) bus_.publish("node.accepting", "", Json(Json::Obj{{"from", Json(accepting_seen_)}, {"to", Json(acc)}, {"utilization", util_().to_json()}}));
  accepting_seen_ = acc;
  if (changed || n - status_at_ >= 10) {
    status_at_ = n;
    Json st = status();
    Json d = Json::object();
    d["accepting"] = st.get("accepting"); d["draining"] = sched_.draining(); d["running"] = st.get("running"); d["max_running"] = st.get("max_running");
    d["backlog"] = st.get("backlog"); d["utilization"] = st.get("utilization");
    bus_.publish("node.status", "", d);
  }
  if (mesh_) {
    Json ms = mesh_->members();
    std::set<std::string> now;
    for (const Json& m : ms.get("members").arr()) {
      std::string name = m.get("name").str(), st = m.get("state").str();
      now.insert(name);
      auto it = member_seen_.find(name);
      std::string from = it == member_seen_.end() ? "unknown" : it->second;
      if (from != st) bus_.publish("mesh.member", "", Json(Json::Obj{{"name", Json(name)}, {"endpoint", Json(m.get("endpoint").str())}, {"from", Json(from)}, {"to", Json(st)}}));
      member_seen_[name] = st;
    }
    for (auto it = member_seen_.begin(); it != member_seen_.end();) {
      if (now.count(it->first)) { ++it; continue; }
      bus_.publish("mesh.member", "", Json(Json::Obj{{"name", Json(it->first)}, {"endpoint", Json("")}, {"from", Json(it->second)}, {"to", Json("gone")}}));
      it = member_seen_.erase(it);
    }
  }
}

Json Farm::list(const Client& c, const std::string& state, const std::string& label, int limit) {
  std::vector<TaskPtr> ts;
  {
    std::lock_guard<std::recursive_mutex> g(mu_);
    for (const auto& kv : tasks_) if (kv.second->client == c.name || c.admin()) ts.push_back(kv.second);
  }
  std::sort(ts.begin(), ts.end(), [](const TaskPtr& a, const TaskPtr& b) { return a->seq < b->seq; });
  std::string lk, lv;
  size_t colon = label.find(':');
  if (!label.empty()) { lk = label.substr(0, colon); lv = colon == std::string::npos ? "" : label.substr(colon + 1); }
  Json arr = Json::array();
  std::lock_guard<std::recursive_mutex> g(mu_);
  std::vector<TaskPtr> match;
  long long active = 0;
  for (const auto& t : ts) {
    if (!state.empty() && t->state != state) continue;
    if (!label.empty()) { auto it = t->labels.find(lk); if (it == t->labels.end() || it->second != lv) continue; }
    if (!t->terminal()) active++;
    match.push_back(t);
  }
  // Past the limit, every unfinished task is still listed, with the newest finished ones: what is running must never be what was cut.
  long long finished_room = std::max(0LL, static_cast<long long>(limit) - active), finished_skip = static_cast<long long>(match.size()) - active - finished_room, omitted = 0;
  for (const auto& t : match) {
    if (t->terminal() && finished_skip > 0) { finished_skip--; omitted++; continue; }
    arr.push(public_view(t));
  }
  Json o = Json::object();
  o["tasks"] = arr;
  o["omitted"] = omitted;
  return o;
}

Json Farm::get(const Client& c, const std::string& id) {
  auto t = owned(c, id);
  std::lock_guard<std::recursive_mutex> g(mu_);
  Json d = public_view(t);
  auto it = rt_.find(id);
  if (it != rt_.end() && t->state == "running") d["usage"] = it->second->usage;
  return d;
}

Json Farm::update(const Client& c, const std::string& id, const Json& body) {
  if (!body.is_object()) bad("only priority, labels and resources may be updated");
  for (const auto& kv : body.obj()) if (kv.first != "priority" && kv.first != "labels" && kv.first != "resources") bad("only priority, labels and resources may be updated");
  Json out;
  {
    std::lock_guard<std::recursive_mutex> g(mu_);
    auto t = owned(c, id);
    Limits nr = t->res;
    if (body.has("resources")) {
      if (t->state != "queued") throw ApiError{409, "conflict", "resources can only change while queued"};
      auto kit = cfg_.kinds.find(t->kind);
      bool kl = kit != cfg_.kinds.end() && kit->second.has_limits;
      nr = limits_from(body.get("resources"), t->res, kl ? kit->second.max : cfg_.max);
    }
    if (body.has("priority")) {
      const Json& p = body.get("priority");
      if (!p.is_int() || p.as_int() < -100 || p.as_int() > 100) bad("priority must be an integer from -100 to 100");
    }
    std::map<std::string, std::string> labels;
    if (body.has("labels")) {
      const Json& l = body.get("labels");
      if (!l.is_object() || l.obj().size() > 32) bad("labels must be an object of short strings");
      for (const auto& kv : l.obj()) {
        if (!kv.second.is_string() || kv.first.empty() || kv.first.size() > 64) bad("labels must be an object of short strings");
        labels[kv.first] = kv.second.as_string();
      }
      t->labels = labels;
    }
    if (body.has("resources")) t->res = nr;
    if (body.has("priority")) { t->priority = static_cast<int>(body.get("priority").as_int()); if (t->state == "queued") sched_.reprioritize(); }
    save(t);
    out = public_view(t);
  }
  pump();
  return out;
}

Json Farm::cancel(const Client& c, const std::string& id) {
  std::lock_guard<std::recursive_mutex> g(mu_);
  auto t = owned(c, id);
  if (t->state == "queued") {
    sched_.remove_queued(id);
    t->state = "cancelled"; t->finished = clock_(); t->error = "cancelled while queued";
    save(t);
    return public_view(t);
  }
  if (t->state == "running") { stop_task(id, "cancel", "cancelled"); return public_view(t); }
  throw ApiError{409, "conflict", "task already " + t->state};
}

void Farm::remove(const Client& c, const std::string& id) {
  {
    std::lock_guard<std::recursive_mutex> g(mu_);
    auto t = owned(c, id);
    if (!t->terminal()) throw ApiError{409, "conflict", "task is " + t->state + "; cancel it first"};
    tasks_.erase(id);   // unreachable from here on; the (possibly slow) tree removal happens without the lock
  }
  remove_tree(task_dir(id));
}

Json Farm::heartbeat(const Client& c, const std::string& id) {
  std::lock_guard<std::recursive_mutex> g(mu_);
  auto t = owned(c, id);
  if (t->terminal()) throw ApiError{409, "conflict", "task already " + t->state};
  if (!t->lease_seconds) throw ApiError{409, "conflict", "task has no lease"};
  t->lease_expires = clock_() + static_cast<double>(t->lease_seconds);
  save(t);
  return public_view(t);
}

void Farm::expire_leases() {
  double n = clock_();
  std::lock_guard<std::recursive_mutex> g(mu_);
  for (auto& kv : tasks_) {
    auto& t = kv.second;
    if ((t->state == "queued" || t->state == "running") && t->lease_expires > 0 && n > t->lease_expires) {
      { std::lock_guard<std::mutex> sg(stat_mu_); ++lease_expired_total_; }
      log_event("task.lease_expired", Json(Json::Obj{{"task", t->id}}));
      if (t->state == "queued") {
        sched_.remove_queued(t->id);
        t->state = "cancelled"; t->finished = n; t->error = "lease expired";
        save(t);
      } else {
        stop_task(t->id, "lease expired", "failed");
      }
    }
  }
}

std::string Farm::logs(const Client& c, const std::string& id, long long offset, long long limit, long long* size) {
  owned(c, id);
  std::string p = task_dir(id) + "/log";
  struct stat st;
  *size = 0;
  if (stat(p.c_str(), &st) != 0) return "";
  *size = st.st_size;
  limit = std::max(0LL, std::min(limit, 4LL << 20));
  std::ifstream f(p, std::ios::binary);
  f.seekg(std::max(0LL, offset));
  std::string out(static_cast<size_t>(limit), '\0');
  f.read(&out[0], limit);
  out.resize(static_cast<size_t>(f.gcount()));
  return out;
}

Json Farm::artifacts(const Client& c, const std::string& id) {
  owned(c, id);
  std::string base = task_dir(id) + "/out";
  Json arr = Json::array();
  std::vector<std::pair<std::string, long long>> found;
  std::vector<std::string> stack{""};
  while (!stack.empty()) {
    std::string rel = stack.back();
    stack.pop_back();
    DIR* d = opendir((base + (rel.empty() ? "" : "/" + rel)).c_str());
    if (!d) continue;
    while (struct dirent* e = readdir(d)) {
      if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
      std::string r = rel.empty() ? e->d_name : rel + "/" + e->d_name;
      struct stat st;
      if (lstat((base + "/" + r).c_str(), &st) != 0) continue;
      if (S_ISDIR(st.st_mode)) stack.push_back(r);
      else if (S_ISREG(st.st_mode)) found.emplace_back(r, st.st_size);
    }
    closedir(d);
  }
  std::sort(found.begin(), found.end());
  for (const auto& f : found) { Json o = Json::object(); o["path"] = f.first; o["size"] = f.second; arr.push(o); }
  Json o = Json::object();
  o["artifacts"] = arr;
  return o;
}

std::string Farm::artifact_path(const Client& c, const std::string& id, const std::string& rel) {
  owned(c, id);
  if (!safe_relpath(rel)) bad("bad artifact path");
  std::string base = task_dir(id) + "/out", p = base + "/" + rel;
  struct stat st;
  char rb[4096], rp[4096];
  if (lstat(p.c_str(), &st) != 0 || !S_ISREG(st.st_mode) || !realpath(base.c_str(), rb) || !realpath(p.c_str(), rp) || std::string(rp) != std::string(rb) + "/" + rel)
    throw ApiError{404, "not_found", "no such artifact"};
  return p;
}

Json Farm::capabilities(const Client& c) {
  Json o = Json::object();
  o["farmd_version"] = version_; o["api_version"] = 1;
  o["api_versions"] = Json(Json::Arr{Json(1)});
  Json feat = Json::array();
  for (const char* f : {"tasks", "priority", "backlog", "cancel", "artifacts", "logs", "idempotency-key", "leases", "drain", "metrics", "openapi",
                        "readiness", "adopt-on-restart", "events", "events-sse"})
    feat.push(f);
  if (mesh_) feat.push("mesh");
  feat.push("srcsync");   // POST /v1/srcsync/assemble, /v1/srcsync/gc, GET /v1/srcsync/jobs/<id>
  feat.push("srcsync-v2");   // reads shard manifests of version 2 (nested shards); a dispatcher publishes version 1 while a worker lacks this
  if (updater_ && updater_->enabled()) {
    feat.push("update-push");
    feat.push("update-apply-now");
    if (!cfg_.update.url.empty()) feat.push("update-pull");
    if (!cfg_.update.allowed_signers.empty() || !cfg_.update.pinned_digests.empty()) feat.push("update-verify");
  }
  if (std::string(runner_->name()) != "process") feat.push(std::string("runner-") + runner_->name());
  if (mdns_) feat.push("mdns");
  if (tls_) feat.push("tls");
  if (mtls_) feat.push("mtls");
  o["features"] = feat;
  o["runner"] = runner_->name(); o["auth"] = auth_open_ ? "open" : "token";
  struct utsname u;
  uname(&u);
  o["os"] = u.sysname; o["os_release"] = u.release;
  o["arch"] = strcmp(u.machine, "arm64") == 0 ? "aarch64" : u.machine;
  o["abi"] = (strcmp(u.machine, "x86_64") == 0 || strcmp(u.machine, "amd64") == 0) ? "amd64" : (strcmp(u.machine, "arm64") == 0 || strcmp(u.machine, "aarch64") == 0) ? "aarch64" : u.machine;   // the ABI names of the farm (--abis, the platforms)
  o["node"] = cfg_.node;
  auto lim = [](const Limits& L) {
    Json l = Json::object();
    l["wall_seconds"] = L.wall_seconds; l["cpu_seconds"] = L.cpu_seconds; l["mem_bytes"] = L.mem_bytes; l["disk_bytes"] = L.disk_bytes; l["log_bytes"] = L.log_bytes;
    return l;
  };
  Json kinds = Json::array();
  for (const auto& kv : cfg_.kinds) {
    if (!may_run(c, kv.first)) continue;
    Json k = Json::object();
    k["name"] = kv.first; k["description"] = kv.second.description; k["max_args"] = kv.second.max_args;
    if (kv.second.has_limits) { k["limits"] = lim(kv.second.max); k["default_limits"] = lim(kv.second.def); }
    k["arg_pattern"] = kv.second.arg_pattern.empty() ? Json() : Json(kv.second.arg_pattern);
    if (kv.second.run_as_root) k["run_as"] = "root";
    else if (kv.second.run_as_submitter) k["run_as"] = "submitter";
    if (!kv.second.verbs.empty()) { Json v = Json::array(); for (const auto& w : kv.second.verbs) v.push(w); k["verbs"] = v; }
    if (kv.second.kill_grace >= 0) k["kill_grace_seconds"] = kv.second.kill_grace;
    kinds.push(k);
  }
  o["kinds"] = kinds;
  o["limits"] = lim(cfg_.max); o["default_limits"] = lim(cfg_.def);
  HostTotals t = res_.totals();
  Json r = Json::object();
  r["cpus"] = t.cpus; r["mem_total"] = t.mem_total; r["disk_total"] = t.disk_total; r["disk_free"] = t.disk_free;
  o["resources"] = r;
  o["utilization"] = util_().to_json();
  Json th = Json::object();
  th["run"] = cfg_.sched.run; th["reject"] = cfg_.sched.reject;
  o["thresholds"] = th;
  Json bl = Json::object();
  bl["length"] = static_cast<long long>(sched_.queue().size()); bl["max"] = cfg_.sched.max_backlog;
  o["backlog"] = bl;
  Json up = Json::object();
  up["enabled"] = false; up["mode"] = "off";
  o["update"] = up;
  return o;
}

Json Farm::status() {
  Json o = Json::object();
  o["accepting"] = sched_.accepting();
  o["utilization"] = util_().to_json();
  Json th = Json::object();
  th["run"] = cfg_.sched.run; th["reject"] = cfg_.sched.reject;
  o["thresholds"] = th;
  Json bl = Json::object();
  bl["length"] = static_cast<long long>(sched_.queue().size()); bl["max"] = cfg_.sched.max_backlog;
  o["backlog"] = bl;
  o["running"] = static_cast<long long>(sched_.running_count()); o["max_running"] = cfg_.sched.max_running;
  o["draining"] = sched_.draining();
  Json counts = Json::object();
  {
    std::lock_guard<std::recursive_mutex> g(mu_);
    for (const auto& kv : tasks_) counts[kv.second->state] = counts.get(kv.second->state).as_int() + 1;
    Json ct = Json::object();
    ct["submitted"] = submitted_; ct["rejected"] = rejected_;
    o["counters"] = ct;
  }
  o["counts"] = counts;
  o["storage"] = storage();
  {  // the node's own memory sense: what each kind of task has needed at its peak, and what is free beyond what running tasks have yet to claim
    Json adm = Json::object(), est = Json::object();
    {
      std::lock_guard<std::mutex> g(stat_mu_);
      for (const auto& kv : peak_by_kind_)
        if (!kv.second.empty()) est[kv.first] = *std::max_element(kv.second.begin(), kv.second.end());
    }
    adm["mem_estimate_bytes"] = est;
    o["admission"] = adm;
  }
  return o;
}

Json Farm::storage() {
  HostTotals tot = res_.totals();
  Json o = Json::object();
  o["disk_total"] = tot.disk_total; o["disk_free"] = tot.disk_free; o["disk_used"] = tot.disk_total - tot.disk_free;
  o["state_bytes"] = state_size();
  long long r = 0, w = 0, out = 0;
  {
    std::lock_guard<std::mutex> g(stat_mu_);
    for (const auto& kv : io_read_bytes_) r += kv.second;
    for (const auto& kv : io_write_bytes_) w += kv.second;
    for (const auto& kv : out_bytes_) out += kv.second;
  }
  o["task_io_read_bytes"] = r; o["task_io_write_bytes"] = w; o["task_output_bytes"] = out;
  long long hr = 0, hw = 0;
  if (disk_io(&hr, &hw)) { o["io_read_bytes"] = hr; o["io_write_bytes"] = hw; }   // the host disks since boot; the page turns two samples into a rate
  return o;
}

Json Farm::drain(bool on) {
  sched_.set_draining(on);
  log_event("drain", Json(Json::Obj{{"on", on}}));
  bus_.publish("node.drain", "", Json(Json::Obj{{"draining", Json(on)}}));
  Json o = Json::object();
  o["draining"] = on; o["running"] = static_cast<long long>(sched_.running_count());
  return o;
}

bool Farm::ready(Json* body) {
  bool stale = clock_() - last_tick_ > std::max(10.0, 20 * cfg_.tick);
  bool writable = access(root_.c_str(), W_OK) == 0;
  bool ok = !sched_.draining() && !stale && writable;
  Json o = Json::object();
  o["ready"] = ok; o["draining"] = sched_.draining(); o["loop_alive"] = !stale; o["state_dir_writable"] = writable;
  *body = o;
  return ok;
}

std::string Farm::metrics() {
  Util u = util_();
  std::ostringstream m;
  m << "# HELP farmd_info Build information.\n# TYPE farmd_info gauge\nfarmd_info{version=\"" << version_ << "\",api=\"1\"} 1\n# TYPE farmd_utilization gauge\n";
  m << "farmd_utilization{resource=\"cpu\"} " << u.cpu << "\nfarmd_utilization{resource=\"mem\"} " << u.mem << "\nfarmd_utilization{resource=\"disk\"} " << u.disk
    << "\nfarmd_utilization{resource=\"max\"} " << u.max << "\n";
  if (u.has_means) {
    m << "# HELP farmd_utilization_mean Rolling mean of a utilization signal over a window (signal cpu|mem|disk|io|load|max; window 1m|5m).\n# TYPE farmd_utilization_mean gauge\n";
    for (const auto& w : {std::make_pair("1m", &u.mean_1m), std::make_pair("5m", &u.mean_5m)}) {
      const UtilMean& a = *w.second;
      const std::pair<const char*, double> sig[] = {{"cpu", a.cpu}, {"mem", a.mem}, {"disk", a.disk}, {"io", a.io}, {"load", a.load}, {"max", a.max}};
      for (const auto& s : sig) m << "farmd_utilization_mean{signal=\"" << s.first << "\",window=\"" << w.first << "\"} " << s.second << "\n";
    }
    m << "# TYPE farmd_utilization_reject_mean gauge\nfarmd_utilization_reject_mean " << u.gate << "\n";
  }
  m << "# TYPE farmd_tasks gauge\n";
  std::map<std::string, int> counts{{"queued", 0}, {"running", 0}, {"succeeded", 0}, {"failed", 0}, {"cancelled", 0}};
  {
    std::lock_guard<std::recursive_mutex> g(mu_);
    for (const auto& kv : tasks_) ++counts[kv.second->state];
  }
  for (const auto& kv : counts) m << "farmd_tasks{state=\"" << kv.first << "\"} " << kv.second << "\n";
  m << "# TYPE farmd_backlog_length gauge\nfarmd_backlog_length " << sched_.queue().size() << "\n# TYPE farmd_backlog_max gauge\nfarmd_backlog_max "
    << cfg_.sched.max_backlog << "\n# TYPE farmd_draining gauge\nfarmd_draining " << (sched_.draining() ? 1 : 0)
    << "\n# TYPE farmd_submitted_total counter\nfarmd_submitted_total " << submitted_ << "\n# TYPE farmd_rejected_total counter\nfarmd_rejected_total "
    << rejected_ << "\n# TYPE farmd_uptime_seconds gauge\nfarmd_uptime_seconds " << static_cast<long long>(clock_() - started_at_) << "\n";
  // per kind: what is running or waiting now, and how old; then what finished in this process, how long it took and how long it waited
  {
    std::map<std::string, std::pair<int, int>> now;            // kind -> running, queued
    double oldest_q = 0, oldest_r = 0, t = clock_();
    {
      std::lock_guard<std::recursive_mutex> g(mu_);
      for (const auto& kv : tasks_) {
        const auto& k = kv.second;
        if (k->state == "running") { ++now[k->kind].first; oldest_r = std::max(oldest_r, t - (k->started > 0 ? k->started : k->created)); }
        else if (k->state == "queued") { ++now[k->kind].second; oldest_q = std::max(oldest_q, t - k->created); }
      }
    }
    m << "# TYPE farmd_tasks_by_kind gauge\n";
    for (const auto& kv : now) {
      m << "farmd_tasks_by_kind{kind=\"" << kv.first << "\",state=\"running\"} " << kv.second.first << "\n";
      m << "farmd_tasks_by_kind{kind=\"" << kv.first << "\",state=\"queued\"} " << kv.second.second << "\n";
    }
    m << "# TYPE farmd_oldest_task_age_seconds gauge\nfarmd_oldest_task_age_seconds{state=\"running\"} " << static_cast<long long>(oldest_r)
      << "\nfarmd_oldest_task_age_seconds{state=\"queued\"} " << static_cast<long long>(oldest_q) << "\n";
    std::lock_guard<std::mutex> sg(stat_mu_);
    static const char* le[8] = {"1", "10", "60", "300", "900", "3600", "14400", "+Inf"};
    m << "# HELP farmd_tasks_finished_total Tasks that finished in this process, by kind and final state.\n# TYPE farmd_tasks_finished_total counter\n";
    for (const auto& kv : finished_total_) {
      size_t bar = kv.first.find('|');
      m << "farmd_tasks_finished_total{kind=\"" << kv.first.substr(0, bar) << "\",state=\"" << kv.first.substr(bar + 1) << "\"} " << kv.second << "\n";
    }
    auto hist = [&](const char* name, const char* help, const std::map<std::string, Hist>& h) {
      m << "# HELP " << name << " " << help << "\n# TYPE " << name << " histogram\n";
      for (const auto& kv : h) {
        long long cum = 0;
        for (int i = 0; i < 8; ++i) { cum += kv.second.b[i]; m << name << "_bucket{kind=\"" << kv.first << "\",le=\"" << le[i] << "\"} " << cum << "\n"; }
        m << name << "_sum{kind=\"" << kv.first << "\"} " << kv.second.sum << "\n" << name << "_count{kind=\"" << kv.first << "\"} " << kv.second.count << "\n";
      }
    };
    hist("farmd_task_run_seconds", "Wall time a task ran.", run_hist_);
    hist("farmd_task_wait_seconds", "Time a task waited in the queue (created to started, or to its end if it never started).", wait_hist_);
    {
      HostTotals tot = res_.totals();
      m << "# HELP farmd_disk_bytes The filesystem holding the work root.\n# TYPE farmd_disk_bytes gauge\nfarmd_disk_bytes{kind=\"total\"} " << tot.disk_total
        << "\nfarmd_disk_bytes{kind=\"free\"} " << tot.disk_free << "\nfarmd_disk_bytes{kind=\"used\"} " << (tot.disk_total - tot.disk_free)
        << "\n# HELP farmd_state_bytes Size of the task store (logs, inputs, outputs of retained tasks).\n# TYPE farmd_state_bytes gauge\nfarmd_state_bytes " << state_size() << "\n";
      long long hr = 0, hw = 0;
      if (disk_io(&hr, &hw))
        m << "# HELP farmd_disk_io_bytes_total Bytes the host disks have read and written since boot.\n# TYPE farmd_disk_io_bytes_total counter\nfarmd_disk_io_bytes_total{dir=\"read\"} "
          << hr << "\nfarmd_disk_io_bytes_total{dir=\"write\"} " << hw << "\n";
      m << "# HELP farmd_task_io_bytes_total Block I/O of finished tasks and their children (512-byte blocks), by kind and direction.\n# TYPE farmd_task_io_bytes_total counter\n";
      for (const auto& kv : io_read_bytes_) m << "farmd_task_io_bytes_total{kind=\"" << kv.first << "\",dir=\"read\"} " << kv.second << "\n";
      for (const auto& kv : io_write_bytes_) m << "farmd_task_io_bytes_total{kind=\"" << kv.first << "\",dir=\"write\"} " << kv.second << "\n";
      m << "# HELP farmd_task_mem_estimate_bytes The peak memory the next task of a kind is expected to need (largest of the last eight finished).\n# TYPE farmd_task_mem_estimate_bytes gauge\n";
      for (const auto& kv : peak_by_kind_)
        if (!kv.second.empty()) m << "farmd_task_mem_estimate_bytes{kind=\"" << kv.first << "\"} " << *std::max_element(kv.second.begin(), kv.second.end()) << "\n";
      m << "# HELP farmd_task_output_bytes_total Bytes finished tasks left in their task directories.\n# TYPE farmd_task_output_bytes_total counter\n";
      for (const auto& kv : out_bytes_) m << "farmd_task_output_bytes_total{kind=\"" << kv.first << "\"} " << kv.second << "\n";
    }
    m << "# TYPE farmd_task_cpu_seconds_total counter\n";
    for (const auto& kv : cpu_user_) m << "farmd_task_cpu_seconds_total{kind=\"" << kv.first << "\",mode=\"user\"} " << kv.second << "\n";
    for (const auto& kv : cpu_sys_) m << "farmd_task_cpu_seconds_total{kind=\"" << kv.first << "\",mode=\"system\"} " << kv.second << "\n";
    m << "# TYPE farmd_lease_expired_total counter\nfarmd_lease_expired_total " << lease_expired_total_
      << "\n# TYPE farmd_tasks_adopted_total counter\nfarmd_tasks_adopted_total " << adopted_total_
      << "\n# TYPE farmd_tasks_lost_total counter\nfarmd_tasks_lost_total " << lost_total_ << "\n";
  }
  if (pool_gate_)
    m << "# TYPE farmd_pool_claims_verified_total counter\nfarmd_pool_claims_verified_total " << pool_gate_->verified()
      << "\n# TYPE farmd_pool_claims_refused_total counter\nfarmd_pool_claims_refused_total " << pool_gate_->refused()
      << "\n# TYPE farmd_pool_leases_lost_total counter\nfarmd_pool_leases_lost_total " << pool_gate_->lost() << "\n";
  if (mesh_) m << mesh_->metrics();
  return m.str();
}

// ---- running ----

void Farm::pump() {
  std::lock_guard<std::recursive_mutex> g(mu_);
  sched_.pump([this](const TaskPtr& t) { start_task(t); }, [this](const TaskPtr& t) {   // refused (host requirements), or a pool claim that failed verification
    t->state = "cancelled"; t->finished = clock_();
    if (t->error.rfind(kRefusedPrefix, 0) == 0) {
      write_atomic(task_dir(t->id) + "/log", "farmd: " + t->error + "\n");
      save(t);
      log_event("task.refused", Json(Json::Obj{{"task", t->id}, {"reason", t->error}}));
      return;
    }
    t->error = "pool claim lost: the item was stolen or finished by another worker";
    save(t);
    log_event("task.pool_dropped", Json(Json::Obj{{"task", t->id}}));
  });
}

long long Farm::task_disk(const std::string& dir) {
  long long n = 0;
  for (const char* s : {"/in", "/out", "/work", "/tmp"}) n += tree_size(dir + s);
  return n;
}

void Farm::start_task(const TaskPtr& t) {
  std::string d = task_dir(t->id);
  const Kind& k = cfg_.kinds[t->kind];
  uid_t uid = 0; gid_t gid = 0;
  bool drop = false;
  std::vector<gid_t> groups;          // supplementary groups of a submitter task (empty: none)
  bool submitter = false;
  std::string user, userhome;
  if (geteuid() == 0 && !k.run_as_root) {
    struct passwd* pw = nullptr;
    if (k.run_as_submitter && t->submit_uid > 0) {
      pw = getpwuid(static_cast<uid_t>(t->submit_uid));
      if (!pw || pw->pw_uid != static_cast<uid_t>(t->submit_uid)) {
        t->state = "failed"; t->finished = clock_(); t->error = "could not start: the submitting user no longer exists";
        save(t); sched_.finished(t->id);
        return;
      }
      submitter = true;
      groups = user_groups(pw);
      user = pw->pw_name;
      struct stat hs;
      if (pw->pw_dir && pw->pw_dir[0] == '/' && stat(pw->pw_dir, &hs) == 0 && S_ISDIR(hs.st_mode) && hs.st_uid == pw->pw_uid) userhome = pw->pw_dir;
    } else if (!cfg_.run_as.empty()) {
      pw = getpwnam(cfg_.run_as.c_str());
    }
    if (pw) { uid = pw->pw_uid; gid = pw->pw_gid; drop = true; chown_tree(d, uid, gid); }
  }
  // The wrapper outlives a TERM sent to the process group: it waits for the program, so the program gets its whole kill grace to
  // finish or roll back (an install writing its journal) before the KILL; a handled (not ignored) TERM is reset to default by exec.
  std::vector<std::string> argv{"/bin/sh", "-c", "trap : TERM; \"$@\" & c=$!; wait $c; rc=$?; while kill -0 $c 2>/dev/null; do wait $c; rc=$?; done; echo $rc > \"$FARMD_EXIT_FILE\"; exit $rc", "farmd"};
  for (const auto& a : k.argv) argv.push_back(a);
  for (const auto& a : t->args) argv.push_back(a);
  std::map<std::string, std::string> env{{"PATH", cfg_.env_path}, {"HOME", userhome.empty() ? d + "/work" : userhome}, {"TMPDIR", d + "/tmp"}, {"LANG", "C"},
                                         {"FARMD_TASK_ID", t->id}, {"FARMD_OUT", d + "/out"}, {"FARMD_IN", d + "/in"}, {"FARMD_EXIT_FILE", d + "/exit"}};
  if (submitter) { env["USER"] = user; env["LOGNAME"] = user; }
  if (t->labels.count(kShareTokens) && t->labels.count(kShareSlots)) { env["FARMD_SHARE_TOKENS"] = t->labels[kShareTokens]; env["FARMD_SHARE_SLOTS"] = t->labels[kShareSlots]; }
  for (const auto& kv : k.env) env[kv.first] = kv.second;
  std::vector<std::string> envs;
  for (const auto& kv : env) envs.push_back(kv.first + "=" + kv.second);
  std::vector<char*> av, ev;
  for (auto& s : argv) av.push_back(&s[0]);
  av.push_back(nullptr);
  for (auto& s : envs) ev.push_back(&s[0]);
  ev.push_back(nullptr);
  std::string workdir = d + "/work", logpath = d + "/log";
  RunnerPrep prep;
  { std::string rerr; if (!runner_->prepare(t->id, t->res, &prep, &rerr)) {
      t->state = "failed"; t->finished = clock_(); t->error = "could not start: " + rerr;
      save(t); sched_.finished(t->id);
      return;
  } }
  t->state = "running"; t->started = clock_(); t->pid = 0;
  long long cpu = t->res.cpu_seconds, fsz = t->res.disk_bytes + (1LL << 20);  // one file may overshoot the quota by 1 MiB so a breach is visible
  pid_t pid = fork();
  if (pid < 0) {
    runner_->cleanup(t->id);
    t->state = "failed"; t->finished = clock_(); t->error = std::string("could not start: ") + strerror(errno);
    save(t); sched_.finished(t->id);
    return;
  }
  if (pid == 0) {
    setsid();
    if (!runner_->enter(prep)) _exit(126);
    if (drop) { if (setgroups(submitter ? groups.size() : 0, submitter ? groups.data() : nullptr) != 0) _exit(126); if (setgid(gid) != 0 || setuid(uid) != 0) _exit(126); }
    if (chdir(workdir.c_str()) != 0) _exit(126);
    int fd = open(logpath.c_str(), O_WRONLY | O_CREAT | O_APPEND, 0600);
    int nul = open("/dev/null", O_RDONLY);
    if (fd < 0 || nul < 0) _exit(126);
    dup2(nul, 0); dup2(fd, 1); dup2(fd, 2);
    for (int i = 3; i < 1024; ++i) close(i);
    struct rlimit rl;
    rl.rlim_cur = rl.rlim_max = static_cast<rlim_t>(cpu); setrlimit(RLIMIT_CPU, &rl);
    rl.rlim_cur = rl.rlim_max = static_cast<rlim_t>(fsz); setrlimit(RLIMIT_FSIZE, &rl);
    rl.rlim_cur = rl.rlim_max = 0; setrlimit(RLIMIT_CORE, &rl);
    execve(av[0], av.data(), ev.data());
    _exit(127);
  }
  t->pid = pid;
  t->proc_start = proc_start(pid);
  save(t);
  auto rt = std::make_shared<Runtime>();
  rt->pid = pid;
  rt_[t->id] = rt;
  log_event("task.started", Json(Json::Obj{{"task", t->id}, {"pid", pid}}));
  publish_task("task.started", t);
  spawn_waiter(t, rt);
}

void Farm::spawn_waiter(const TaskPtr& t, const std::shared_ptr<Runtime>& rt) {
  ++active_waiters_;
  std::thread([this, t, rt] { waiter(t, rt); --active_waiters_; }).detach();
}

void Farm::stop_task(const std::string& id, const std::string& reason, const std::string& final_state) {
  auto it = rt_.find(id);
  if (it == rt_.end() || it->second->stopping) return;
  auto& rt = it->second;
  rt->stopping = true; rt->reason = reason; rt->final_state = final_state;
  rt->kill_at = mono() + grace_for(id);
  kill(-rt->pid, SIGTERM);  // only the process group farmd created for this task
}

// What names this task's processes on a command line: its own directory, and the Bazel output roots its command builds in (a Bazel server leaves the
// task's process group and runs the compilers itself). "$HOME" is expanded by the shell, so only what follows it is matched.
static std::vector<std::string> task_markers(const std::string& dir, const std::vector<std::string>& args) {
  std::vector<std::string> out{dir};
  for (const auto& a : args)
    for (const char* key : {"--output_user_root=", "--output_base="})
      for (size_t at = a.find(key); at != std::string::npos; at = a.find(key, at + 1)) {
        size_t from = at + strlen(key), to = a.find_first_of(" \t\n\"';&|)", from);
        std::string v = a.substr(from, to == std::string::npos ? std::string::npos : to - from);
        if (v.rfind("$HOME", 0) == 0) v = v.substr(5);
        else if (v.rfind("~", 0) == 0) v = v.substr(1);
        if (v.size() >= 8 && v.find('$') == std::string::npos) out.push_back(v);
      }
  return out;
}

void Farm::waiter(TaskPtr t, std::shared_ptr<Runtime> rt) {
  try { waiter_inner(t, rt); } catch (const std::exception& e) {
    log_event("waiter.error", Json(Json::Obj{{"task", t->id}, {"error", std::string(e.what())}}));
    std::lock_guard<std::recursive_mutex> g(mu_);
    t->state = "failed"; t->error = "internal error"; t->finished = clock_();
    rt_.erase(t->id); sched_.finished(t->id);
    save(t);
  }
}

void Farm::waiter_inner(const TaskPtr& t, const std::shared_ptr<Runtime>& rt) {
  const int pid = rt->pid;
  const std::string d = task_dir(t->id);
  const Limits lim = t->res;
  double t0 = mono() - (rt->adopted && t->started > 0 ? std::max(0.0, clock_() - t->started) : 0.0);
  double last_check = 0;
  const std::vector<std::string> markers = task_markers(d, t->args);
  const double stall = cfg_.stall_seconds, stall_every = std::max(cfg_.limit_check, std::min(15.0, stall / 4));
  rt->active_at = mono();
  int status = 0;
  bool have_status = false;
  struct rusage ru;
  memset(&ru, 0, sizeof ru);
  for (;;) {
    if (halt_ && cfg_.shutdown_tasks == "keep") return;  // leave it running; the next farmd re-adopts it
    bool done = false;
    if (rt->adopted) {                                   // not our child: poll for existence; the exit file gives the status
      int ws;
      waitpid(pid, &ws, WNOHANG);                      // reaps it if it is a child of this very process (tests)
      if (!proc_alive(pid)) done = true;
    } else {
      pid_t r = wait4(pid, &status, WNOHANG, &ru);
      if (r == pid) { done = true; have_status = true; }
      else if (r < 0 && errno == ECHILD) { done = true; }
    }
    if (done) break;
    double now = mono();
    bool measure = false;
    {
      std::lock_guard<std::recursive_mutex> g(mu_);
      if (rt->kill_at > 0 && now >= rt->kill_at) { kill(-pid, SIGKILL); for (int p : rt->outside) kill(p, SIGKILL); runner_->kill_all(t->id); rt->kill_at = now + 3600; }
      if (!rt->stopping) {
        if (now - t0 > static_cast<double>(lim.wall_seconds)) stop_task(t->id, "wall time limit exceeded", "failed");
        else if (now - last_check >= cfg_.limit_check) { last_check = now; measure = true; }
      }
    }
    if (measure) {   // the measurements read the task's directory tree: never under mu_, a slow disk must not stall the API
      long long rss = group_rss(pid);
      struct stat st;
      long long logsz = stat((d + "/log").c_str(), &st) == 0 ? st.st_size : 0;
      long long disk = rss > lim.mem_bytes ? 0 : task_disk(d);
      std::lock_guard<std::recursive_mutex> g(mu_);
      if (!rt->stopping) {
        rt->rss_now = rss;
        rt->peak_rss = std::max(rt->peak_rss, rss);
        rt->usage = Json::object();
        rt->usage["rss_bytes"] = rss; rt->usage["wall_seconds"] = static_cast<long long>(now - t0);
        if (rss > lim.mem_bytes) stop_task(t->id, "memory limit exceeded", "failed");
        else if (disk > lim.disk_bytes) stop_task(t->id, "disk quota exceeded", "failed");
        else if (logsz > lim.log_bytes) stop_task(t->id, "output limit exceeded", "failed");
      }
    }
    if (stall > 0 && now >= rt->stall_next) {   // stuck: nothing written and next to no CPU used for stall_seconds
      rt->stall_next = now + stall_every;
      struct stat ls;
      const long long logsz = stat((d + "/log").c_str(), &ls) == 0 ? static_cast<long long>(ls.st_size) : 0;
      const std::vector<TaskProc> procs = task_procs(pid, markers);
      std::map<int, long long> seen;
      for (const auto& p : procs) {
        auto was = rt->cpu_seen.find(p.pid);
        rt->cpu_since += std::max(0LL, p.cpu_ms - (was == rt->cpu_seen.end() ? 0 : was->second));
        seen[p.pid] = p.cpu_ms;
      }
      rt->cpu_seen.swap(seen);
      if (logsz != rt->log_seen || static_cast<double>(rt->cpu_since) >= cfg_.stall_cpu_seconds * 1000) { rt->log_seen = logsz; rt->cpu_since = 0; rt->active_at = now; }
      else if (now - rt->active_at >= stall) {
        std::lock_guard<std::recursive_mutex> g(mu_);
        if (!rt->stopping) {
          for (const auto& p : procs) if (!p.grouped) { rt->outside.push_back(p.pid); kill(p.pid, SIGTERM); }
          stop_task(t->id, "stalled: no output and no CPU for " + std::to_string(static_cast<long long>(now - rt->active_at)) + " s", "failed");
        }
      }
    }
    usleep(50000);
  }
  for (int p : rt->outside) kill(p, SIGKILL);
  kill(-pid, SIGKILL);  // stragglers of this task's group
  std::string rnote = runner_->note(t->id);
  runner_->cleanup(t->id);
  int code;
  if (!have_status) { code = read_exit(d); if (code == -1000) code = -1000; }
  else if (WIFEXITED(status)) code = WEXITSTATUS(status);
  else code = -WTERMSIG(status);
  const long long final_disk = have_status ? task_disk(d) : 0;   // before the lock: it walks the task's tree
  std::lock_guard<std::recursive_mutex> g(mu_);
  t->finished = clock_();
  t->exit_code = code >= 0 ? code : -1;
  t->signal = code < 0 && code != -1000 ? -code : 0;
  if (have_status) {
    Json u = Json::object();
    u["cpu_user"] = ru.ru_utime.tv_sec + ru.ru_utime.tv_usec / 1e6; u["cpu_sys"] = ru.ru_stime.tv_sec + ru.ru_stime.tv_usec / 1e6;
    u["peak_rss_bytes"] = std::max(rt->peak_rss, static_cast<long long>(ru.ru_maxrss) * 1024);
    u["maxrss_kb"] = static_cast<long long>(ru.ru_maxrss); u["wall_seconds"] = mono() - t0; u["disk_bytes"] = final_disk;
    u["io_read_blocks"] = static_cast<long long>(ru.ru_inblock); u["io_write_blocks"] = static_cast<long long>(ru.ru_oublock);
    t->usage = u;
  }
  if (rt->stopping) {
    t->state = rt->final_state;
    t->error = rt->final_state == "failed" ? rt->reason : "cancelled while running";
  } else if (code == -1000) {
    t->state = "failed"; t->error = "lost: exit status unknown"; t->exit_code = -1;
  } else if (code == 0) {
    t->state = "succeeded";
  } else {
    t->state = "failed";
    t->error = code < 0 ? "terminated by signal " + std::to_string(-code) : "exit status " + std::to_string(code);
    if (!rnote.empty()) t->error += " (" + rnote + ")";
  }
  t->pid = 0;
  // What the worker does about its own failures. Stuck, or killed by something other than farmd (the kernel's out-of-memory killer): run it again
  // here, if its submitter said that is safe. A limit farmd enforces (time, memory, disk, output) or a failing command would only fail again.
  const bool stalled = rt->stopping && rt->reason.rfind("stalled", 0) == 0;
  const bool killed = !rt->stopping && have_status && (code == -SIGKILL || code == 128 + SIGKILL);
  if ((stalled || killed) && t->on_stall == "retry" && t->attempts < cfg_.stall_retries) {
    const std::string why = stalled ? rt->reason : std::string("killed by the system");
    t->attempts++;
    t->state = "queued"; t->error.clear(); t->started = 0; t->finished = 0; t->exit_code = -1; t->signal = 0;
    {
      std::ofstream log(d + "/log", std::ios::app);
      log << "\nfarmd: " << why << "; running it again (attempt " << t->attempts + 1 << ")\n";
    }
    unlink((d + "/exit").c_str());
    save(t);
    log_event("task.requeued", Json(Json::Obj{{"task", t->id}, {"reason", why}, {"attempt", t->attempts + 1}}));
    rt_.erase(t->id);
    sched_.finished(t->id);
    sched_.add_queued(t);
    publish_task("task.queued", t);
    pump();
    return;
  }
  save(t);
  log_event("task.finished", Json(Json::Obj{{"task", t->id}, {"state", t->state}, {"error", t->error}}));
  rt_.erase(t->id);
  sched_.finished(t->id);
  pump();
}

// ---- service loop ----

void Farm::tick() {
  last_tick_ = clock_();
  res_.sample();
  expire_leases();
  pump();
  publish_tick();
  double n = clock_();
  if (n - last_gc_ >= static_cast<double>(cfg_.gc_interval)) {   // the walk runs on the maintenance thread: the loop must keep ticking on a slow disk
    last_gc_ = n;
    { std::lock_guard<std::mutex> g(maint_mu_); gc_due_ = true; }
    maint_cv_.notify_one();
  }
}

// Task GC. Never holds mu_ across filesystem work: the candidates are snapshotted under it, sizes and directory checks are read without it, and a
// victim is first made unreachable (erased from tasks_) under it, then its tree is removed without it.
std::vector<std::string> Farm::collect() {
  std::lock_guard<std::mutex> gc_guard(gc_mu_);
  std::vector<std::pair<double, std::string>> done;   // finished, id
  {
    std::lock_guard<std::recursive_mutex> g(mu_);
    for (const auto& kv : tasks_) if (kv.second->terminal() && kv.second->finished > 0) done.emplace_back(kv.second->finished, kv.first);
  }
  std::sort(done.begin(), done.end());
  std::vector<std::string> removed;
  auto rm = [&](const std::string& id) {
    std::string d = task_dir(id);
    struct stat st;
    char rp[4096];
    // only real directories farmd created: a task.json inside, no symlink on the way
    if (lstat(d.c_str(), &st) != 0 || !S_ISDIR(st.st_mode) || access((d + "/task.json").c_str(), F_OK) != 0 || !realpath(d.c_str(), rp) || d != rp) return false;
    { std::lock_guard<std::recursive_mutex> g(mu_); tasks_.erase(id); }
    remove_tree(d);
    return true;
  };
  double n = clock_();
  std::vector<std::pair<double, std::string>> keep;
  for (const auto& t : done) {
    if (n - t.first > static_cast<double>(cfg_.gc_max_age) && rm(t.second)) removed.push_back(t.second);
    else keep.push_back(t);
  }
  long long total = 0;
  std::map<std::string, long long> sizes;
  for (const auto& t : keep) { sizes[t.second] = tree_size(task_dir(t.second)); total += sizes[t.second]; }
  for (const auto& t : keep) {
    if (total <= cfg_.gc_max_total) break;
    if (rm(t.second)) { removed.push_back(t.second); total -= sizes[t.second]; }
  }
  return removed;
}

void Farm::start_loop() {
  loop_ = std::thread([this] {
    while (!halt_) {
      for (int i = 0; i < 10 && !halt_; ++i) usleep(static_cast<useconds_t>(cfg_.tick * 100000));
      if (halt_) break;
      try { tick(); } catch (const std::exception& e) { log_event("tick.error", Json(Json::Obj{{"error", std::string(e.what())}})); }
    }
  });
}

void Farm::shutdown() {
  if (halt_.exchange(true)) return;
  bus_.shutdown();   // ends the event streams and long-polls
  if (loop_.joinable()) loop_.join();
  { std::lock_guard<std::mutex> g(maint_mu_); }
  maint_cv_.notify_all();
  if (maint_.joinable()) maint_.join();
  if (cfg_.shutdown_tasks == "stop") {
    {
      std::lock_guard<std::recursive_mutex> g(mu_);
      for (auto& kv : rt_) { auto r = kv.second; if (!r->stopping) { r->stopping = true; r->reason = "farmd stopping"; r->final_state = "failed"; r->kill_at = mono() + grace_for(kv.first); kill(-r->pid, SIGTERM); } }
    }
  }
  while (active_waiters_ > 0) usleep(20000);
}

}  // namespace farmd
