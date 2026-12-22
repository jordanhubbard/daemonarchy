// Run by the daemonarchy_login_trace rc service from boot until the first desktop is up, then exits. Appends one JSON
// object to /var/log/daemonarchy-login-trace.jsonl (DAEMONARCHY_LOGIN_TRACE), polling ten times a second
// (DAEMONARCHY_LOGIN_TRACE_POLL seconds, DAEMONARCHY_LOGIN_TRACE_TIMEOUT seconds, default 900).
#include <glob.h>
#include <pwd.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/un.h>
#include <unistd.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>

#include "trace.h"

using namespace logintrace;

static int64_t now_us() {
  timespec ts;
  clock_gettime(CLOCK_REALTIME, &ts);
  return int64_t(ts.tv_sec) * 1000000 + ts.tv_nsec / 1000;
}

static double mono_s() {
  timespec ts;
  clock_gettime(CLOCK_MONOTONIC, &ts);
  return double(ts.tv_sec) + double(ts.tv_nsec) / 1e9;
}

static double env_num(const char *name, double dflt) {
  const char *v = std::getenv(name);
  if (!v || !*v) return dflt;
  char *end = nullptr;
  double d = std::strtod(v, &end);
  return (end != v && !*end) ? d : dflt;
}

static std::vector<std::string> globbed(const char *pattern) {
  std::vector<std::string> out;
  glob_t g{};
  if (glob(pattern, 0, nullptr, &g) == 0)
    for (size_t i = 0; i < g.gl_pathc; i++) out.push_back(g.gl_pathv[i]);
  globfree(&g);
  return out;
}

// True when a user's Hyprland answers its IPC with at least one monitor.
static bool monitors_ready() {
  for (const auto &path : globbed("/var/run/xdg/*/hypr/*/.socket.sock")) {
    int s = socket(AF_UNIX, SOCK_STREAM, 0);
    if (s < 0) continue;
    timeval tv{0, 500000};
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
    setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv);
    sockaddr_un a{};
    a.sun_family = AF_UNIX;
    std::strncpy(a.sun_path, path.c_str(), sizeof a.sun_path - 1);
    std::string data;
    if (connect(s, reinterpret_cast<sockaddr *>(&a), sizeof a) == 0 && write(s, "j/monitors", 10) == 10) {
      char buf[65536];
      ssize_t n;
      while ((n = read(s, buf, sizeof buf)) > 0) data.append(buf, size_t(n));
    }
    close(s);
    size_t b = data.find_first_not_of(" \t\r\n");
    size_t e = data.find_last_not_of(" \t\r\n");
    if (b == std::string::npos || data[b] != '[' || data[e] != ']') continue;
    if (data.find_first_not_of(" \t\r\n", b + 1) != e) return true;  // not "[]"
  }
  return false;
}

static bool wayland_socket_up() {
  for (const auto &path : globbed("/var/run/xdg/*/wayland-[0-9]*")) {
    if (path.size() >= 5 && path.compare(path.size() - 5, 5, ".lock") == 0) continue;
    struct stat st;
    if (stat(path.c_str(), &st) == 0 && int(st.st_uid) >= kUserUid) return true;
  }
  return false;
}

static std::vector<Proc> snapshot() {
  // Normal headers: FreeBSD's ps prints nothing when every column header is empty.
  std::string out;
  if (FILE *p = popen("ps -axwwo pid,ppid,uid,comm,args 2>/dev/null", "r")) {
    char buf[8192];
    size_t n;
    while ((n = fread(buf, 1, sizeof buf, p)) > 0) out.append(buf, n);
    pclose(p);
  }
  return parse_ps(out);
}

int main() {
  const char *outp = std::getenv("DAEMONARCHY_LOGIN_TRACE");
  std::string path = outp && *outp ? outp : "/var/log/daemonarchy-login-trace.jsonl";
  double poll = env_num("DAEMONARCHY_LOGIN_TRACE_POLL", 0.1);
  double timeout = env_num("DAEMONARCHY_LOGIN_TRACE_TIMEOUT", 900);
  passwd *pw = getpwnam("sddm");
  Recorder rec(pw ? int(pw->pw_uid) : -1);
  int64_t boot = now_us();
  rec.mark("boot", boot);
  double started = mono_s(), done_at = -1;
  while (mono_s() - started < timeout) {
    int64_t t = now_us();
    bool ready = rec.has("monitor_ready") || (rec.has("user_compositor") && monitors_ready());
    bool sock = rec.has("wayland_socket") || wayland_socket_up();
    rec.observe(snapshot(), t, sock, ready);
    if (rec.done()) {
      if (done_at < 0) done_at = mono_s();
      if (mono_s() - done_at >= 2.0) {
        write_record(rec.record(boot, true), path);
        return 0;
      }
    }
    usleep(useconds_t(poll * 1e6));
  }
  write_record(rec.record(boot, false), path);
  return 0;
}
