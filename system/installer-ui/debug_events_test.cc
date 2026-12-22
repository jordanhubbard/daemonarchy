// Port of tests/remote-debug-events.py: a private broadcast-socket fixture; never sends events to system devd.
// argv[1] = the debug_events binary.
#include <fcntl.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <signal.h>
#include <sys/wait.h>
#include <unistd.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>
#include <vector>

static int failures = 0;
#define CHECK(...) do { if (!(__VA_ARGS__)) { fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #__VA_ARGS__); failures++; } } while (0)

static std::string slurp(const std::string &p) { std::ifstream f(p, std::ios::binary); std::stringstream s; s << f.rdbuf(); return s.str(); }
static int count(const std::string &text, const std::string &needle) {
  int n = 0;
  for (size_t p = text.find(needle); p != std::string::npos; p = text.find(needle, p + 1)) n++;
  return n;
}
static double now() { timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec / 1e9; }

static bool wait_events(const std::string &log, int want, pid_t child) {
  double deadline = now() + 5;
  while (now() < deadline) {
    if (count(slurp(log), "\"kind\": \"devd-event\"") >= want) return true;
    int st;
    if (waitpid(child, &st, WNOHANG) == child) return false;  // the reader exited early
    usleep(50000);
  }
  return false;
}

int main(int argc, char **argv) {
  if (argc < 2) return 2;
  char t1[] = "/tmp/daemonarchy-events-test-XXXXXX", t2[] = "/tmp/dd-XXXXXX";
  if (!mkdtemp(t1) || !mkdtemp(t2)) return 2;
  std::string work = t1, state = work + "/state", logs = work + "/logs", sock = std::string(t2) + "/s";
  mkdir(state.c_str(), 0700);
  mkdir(logs.c_str(), 0700);
  std::ofstream(state + "/active") << "";
  std::ofstream(state + "/generation") << "fixture-generation\n";
  int server = socket(AF_UNIX, SOCK_SEQPACKET, 0);
  sockaddr_un a{};
  a.sun_family = AF_UNIX;
  strcpy(a.sun_path, sock.c_str());
  CHECK(bind(server, (sockaddr *)&a, sizeof a) == 0);
  CHECK(listen(server, 2) == 0);
  std::string parent = std::to_string(getpid());
  pid_t child = fork();
  if (child == 0) {
    execl(argv[1], argv[1], state.c_str(), "fixture-generation", logs.c_str(), parent.c_str(), sock.c_str(), (char *)nullptr);
    _exit(127);
  }
  std::string log = logs + "/events.log";
  int conn = accept(server, nullptr, nullptr);
  CHECK(conn >= 0);
  send(conn, "fixture-first-event\n", 20, 0);
  CHECK(wait_events(log, 1, child));
  CHECK(slurp(log).find("\"message\": \"fixture-first-event\\n\"") != std::string::npos);
  close(conn);
  // A devd-like disconnect must reconnect while the session stays active.
  conn = accept(server, nullptr, nullptr);
  CHECK(conn >= 0);
  send(conn, "fixture-after-reconnect\n", 24, 0);
  CHECK(wait_events(log, 2, child));
  CHECK(count(slurp(log), "\"kind\": \"devd-connected\"") == 2);
  struct stat st;
  CHECK(stat(log.c_str(), &st) == 0 && (st.st_mode & 0777) == 0600);
  std::ofstream(state + "/generation") << "replacement-generation\n";
  double deadline = now() + 8;
  int status = -1;
  pid_t r = 0;
  while ((r = waitpid(child, &status, WNOHANG)) == 0 && now() < deadline) usleep(100000);
  CHECK(r == child && WIFEXITED(status) && WEXITSTATUS(status) == 0);
  close(conn);
  close(server);
  if (r == 0) { kill(child, SIGTERM); waitpid(child, &status, 0); }
  if (failures) { fprintf(stderr, "%d check(s) failed\n", failures); return 1; }
  puts("debug_events_test: ok");
  return 0;
}
