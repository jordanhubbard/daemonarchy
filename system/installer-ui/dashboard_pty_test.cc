// SPDX-License-Identifier: BSD-2-Clause
// The real progress_dashboard binary on a pseudo-terminal: the full-screen view starts in the alternate screen, draws the header
// and the stage view from a real install log, takes keys, leaves the screen, and exits with the installer's own result (or 130
// after Ctrl-C twice). Replaces the Python dashboard's interactive run as the end-to-end check of the screen.
#include <fcntl.h>
#include <poll.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <termios.h>
#include <unistd.h>

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

static int failures = 0;
#define CHECK(...) do { if (!(__VA_ARGS__)) { fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #__VA_ARGS__); ++failures; } } while (0)

static std::string xz_decode(const std::string &path) {
  std::string out;
  FILE *p = popen(("xz -dc '" + path + "'").c_str(), "r");
  if (!p) return out;
  char b[65536];
  size_t n;
  while ((n = fread(b, 1, sizeof b, p)) > 0) out.append(b, n);
  pclose(p);
  return out;
}

static std::string slurp(const std::string &path) {
  std::ifstream f(path, std::ios::binary);
  std::stringstream s;
  s << f.rdbuf();
  return s.str();
}

struct Run {
  int code = -1;
  std::string output;
  bool timed_out = false;
};

// Runs the dashboard on a new pty. `keys` are written after `delay` seconds; the run is abandoned after `limit` seconds.
static Run run(const std::string &binary, const std::vector<std::string> &args, const std::string &keys, double delay, double limit,
               const std::vector<std::string> &env) {
  Run r;
  int master = posix_openpt(O_RDWR | O_NOCTTY);
  if (master < 0 || grantpt(master) != 0 || unlockpt(master) != 0) { r.code = -2; return r; }
  std::string slave_name = ptsname(master);
  struct winsize ws{40, 120, 0, 0};
  ioctl(master, TIOCSWINSZ, &ws);
  pid_t pid = fork();
  if (pid == 0) {
    setsid();
    alarm(static_cast<unsigned>(limit) + 5);  // SIGALRM ends a stuck dashboard
    int s = open(slave_name.c_str(), O_RDWR);
    ioctl(s, TIOCSCTTY, 0);
    dup2(s, 0); dup2(s, 1); dup2(s, 2);
    if (s > 2) close(s);
    close(master);
    for (auto &e : env) putenv(const_cast<char *>(e.c_str()));
    std::vector<char *> argv;
    argv.push_back(const_cast<char *>(binary.c_str()));
    for (auto &a : args) argv.push_back(const_cast<char *>(a.c_str()));
    argv.push_back(nullptr);
    execv(binary.c_str(), argv.data());
    _exit(127);
  }
  double t = 0;
  const auto t0 = std::chrono::steady_clock::now();
  bool sent = false;
  for (;;) {
    struct pollfd p{master, POLLIN, 0};
    int n = poll(&p, 1, 50);
    if (n > 0 && (p.revents & POLLIN)) {
      char buf[8192];
      ssize_t got = read(master, buf, sizeof buf);
      if (got > 0) r.output.append(buf, got);
    }
    t = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();  // wall time: poll returns at once while output flows
    // keys go in once the screen is up (alternate screen entered), so a slow machine has set the terminal raw first
    if (!sent && !keys.empty() && t >= delay && r.output.find("\033[?1049h") != std::string::npos) { (void)!write(master, keys.data(), keys.size()); sent = true; }
    int status = 0;
    if (waitpid(pid, &status, WNOHANG) == pid) {
      r.code = WIFEXITED(status) ? WEXITSTATUS(status) : 128 + WTERMSIG(status);
      struct pollfd q{master, POLLIN, 0};
      while (poll(&q, 1, 100) > 0 && (q.revents & POLLIN)) {  // whatever the program wrote last
        char buf[8192];
        ssize_t got = read(master, buf, sizeof buf);
        if (got <= 0) break;
        r.output.append(buf, got);
      }
      break;
    }
    if (t > limit) { r.timed_out = true; break; }  // the child has alarm() set; Bazel also bounds the whole test
  }
  close(master);
  return r;
}

static std::string strip_ansi(const std::string &s) {
  std::string out;
  for (size_t i = 0; i < s.size(); ++i) {
    if (s[i] == '\033' && i + 1 < s.size() && s[i + 1] == '[') {
      i += 2;
      while (i < s.size() && !((s[i] >= '@' && s[i] <= '~'))) ++i;
    } else if (s[i] != '\r') out += s[i];
  }
  return out;
}

