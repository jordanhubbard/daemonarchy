#include "host.h"

#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <sys/wait.h>
#include <unistd.h>

#include <cerrno>
#include <chrono>
#include <cstdlib>
#include <ctime>
#include <thread>

#include "util.h"

namespace dnet {

RunResult RealHost::run(const std::vector<std::string> &argv, int timeout_s) {
  RunResult r;
  if (argv.empty()) return r;
  int p[2];
  if (pipe(p) != 0) return r;
  fflush(nullptr);
  pid_t pid = fork();
  if (pid < 0) { close(p[0]); close(p[1]); return r; }
  if (pid == 0) {
    setpgid(0, 0);
    int nul = open("/dev/null", O_RDONLY);
    if (nul >= 0) { dup2(nul, 0); close(nul); }
    dup2(p[1], 1);
    dup2(p[1], 2);
    close(p[0]); close(p[1]);
    std::vector<char *> a;
    for (auto &s : argv) a.push_back(const_cast<char *>(s.c_str()));
    a.push_back(nullptr);
    execvp(a[0], a.data());
    _exit(127);
  }
  setpgid(pid, pid);
  close(p[1]);
  auto start = std::chrono::steady_clock::now();
  bool eof = false;
  char buf[4096];
  while (!eof) {
    int wait_ms = -1;
    if (timeout_s > 0) {
      auto left = std::chrono::milliseconds(timeout_s * 1000) - std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start);
      if (left.count() <= 0) { r.timed_out = true; break; }
      wait_ms = (int)left.count();
    }
    struct pollfd pf = {p[0], POLLIN, 0};
    int n = poll(&pf, 1, wait_ms);
    if (n < 0 && errno == EINTR) continue;
    if (n == 0) { r.timed_out = true; break; }
    if (n < 0) break;
    ssize_t k = read(p[0], buf, sizeof buf);
    if (k > 0) r.out.append(buf, (size_t)k);
    else if (k == 0) eof = true;
    else if (errno != EINTR) break;
  }
  close(p[0]);
  if (r.timed_out) { kill(-pid, SIGKILL); kill(pid, SIGKILL); }
  int st = 0;
  waitpid(pid, &st, 0);
  r.status = WIFEXITED(st) ? WEXITSTATUS(st) : -1;
  return r;
}

bool RealHost::have(const std::string &program) {
  if (program.find('/') != std::string::npos) return access(program.c_str(), X_OK) == 0;
  const char *path = getenv("PATH");
  std::string p = path ? path : "/sbin:/bin:/usr/sbin:/usr/bin:/usr/local/sbin:/usr/local/bin";
  for (auto &d : split(p, ':')) if (!d.empty() && access((d + "/" + program).c_str(), X_OK) == 0) return true;
  return false;
}
void RealHost::sleep_s(double s) { std::this_thread::sleep_for(std::chrono::milliseconds((long)(s * 1000))); }
long RealHost::now() { return (long)time(nullptr); }

Paths Paths::from_env() {
  Paths p;
  const char *root = getenv("DAEMONARCHY_NET_ROOT");
  if (root && *root) {
    std::string r = root;
    for (std::string *s : {&p.state, &p.log, &p.run, &p.resolv, &p.boot_leases, &p.dhclient_piddir, &p.wpa_conf, &p.wpa_ctrl, &p.debug_state, &p.firmware_dirs,
                           &p.extra_firmware_dirs, &p.share})
      *s = r + *s;
  }
  auto over = [](const char *name, std::string *s) { const char *e = getenv(name); if (e && *e) *s = e; };
  over("DAEMONARCHY_NET_STATE", &p.state);
  over("DAEMONARCHY_NET_LOG", &p.log);
  over("DAEMONARCHY_NET_RUN", &p.run);
  over("DAEMONARCHY_NET_RESOLV", &p.resolv);
  over("DAEMONARCHY_NET_SELF", &p.self);
  return p;
}

}  // namespace dnet
