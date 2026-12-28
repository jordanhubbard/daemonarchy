// Bounded, read-only diagnostics for a debugging session: a snapshot, and a collector that keeps a rotated log an agent can read and follow.
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <unistd.h>

#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <sstream>

#include "dbg.h"

namespace ddbg {

namespace {
const int64_t LIMIT = 4 * 1024 * 1024, SAMPLE_LIMIT = 1024 * 1024;

std::string probe(const std::string &label, const std::vector<std::string> &argv) {
  std::string out;
  int rc = run(argv, &out, 3);
  return "\n--- " + label + " ---\n" + out + "\n--- " + label + " exit=" + std::to_string(rc) + " ---\n";
}

void rotate_append(const std::string &dir, std::string sample) {
  std::string log = dir + "/observer.log";
  if ((int64_t)sample.size() > SAMPLE_LIMIT) sample = sample.substr(0, (size_t)SAMPLE_LIMIT - 100) + "\n=== SAMPLE TRUNCATED ===\n";   // a pathological ring cannot defeat the cap
  if (file_size(log) + (int64_t)sample.size() > LIMIT) rename(log.c_str(), (dir + "/observer.previous.log").c_str());
  append_file(log, sample);
}

volatile sig_atomic_t g_stop = 0;
void on_sig(int) { g_stop = 1; }

std::string last_lines(const std::string &t, size_t n) {
  size_t pos = t.size();
  for (size_t i = 0; i < n && pos > 0; i++) { pos = t.rfind('\n', pos - 1); if (pos == std::string::npos) return t; }
  return pos == std::string::npos ? t : t.substr(pos + 1);
}

int devd_open() {
  int fd = socket(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0);
  if (fd < 0) return -1;
  sockaddr_un a{};
  a.sun_family = AF_UNIX;
  strncpy(a.sun_path, "/var/run/devd.seqpacket.pipe", sizeof a.sun_path - 1);
  if (connect(fd, (sockaddr *)&a, sizeof a) != 0) { close(fd); return -1; }
  return fd;
}
}  // namespace

std::string snapshot_text() {
  std::ostringstream o;
  o << "=== SNAPSHOT " << utc_now() << " ===\n";
  o << probe("identity", {"uname", "-a"});
  o << probe("boot", {"sysctl", "kern.boottime", "kern.osreldate", "debug.bootverbose"});
  o << probe("kernel", {"dmesg", "-a"});
  o << probe("console", {"sysctl", "kern.vty"});
  o << probe("processes", {"ps", "-axo", "pid,ppid,uid,etime,stat,wchan,pcpu,pmem,comm"});
  o << probe("memory", {"vmstat", "-s"});
  o << probe("storage", {"iostat", "-x"});
  o << probe("pools", {"zpool", "status", "-x"});
  o << probe("pool-io", {"zpool", "iostat", "-Hp"});
  // only named, known probes: broad sysctl enumeration can enter unsafe drivers
  std::vector<std::string> names{"sysctl", "hw.acpi.acline", "hw.acpi.battery.life", "hw.acpi.thermal.tz0.temperature", "vm.stats.vm.v_free_count",
                                 "vm.stats.vm.v_inactive_count", "kstat.zfs.misc.arcstats.size", "kstat.zfs.misc.arcstats.c", "kstat.zfs.misc.arcstats.c_max"};
  long cores = sysconf(_SC_NPROCESSORS_ONLN);
  for (long n = 0; n < (cores > 64 ? 64 : cores); n++) names.push_back("dev.cpu." + std::to_string(n) + ".temperature");
  o << probe("sensors", names);
  o << probe("modules", {"kldstat"});
  o << "=== END SNAPSHOT ===\n";
  return o.str();
}

int cmd_snapshot() {
  fputs(snapshot_text().c_str(), stdout);
  return 0;
}

std::string dmesg_delta(const std::string &before, const std::string &after) {
  if (before.empty() || after.compare(0, before.size(), before) == 0) return after.substr(before.size());
  std::string b = before;
  while (!b.empty() && b.back() == '\n') b.pop_back();
  std::string last = b.substr(b.rfind('\n') == std::string::npos ? 0 : b.rfind('\n') + 1);
  size_t pos = last.empty() ? std::string::npos : after.rfind(last);
  if (pos != std::string::npos) { std::string r = after.substr(pos + last.size()); return !r.empty() && r[0] == '\n' ? r.substr(1) : r; }
  return "[kernel ring wrapped]\n" + after;
}

void ensure_collector(const std::string &st) {
  std::string pid = trim(slurp(st + "/observer.pid"));
  if (!pid.empty() && kill((pid_t)atol(pid.c_str()), 0) == 0 && proc_command((pid_t)atol(pid.c_str())).find("_collect") != std::string::npos) return;
  pid_t c = fork();
  if (c != 0) { if (c > 0) { spit(st + "/observer.pid", std::to_string(c) + "\n"); usleep(200000); } return; }   // a dead collector is restarted; a reused pid is never signalled
  setsid();
  int lg = open((st + "/observer-startup.log").c_str(), O_WRONLY | O_CREAT | O_APPEND, 0600);
  int nul = open("/dev/null", O_RDONLY);
  dup2(nul, 0); dup2(lg, 1); dup2(lg, 2);
  execl(self_path().c_str(), self_path().c_str(), "_collect", (char *)nullptr);
  _exit(127);
}

int cmd_collect(const std::string &st) {
  std::string dir = log_dir();
  mkdirs(dir, 0700);
  signal(SIGTERM, on_sig);
  signal(SIGINT, on_sig);
  append_file(dir + "/observer.log", "=== SESSION START " + utc_now() + " ===\n");
  int devd = devd_open();
  if (devd < 0) append_file(dir + "/events.log", "Passive devd events unavailable on this system.\n");
  std::string old_kernel;
  for (int count = 0; !g_stop && has_grant(st) && listener_pid(st); count++) {
    std::ostringstream s;
    s << "\n=== HEARTBEAT " << utc_now() << " ===\n";
    std::string kernel;
    int rc = run({"dmesg", "-a"}, &kernel, 3);
    s << "\n--- kernel exit=" << rc << " (initial snapshot, then new lines) ---\n" << (old_kernel.empty() ? kernel : dmesg_delta(old_kernel, kernel));
    old_kernel = kernel;
    s << probe("messages", {"tail", "-n", "60", "/var/log/messages"});
    if (count % 5 == 0) s << snapshot_text();
    std::string act = trim(slurp(st + "/progress"));
    if (!act.empty()) s << "\n--- agent activity ---\n" << act << "\n";
    rotate_append(dir, s.str());
    for (int waited = 0; waited < 2000 && !g_stop; waited += 100) {   // sleep two seconds, reading device events meanwhile
      pollfd p{devd, POLLIN, 0};
      if (poll(&p, devd >= 0 ? 1 : 0, 100) > 0 && (p.revents & (POLLIN | POLLHUP))) {
        char b[8192];
        ssize_t n = recv(devd, b, sizeof b - 1, 0);
        if (n <= 0) { close(devd); devd = -1; continue; }
        b[n] = 0;
        append_file(dir + "/events.log", utc_now() + " " + trim(std::string(b)) + "\n");
      }
    }
  }
  if (devd >= 0) close(devd);
  unlink((st + "/observer.pid").c_str());
  return 0;
}

int cmd_observe(const std::string &st) {
  if (!has_grant(st)) { fputs("daemonarchy-debug: requires an active debug session (run listen first)\n", stderr); return 1; }
  ensure_collector(st);
  std::string dir = log_dir();
  mkdirs(dir, 0700);
  printf("=== DAEMONARCHY OBSERVER STREAM ===\n");
  fputs(snapshot_text().c_str(), stdout);   // the receiver gets a fresh state snapshot, not only later changes
  printf("\n=== RETAINED SESSION LOG (follow) ===\n");
  if (exists(dir + "/observer.previous.log")) fputs(last_lines(slurp(dir + "/observer.previous.log"), 200).c_str(), stdout);
  fflush(stdout);
  for (const char *f : {"/observer.log", "/events.log"}) append_file(dir + f, "");
  pid_t tail = fork();
  if (tail == 0) {
    execlp("tail", "tail", "-n", "400", "-F", (dir + "/observer.log").c_str(), (dir + "/events.log").c_str(), (char *)nullptr);
    _exit(127);
  }
  signal(SIGINT, on_sig);
  signal(SIGTERM, on_sig);
  signal(SIGHUP, on_sig);
  int rc = 0;
  while (!g_stop && has_grant(st)) {
    int status;
    if (waitpid(tail, &status, WNOHANG) == tail) { tail = 0; break; }
    std::string pid = trim(slurp(st + "/observer.pid"));
    if (pid.empty() || kill((pid_t)atol(pid.c_str()), 0) != 0) {
      fputs("Diagnostics collector stopped; reconnect to restart it. Inspect observer-startup.log.\n", stderr);
      rc = 75;
      break;
    }
    sleep(1);
  }
  if (tail > 0) { kill(tail, SIGTERM); waitpid(tail, nullptr, 0); }
  return rc;
}

}  // namespace ddbg