int main(int, char **argv) {
  std::string binary = argv[1], dir = argv[2];
  const char *test_tmp = getenv("TEST_TMPDIR");
  std::string tmp = std::string(test_tmp ? test_tmp : "/tmp") + "/dashboard_pty";  // Bazel removes TEST_TMPDIR itself
  mkdir(tmp.c_str(), 0700);
  std::string log = tmp + "/install.log", status = tmp + "/status", summary = tmp + "/summary", exit_file = tmp + "/exit";
  std::string full = xz_decode(dir + "/msi-install-1.4.1.log.xz");
  CHECK(!full.empty());
  std::vector<std::string> env = {"TERM=xterm-256color", "LANG=C.UTF-8", "DAEMONARCHY_ACTIVITY=off", "DAEMONARCHY_CELEBRATE=0",
                                  "DAEMONARCHY_UNATTENDED=1", "DAEMONARCHY_FPS=20", "TMUX=", "TMUX_PANE=",
                                  "DAEMONARCHY_GAMES=off", "DAEMONARCHY_GAMES_PREEMPT=" + tmp + "/preempt",
                                  "DAEMONARCHY_REMOTE_STATE=" + tmp + "/remote"};

  // 1. A finished successful installation: the screen opens, shows the stages, closes, and exits 0 with the summary file.
  {
    std::ofstream(log, std::ios::binary) << full;
    std::ofstream(status) << "0\n";
    Run r = run(binary, {"--exit-file", exit_file, "--summary-file", summary, log, status}, "", 0, 30, env);
    CHECK(!r.timed_out);
    CHECK(r.code == 0);
    CHECK(r.output.find("\033[?1049h") != std::string::npos);  // entered the alternate screen
    CHECK(r.output.find("\033[?1049l") != std::string::npos);  // and left it
    std::string text = strip_ansi(r.output);
    CHECK(text.find("elapsed") != std::string::npos);
    CHECK(text.find("packages") != std::string::npos);
    CHECK(slurp(exit_file) == "0\n");
    CHECK(slurp(summary).find("Total time:") != std::string::npos);
    CHECK(slurp(summary).find("Stages:") != std::string::npos);
  }
  // 2. A failed installation exits with its own code and keeps the log path in the summary; nobody is there to press a key
  // (unattended), so it does not wait.
  {
    std::ofstream(log, std::ios::binary | std::ios::trunc) << full.substr(0, full.size() / 2);
    std::ofstream(status) << "3\n";
    Run r = run(binary, {"--exit-file", exit_file, "--summary-file", summary, log, status}, "", 0, 30, env);
    CHECK(!r.timed_out);
    CHECK(r.code == 3);
    CHECK(slurp(summary).find("Full install log: ") != std::string::npos);  // the path itself is cut to the screen width
  }
  // 3. Ctrl-C does not stop the installation: the first only warns, the second leaves the screen with 130 and records nothing.
  {
    std::ofstream(log, std::ios::binary | std::ios::trunc) << full.substr(0, full.size() / 3);
    unlink(status.c_str());
    unlink(exit_file.c_str());
    // Keys: v (style), t (timeline), then Ctrl-C twice; the screen redraws only changed cells, so the effect of a key is not matched as text.
    Run r = run(binary, {"--exit-file", exit_file, log, status}, "vt\x03\x03", 1.5, 30, env);
    CHECK(!r.timed_out);
    CHECK(r.code == 130);
    CHECK(access(exit_file.c_str(), F_OK) != 0);  // an interrupted view is not the installer's result
  }
  // 4. Without a terminal the plain view runs: one line per change and no escape sequences.
  {
    std::ofstream(log, std::ios::binary | std::ios::trunc) << full;
    std::ofstream(status) << "0\n";
    std::string cmd = binary + " " + log + " " + status + " < /dev/null 2>&1";
    FILE *p = popen(cmd.c_str(), "r");
    std::string out;
    char b[4096];
    size_t n;
    while (p && (n = fread(b, 1, sizeof b, p)) > 0) out.append(b, n);
    int rc = p ? pclose(p) : -1;
    CHECK(WIFEXITED(rc) && WEXITSTATUS(rc) == 0);
    CHECK(out.find("DAEMONARCHY /") != std::string::npos);
    CHECK(out.find('\033') == std::string::npos);
  }
  // 5. 'g' without tmux: the installed games take the terminal while the installation goes on, and are stopped when it has a result.
  {
    std::ofstream(log, std::ios::binary | std::ios::trunc) << full.substr(0, full.size() / 3);
    unlink(status.c_str());
    unlink(exit_file.c_str());
    const std::string games = tmp + "/games", marker = tmp + "/played";
    std::ofstream(games) << "#!/bin/sh\necho played > '" << marker << "'\nsleep 1\necho 0 > '" << status << "'\nexec sleep 60\n";
    chmod(games.c_str(), 0755);
    std::vector<std::string> with = env;
    with.push_back("DAEMONARCHY_GAMES=");
    with.push_back("DAEMONARCHY_GAMES_BIN=" + games);
    Run r = run(binary, {"--exit-file", exit_file, log, status}, "g", 1.0, 30, with);
    CHECK(!r.timed_out);
    CHECK(r.code == 0);
    CHECK(slurp(marker) == "played\n");
  }
  if (failures) return 1;
  std::cout << "dashboard_pty_test: ok\n";
  return 0;
}
