// SPDX-License-Identifier: BSD-2-Clause
#include "build_supervisor.hpp"

#include <signal.h>
#include <sys/wait.h>
#include <unistd.h>
#ifdef __FreeBSD__
#include <sys/sysctl.h>
#include <sys/types.h>
#endif

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <thread>

namespace fs = std::filesystem;

namespace farmd {
namespace drv {
namespace release {

End classify_exit(int rc) {
  if (rc == 0) return End::Done;
  if (rc == 1 || rc == 2 || rc == 3) return End::Result;        // blockers failed, usage, advisory failures: what the build said
  if (rc == 130 || rc == 143) return End::Interrupted;           // SIGINT / SIGTERM, from the driver itself or from outside
  return End::Crashed;                                           // any other signal (137 is the OOM killer), or a status the driver never returns
}

namespace {
volatile sig_atomic_t g_stop = 0;
volatile pid_t g_child = 0;
void forward(int sig) {
  g_stop = 1;
  if (g_child > 0) kill(g_child, sig);
}

int run_child(const std::vector<std::string>& argv) {
  std::vector<char*> av;
  for (const auto& a : argv) av.push_back(const_cast<char*>(a.c_str()));
  av.push_back(nullptr);
  pid_t pid = fork();
  if (pid < 0) return 127;
  if (pid == 0) { execvp(av[0], av.data()); _exit(127); }
  g_child = pid;
  int st = 0;
  for (;;) {
    pid_t w = waitpid(pid, &st, 0);
    if (w == pid) break;
    if (w < 0 && errno != EINTR) { g_child = 0; return 127; }
  }
  g_child = 0;
  return WIFEXITED(st) ? WEXITSTATUS(st) : WIFSIGNALED(st) ? 128 + WTERMSIG(st) : 127;
}

std::string self_exe() {
  char b[4096];
#ifdef __linux__
  ssize_t n = readlink("/proc/self/exe", b, sizeof b - 1);
  if (n > 0) return std::string(b, static_cast<size_t>(n));
#elif defined(__FreeBSD__)
  size_t len = sizeof b;
  int mib[4] = {CTL_KERN, KERN_PROC, KERN_PROC_PATHNAME, -1};
  if (sysctl(mib, 4, b, &len, nullptr, 0) == 0 && len > 1) return std::string(b, len - 1);
#endif
  return "farmctl";
}

// "--name VALUE" or "--name=VALUE": the index of the next argument to look at, and the value when it is this option.
bool take(const std::vector<std::string>& a, size_t* i, const std::string& name, std::string* value) {
  const std::string& s = a[*i];
  if (s == name) { if (*i + 1 < a.size()) { *value = a[*i + 1]; *i += 1; } else value->clear(); return true; }
  if (s.rfind(name + "=", 0) == 0) { *value = s.substr(name.size() + 1); return true; }
  return false;
}
bool ledger_has_content(const std::string& dir) {
  std::error_code ec;
  const std::string p = dir + "/release.ledger.jsonl";
  return fs::is_regular_file(p, ec) && fs::file_size(p, ec) > 0;
}
}  // namespace

int supervise(const ArgvFn& next_argv, const SuperviseOptions& o) {
  auto log = o.log ? o.log : [](const std::string& s) { fprintf(stderr, "farmctl: supervisor: %s\n", s.c_str()); };
  auto sleep = o.sleep ? o.sleep : [](double s) { std::this_thread::sleep_for(std::chrono::milliseconds(static_cast<long long>(s * 1000))); };
  auto now = o.now ? o.now : []() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); };
  g_stop = 0;
  struct sigaction sa {}, old_int {}, old_term {}, old_hup {};
  sa.sa_handler = forward;
  sigemptyset(&sa.sa_mask);
  sigaction(SIGINT, &sa, &old_int); sigaction(SIGTERM, &sa, &old_term); sigaction(SIGHUP, &sa, &old_hup);
  auto restore = [&]() { sigaction(SIGINT, &old_int, nullptr); sigaction(SIGTERM, &old_term, nullptr); sigaction(SIGHUP, &old_hup, nullptr); };
  int crashes = 0;
  double delay = o.backoff;
  int rc = 0;
  for (int run = 1;; run++) {
    const double t0 = now();
    rc = run_child(next_argv());
    const double lasted = now() - t0;
    if (g_stop) { log("stopped: the driver ended with status " + std::to_string(rc) + " after the signal was passed on"); restore(); return rc; }
    const End e = classify_exit(rc);
    if (e != End::Crashed) {
      log(std::string("run ") + std::to_string(run) + " ended with a result (status " + std::to_string(rc) + "); not restarted");
      restore();
      return rc;
    }
    if (lasted > o.window) { crashes = 0; delay = o.backoff; }   // it ran for long: a fresh failure, not a loop
    if (++crashes > o.max_restarts) {
      log("the driver crashed " + std::to_string(crashes) + " times within " + std::to_string(static_cast<long long>(o.window)) + " s (last status " + std::to_string(rc) + "); giving up");
      restore();
      return kGaveUp;
    }
    log("run " + std::to_string(run) + " crashed (status " + std::to_string(rc) + (rc > 128 ? ", signal " + std::to_string(rc - 128) : std::string()) + "); resuming in " + std::to_string(static_cast<long long>(delay)) + " s (restart " + std::to_string(crashes) + " of " + std::to_string(o.max_restarts) + ")");
    sleep(delay);
    delay = std::min(delay * 2, o.backoff_max);
    if (g_stop) { restore(); return rc; }
  }
}

std::string run_dir_of(const std::vector<std::string>& args, const std::string& sub, long long now, std::string* err) {
  std::string report, resume;
  for (size_t i = 0; i < args.size(); i++) {
    std::string v;
    if (take(args, &i, "--report", &v)) report = v;
    else if (take(args, &i, "--resume", &v)) resume = v;
  }
  std::string dir = !report.empty() ? report : resume;
  if (dir.empty()) {
    const char* home = getenv("HOME");
    dir = std::string(home ? home : ".") + "/.local/state/farmctl/runs/" + sub + "-" + std::to_string(now) + "/";
  }
  std::error_code ec;
  if (!dir.empty() && dir.back() == '/') { fs::create_directories(dir, ec); }
  if (!fs::is_directory(dir, ec)) {
    if (err) *err = "--supervise needs a run directory (--report DIR or --resume DIR, an existing directory or one ending in '/'), not " + dir;
    return "";
  }
  while (dir.size() > 1 && dir.back() == '/') dir.pop_back();
  return dir;
}

std::vector<std::string> child_args(const std::vector<std::string>& args, const std::string& run_dir) {
  std::vector<std::string> out;
  for (size_t i = 0; i < args.size(); i++) {
    std::string v;
    if (args[i] == "--supervise") continue;
    if (take(args, &i, "--max-restarts", &v) || take(args, &i, "--report", &v) || take(args, &i, "--resume", &v)) continue;
    out.push_back(args[i]);
  }
  out.push_back(ledger_has_content(run_dir) ? "--resume" : "--report");
  out.push_back(run_dir);
  return out;
}

int supervise_build(const std::string& sub, const std::vector<std::string>& args) {
  std::string err;
  const std::string dir = run_dir_of(args, sub, static_cast<long long>(time(nullptr)), &err);
  if (dir.empty()) { fprintf(stderr, "farmctl build: %s\n", err.c_str()); return 2; }
  SuperviseOptions o;
  for (size_t i = 0; i < args.size(); i++) {
    std::string v;
    if (take(args, &i, "--max-restarts", &v)) o.max_restarts = std::max(0, atoi(v.c_str()));
  }
  std::ofstream slog(dir + "/supervisor.log", std::ios::app);
  o.log = [&](const std::string& s) {
    fprintf(stderr, "farmctl: supervisor: %s\n", s.c_str());
    slog << time(nullptr) << " " << s << "\n";
    slog.flush();
  };
  const std::string exe = self_exe();
  fprintf(stderr, "farmctl: supervising farmctl build %s in %s (restarts the driver with --resume after a crash)\n", sub.c_str(), dir.c_str());
  return supervise([&]() {
    std::vector<std::string> argv = {exe, "build", sub};
    for (auto& a : child_args(args, dir)) argv.push_back(a);
    return argv;
  }, o);
}

}  // namespace release
}  // namespace drv
}  // namespace farmd
