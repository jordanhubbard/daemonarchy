// SPDX-License-Identifier: BSD-2-Clause
#include "supervisor.hpp"

#include <arpa/inet.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <netinet/in.h>
#include <signal.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <cerrno>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <iostream>
#include <set>
#include <thread>

#include "client.hpp"
#include "config_file.hpp"
#include "update.hpp"

namespace farmd {

SupervisorOptions SupervisorOptions::from_json(const Json& s) {
  SupervisorOptions o;
  auto num = [&](const char* k, double* v) { if (s.has(k)) *v = s.get(k).as_double(*v); };
  num("probe_interval", &o.probe_interval); num("start_grace", &o.start_grace); num("hang_after", &o.hang_after); num("term_grace", &o.term_grace);
  num("min_up", &o.min_up); num("backoff_initial", &o.backoff_initial); num("backoff_max", &o.backoff_max); num("debounce", &o.debounce);
  num("restart_window", &o.restart_window); num("disk_low_pct", &o.disk_low_pct); num("disk_ok_pct", &o.disk_ok_pct);
  if (s.has("max_triggered")) o.max_triggered = static_cast<int>(s.get("max_triggered").as_int(o.max_triggered));
  if (s.has("watch_config")) o.watch_config = s.get("watch_config").as_bool(true);
  if (s.has("watch_network")) o.watch_network = s.get("watch_network").as_bool(true);
  if (s.has("watch_disk")) o.watch_disk = s.get("watch_disk").as_bool(true);
  return o;
}

Supervisor::Supervisor(SupervisorOptions o, SupervisorEnv* env, std::function<void(const std::string&)> log) : o_(o), env_(env), log_(std::move(log)) {
  restart_at_ = env_->now();
}

std::string Supervisor::observe_disk() {
  double pct = env_->disk_free_pct();
  if (pct < 0) return "";
  if (pct < o_.disk_low_pct) was_low_ = true;
  return was_low_ && pct >= o_.disk_ok_pct ? "recovered" : "";
}

void Supervisor::start_child() {
  double t = env_->now();
  pid_ = env_->spawn();
  if (pid_ <= 0) {
    pid_ = -1;
    fast_failures_++;
    restart_at_ = t + std::min(o_.backoff_max, o_.backoff_initial * std::pow(2.0, std::min(fast_failures_ - 1, 10)));
    log_("cannot start the service command; trying again in " + std::to_string(static_cast<int>(restart_at_ - t)) + " s");
    return;
  }
  phase_ = Phase::Running;
  started_ = t; last_answer_ = t; hb_changed_ = t; last_hb_ = -1; killed_ = false; stopped_by_us_ = false; was_low_ = false;
  last_probe_ = t;   // the first probe comes a probe_interval after the start
  // what the child was started for: a change from here on is what the watches react to
  cfg_ = Watch(); net_ = Watch(); disk_ = Watch();
  cfg_.baseline = cfg_.seen = o_.watch_config ? env_->config_stamp() : "";
  net_.baseline = net_.seen = o_.watch_network ? env_->network_signature() : "";
  ++st_.starts;
  log_("started pid " + std::to_string(pid_));
}

void Supervisor::begin_stop(const std::string& reason, bool by_us, bool hang) {
  log_("restarting: " + reason);
  st_.last_reason = reason;
  stopped_by_us_ = by_us;
  stopped_for_hang_ = hang;
  stop_reason_ = reason;
  phase_ = Phase::Stopping;
  term_at_ = env_->now();
  killed_ = false;
  env_->kill_child(pid_, SIGTERM);
}

void Supervisor::on_exit(int status) {
  double t = env_->now();
  double up = t - started_;
  std::string how = WIFEXITED(status) ? "exit " + std::to_string(WEXITSTATUS(status)) : WIFSIGNALED(status) ? "signal " + std::to_string(WTERMSIG(status)) : "status " + std::to_string(status);
  pid_ = -1;
  if (shutting_down_) { phase_ = Phase::Down; done_ = true; log_("child ended (" + how + "); supervisor stopping"); return; }
  if (phase_ == Phase::Stopping && stopped_by_us_) {
    fast_failures_ = 0;
    double delay = 1;   // we asked for it: back up a moment later, no crash accounting
    if (stopped_for_hang_ && consecutive_hangs_ > 1) delay = std::min(o_.backoff_max, o_.backoff_initial * std::pow(2.0, std::min(consecutive_hangs_ - 1, 10)));
    phase_ = Phase::Down; restart_at_ = t + delay;
    log_("child ended (" + how + ") after " + std::to_string(static_cast<int>(up)) + " s; restarting in " + std::to_string(static_cast<int>(delay)) + " s");
    return;
  }
  phase_ = Phase::Down;
  bool update = WIFEXITED(status) && WEXITSTATUS(status) == kRestartStatus;   // farmd exits 75 to restart into an installed update
  if (update) { fast_failures_ = 0; restart_at_ = t; log_("child exited for an update; restarting"); return; }
  ++st_.crashes;
  st_.last_reason = "child " + how;
  if (up < o_.min_up) ++fast_failures_; else fast_failures_ = 1;
  double delay = up < o_.min_up ? std::min(o_.backoff_max, o_.backoff_initial * std::pow(2.0, std::min(fast_failures_ - 1, 10))) : o_.backoff_initial;
  restart_at_ = t + delay;
  log_("child died (" + how + ") after " + std::to_string(static_cast<int>(up)) + " s; restarting in " + std::to_string(static_cast<int>(delay)) + " s");
}

void Supervisor::check_health(double t) {
  SupervisorHealth h = env_->probe();
  if (h.answers) { last_answer_ = t; consecutive_hangs_ = 0; }
  if (h.mesh) {
    if (h.hb != last_hb_) { last_hb_ = h.hb; hb_changed_ = t; }
  } else hb_changed_ = t;   // no readable mesh view: nothing to judge by
  if (t - started_ < o_.start_grace) return;
  std::string why;
  if (t - last_answer_ > o_.hang_after) why = "hung: no answer from its HTTP server for " + std::to_string(static_cast<int>(t - last_answer_)) + " s";
  else if (t - hb_changed_ > o_.hang_after) why = "hung: mesh heartbeat stuck at " + std::to_string(last_hb_) + " for " + std::to_string(static_cast<int>(t - hb_changed_)) + " s";
  if (why.empty()) return;
  ++st_.hangs;
  ++consecutive_hangs_;
  begin_stop(why, true, true);
}

void Supervisor::fire(const std::string& name, Watch& w, const std::string& reason, double t) {
  while (!triggered_at_.empty() && t - triggered_at_.front() > o_.restart_window) triggered_at_.pop_front();
  if (static_cast<int>(triggered_at_.size()) >= o_.max_triggered) {
    if (!w.deferred_logged) { ++st_.rate_limited; log_("restart for " + name + " (" + reason + ") held back: " + std::to_string(o_.max_triggered) + " restarts in the last " + std::to_string(static_cast<int>(o_.restart_window)) + " s"); }
    w.deferred_logged = true;
    return;
  }
  SupervisorHealth h = env_->probe();
  if (!env_->keeps_tasks() && h.running != 0) {
    if (!w.deferred_logged) { ++st_.deferred; log_("restart for " + name + " (" + reason + ") deferred: farmd would stop its running tasks (shutdown_tasks is stop)"); }
    w.deferred_logged = true;
    return;
  }
  w.deferred_logged = false;
  triggered_at_.push_back(t);
  ++st_.triggered;
  begin_stop(name + " changed: " + reason, true);
}

void Supervisor::check_watches(double t) {
  struct W { const char* name; Watch* w; std::string now; bool on; };
  std::string c = o_.watch_config ? env_->config_stamp() : "", n = o_.watch_network ? env_->network_signature() : "", d = o_.watch_disk ? observe_disk() : "";
  W ws[] = {{"config", &cfg_, c, o_.watch_config}, {"network", &net_, n, o_.watch_network}, {"disk", &disk_, d, o_.watch_disk}};
  for (auto& x : ws) {
    if (!x.on) continue;
    Watch& w = *x.w;
    if (x.now != w.seen) { w.seen = x.now; w.since = t; }      // still moving: the debounce starts over
    if (w.seen == w.baseline) continue;
    if (t - w.since < o_.debounce) continue;
    std::string what = std::string(x.name) == "disk" ? "free space is back" : std::string(x.name) == "network" ? "addresses were " + w.baseline + " now " + w.seen : "config file replaced";
    fire(x.name, w, what, t);
    if (phase_ != Phase::Running) return;
  }
}

void Supervisor::step() {
  if (done_) return;
  double t = env_->now();
  if (!shutting_down_ && env_->stop_requested()) {
    shutting_down_ = true;
    log_("stop requested");
    if (phase_ == Phase::Running) { phase_ = Phase::Stopping; stopped_by_us_ = false; term_at_ = t; killed_ = false; env_->kill_child(pid_, SIGTERM); }
    else if (phase_ == Phase::Down) { done_ = true; return; }
  }
  switch (phase_) {
    case Phase::Down:
      if (t >= restart_at_) start_child();
      return;
    case Phase::Running: {
      int status = 0;
      if (env_->reap(pid_, &status)) { on_exit(status); return; }
      if (t - last_probe_ >= o_.probe_interval) {
        last_probe_ = t;
        check_health(t);
        if (phase_ == Phase::Running) check_watches(t);
      }
      return;
    }
    case Phase::Stopping: {
      int status = 0;
      if (env_->reap(pid_, &status)) { on_exit(status); return; }
      if (!killed_ && t - term_at_ >= o_.term_grace) {
        killed_ = true;
        log_("child ignored SIGTERM for " + std::to_string(static_cast<int>(o_.term_grace)) + " s; sending SIGKILL");
        env_->kill_child(pid_, SIGKILL);
      }
      return;
    }
  }
}

std::shared_ptr<std::atomic<bool>> arm_deadline(double seconds, std::function<void()> expire) {
  auto cancelled = std::make_shared<std::atomic<bool>>(false);
  std::thread([cancelled, seconds, expire] {
    struct timespec ts;
    for (double left = seconds; left > 0 && !*cancelled; left -= 0.05) { ts.tv_sec = 0; ts.tv_nsec = 50000000; nanosleep(&ts, nullptr); }
    if (!*cancelled) expire();
  }).detach();
  return cancelled;
}

// ---------------------------------------------------------------- the real environment

namespace {
std::atomic<bool> g_stop{false};
void on_term(int) { g_stop = true; }

double mono() {
  struct timespec ts;
  clock_gettime(CLOCK_MONOTONIC, &ts);
  return static_cast<double>(ts.tv_sec) + static_cast<double>(ts.tv_nsec) / 1e9;
}

class SystemEnv : public SupervisorEnv {
 public:
  SystemEnv(std::string path, const Json& cfg, std::vector<std::string> cmd) : path_(std::move(path)), cmd_(std::move(cmd)) {
    state_dir_ = cfg.get("state_dir").str();
    keep_ = cfg.get("shutdown_tasks").str("keep") == "keep";
    probe_timeout_ = static_cast<int>(cfg.get("supervisor").get("probe_timeout").as_int(10));   // a loaded host answers in seconds; only silence is a hang
    std::string listen = cfg.get("listen").str();
    if (!listen.empty()) {
      size_t c = listen.rfind(':');
      std::string host = listen.substr(0, c), port = c == std::string::npos ? "7391" : listen.substr(c + 1);
      if (host.empty() || host == "0.0.0.0" || host == "[::]" || host == "::") host = "127.0.0.1";
      endpoint_ = std::string(cfg.get("tls").get("cert").str().empty() ? "http://" : "https://") + host + ":" + port;
    } else if (!cfg.get("unix_socket").str().empty()) endpoint_ = "unix:" + cfg.get("unix_socket").str();
    for (const char* k : {"shared_token_file"}) if (!cfg.get(k).str().empty()) token_file_ = cfg.get(k).str();
    if (token_file_.empty() && !cfg.get("mesh").get("token_file").str().empty()) token_file_ = cfg.get("mesh").get("token_file").str();
  }
  double now() override { return mono(); }
  void sleep(double s) override { struct timespec ts; ts.tv_sec = static_cast<time_t>(s); ts.tv_nsec = static_cast<long>((s - std::floor(s)) * 1e9); nanosleep(&ts, nullptr); }
  pid_t spawn() override {
    pid_t p = fork();
    if (p < 0) return -1;
    if (p == 0) {
      signal(SIGTERM, SIG_DFL); signal(SIGINT, SIG_DFL);
      std::vector<char*> av;
      for (auto& a : cmd_) av.push_back(const_cast<char*>(a.c_str()));
      av.push_back(nullptr);
      execvp(av[0], av.data());
      fprintf(stderr, "farmd-supervise: cannot run %s: %s\n", av[0], strerror(errno));
      _exit(127);
    }
    return p;
  }
  bool reap(pid_t pid, int* status) override { return waitpid(pid, status, WNOHANG) == pid; }
  void kill_child(pid_t pid, int sig) override { if (pid > 0) kill(pid, sig); }   // the child only: tasks have their own process groups
  SupervisorHealth probe() override {
    SupervisorHealth h;
    if (endpoint_.empty()) { h.answers = true; h.running = -1; return h; }
    std::string tok;
    if (!token_file_.empty()) { if (FILE* f = fopen(token_file_.c_str(), "r")) { char b[512] = ""; if (fgets(b, sizeof b, f)) tok = b; fclose(f); while (!tok.empty() && (tok.back() == '\n' || tok.back() == '\r')) tok.pop_back(); } }
    FarmClient c(endpoint_, tok, probe_timeout_);
    Reply st = c.status();
    if (st.unreachable()) return h;
    h.answers = true;
    h.running = st.ok() ? st.body.get("running").as_int(-1) : -1;
    Reply m = c.call("GET", "/v1/mesh/members");
    if (m.ok()) {
      std::string self = m.body.get("self").str();
      for (const auto& e : m.body.get("members").arr()) if (e.get("name").str() == self) { h.mesh = true; h.hb = e.get("hb").as_int(); }
    }
    return h;
  }
  std::string config_stamp() override {
    struct stat st;
    if (stat(path_.c_str(), &st) != 0) return "missing";
    return std::to_string(st.st_mtime) + "." + std::to_string(st.st_mtim.tv_nsec) + ":" + std::to_string(st.st_size);
  }
  std::string network_signature() override {
    // Up, non-loopback addresses by interface; link-local and tentative ones come and go and are left out.
    std::set<std::string> s;
    struct ifaddrs* ifa = nullptr;
    if (getifaddrs(&ifa) != 0) return "";
    for (struct ifaddrs* p = ifa; p; p = p->ifa_next) {
      if (!p->ifa_addr || !(p->ifa_flags & IFF_UP) || (p->ifa_flags & IFF_LOOPBACK)) continue;
      char b[INET6_ADDRSTRLEN] = "";
      if (p->ifa_addr->sa_family == AF_INET) {
        auto* a = reinterpret_cast<struct sockaddr_in*>(p->ifa_addr);
        inet_ntop(AF_INET, &a->sin_addr, b, sizeof b);
        if (strncmp(b, "169.254.", 8) == 0) continue;
      } else if (p->ifa_addr->sa_family == AF_INET6) {
        auto* a = reinterpret_cast<struct sockaddr_in6*>(p->ifa_addr);
        if (IN6_IS_ADDR_LINKLOCAL(&a->sin6_addr) || IN6_IS_ADDR_LOOPBACK(&a->sin6_addr)) continue;
        inet_ntop(AF_INET6, &a->sin6_addr, b, sizeof b);
      } else continue;
      s.insert(std::string(p->ifa_name) + "=" + b);
    }
    freeifaddrs(ifa);
    std::string out;
    for (const auto& x : s) out += (out.empty() ? "" : ",") + x;
    return out;
  }
  double disk_free_pct() override {
    if (state_dir_.empty()) return -1;
    struct statvfs v;
    if (statvfs(state_dir_.c_str(), &v) != 0 || v.f_blocks == 0) return -1;
    return 100.0 * static_cast<double>(v.f_bavail) / static_cast<double>(v.f_blocks);
  }
  bool keeps_tasks() override { return keep_; }
  bool stop_requested() override { return g_stop; }

 private:
  std::string path_, state_dir_, endpoint_, token_file_;
  std::vector<std::string> cmd_;
  bool keep_ = true;
  int probe_timeout_ = 10;
};
}  // namespace

std::unique_ptr<SupervisorEnv> make_system_env(const std::string& config_path, const Json& config, std::vector<std::string> cmd) {
  return std::unique_ptr<SupervisorEnv>(new SystemEnv(config_path, config, std::move(cmd)));
}

int supervise_main(int argc, char** argv) {
  std::string cfgpath;
  std::vector<std::string> cmd;
  for (int i = 2; i < argc; ++i) {
    std::string a = argv[i];
    if (a == "--config" && i + 1 < argc) cfgpath = argv[++i];
    else if (a == "--") { for (++i; i < argc; ++i) cmd.push_back(argv[i]); }
    else { std::cerr << "usage: farmd supervise --config FILE [--] COMMAND [ARG...]\n"; return 2; }
  }
  if (cfgpath.empty() || cmd.empty()) { std::cerr << "usage: farmd supervise --config FILE [--] COMMAND [ARG...]\n"; return 2; }
  Json cfg = Json::object();
  std::string err;
  if (!load_config_file(cfgpath, &cfg, &err)) { std::cerr << "farmd supervise: cannot read config " << cfgpath << ": " << err << "\n"; return 2; }
  SupervisorOptions so = SupervisorOptions::from_json(cfg.get("supervisor"));
  struct sigaction sa;
  sa.sa_handler = on_term; sigemptyset(&sa.sa_mask); sa.sa_flags = 0;
  sigaction(SIGTERM, &sa, nullptr); sigaction(SIGINT, &sa, nullptr);
  signal(SIGPIPE, SIG_IGN);
  std::unique_ptr<SupervisorEnv> env = make_system_env(cfgpath, cfg, cmd);
  Supervisor sup(so, env.get(), [](const std::string& m) {
    time_t t = time(nullptr);
    char b[32];
    strftime(b, sizeof b, "%Y-%m-%dT%H:%M:%S", gmtime(&t));
    fprintf(stderr, "%s farmd-supervise: %s\n", b, m.c_str());
    fflush(stderr);
  });
  while (!sup.done()) { sup.step(); env->sleep(0.25); }
  return 0;
}

}  // namespace farmd
