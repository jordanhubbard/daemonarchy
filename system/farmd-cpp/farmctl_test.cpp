// SPDX-License-Identifier: BSD-2-Clause
// farmctl against a real farmd on loopback: verbs, --json, and the distinct exit codes.
#include <fcntl.h>
#include <netinet/in.h>
#include <signal.h>
#include <sys/socket.h>
#include <sys/wait.h>

#include <cstring>

#include "http.hpp"
#include "testutil.hpp"

using namespace tu;

namespace {
const char* kFarmd = "system/farmd-cpp/farmd";
const char* kCtl = "system/farmd-cpp/farmctl";

int free_port() {
  int fd = socket(AF_INET, SOCK_STREAM, 0);
  struct sockaddr_in a;
  memset(&a, 0, sizeof a);
  a.sin_family = AF_INET; a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  bind(fd, reinterpret_cast<struct sockaddr*>(&a), sizeof a);
  socklen_t l = sizeof a;
  getsockname(fd, reinterpret_cast<struct sockaddr*>(&a), &l);
  int p = ntohs(a.sin_port);
  close(fd);
  return p;
}

struct Out { int code = -1; std::string out; };

// Run farmctl with ARGS (already shell-quoted), capture stdout, return its exit code.
Out ctl(const std::string& endpoint, const std::string& args) {
  Out o;
  std::string cmd = std::string(kCtl) + " --endpoint " + endpoint + " " + args + " 2>/dev/null";
  FILE* p = popen(cmd.c_str(), "r");
  char buf[4096];
  size_t n;
  while ((n = fread(buf, 1, sizeof buf, p)) > 0) o.out.append(buf, n);
  int st = pclose(p);
  o.code = WIFEXITED(st) ? WEXITSTATUS(st) : -1;
  return o;
}

struct Daemon {
  pid_t pid = 0;
  int port = 0;
  std::string url;
  ~Daemon() { if (pid > 0) { kill(pid, SIGTERM); int st; waitpid(pid, &st, 0); } }
  void start(const std::string& dir, Json over) {
    port = free_port();
    Json j = Json::object();
    j["node"] = "ctl"; j["listen"] = "127.0.0.1:" + std::to_string(port); j["state_dir"] = dir + "/s"; j["kinds"] = kinds_json();
    j["start_settle"] = 0; j["tick"] = 0.1; j["kill_grace"] = 0.5; j["shutdown_tasks"] = "stop";
    j["thresholds"] = J(R"({"run":1.0,"reject":1.0})"); j["metrics"] = J(R"(["disk"])");
    for (const auto& kv : over.obj()) j[kv.first] = kv.second;
    std::string cfg = dir + "/c.json";
    std::ofstream(cfg) << j.dump();
    url = "http://127.0.0.1:" + std::to_string(port);
    pid = fork();
    if (pid == 0) {
      int nul = open("/dev/null", O_WRONLY);
      dup2(nul, 1); dup2(nul, 2);
      execl(kFarmd, kFarmd, "serve", "--config", cfg.c_str(), nullptr);
      _exit(127);
    }
    wait_for([&] { Response r; std::string e; return http_request(url, "GET", "/v1/health", {}, "", &r, &e, 2) && r.status == 200; });
  }
};
}  // namespace

TEST(submit_wait_logs_and_exit_codes) {
  TmpDir td;
  Daemon d;
  d.start(td.path, Json::object());
  Out o = ctl(d.url, "task submit sh 'echo hello-ctl' --wait");
  CHECK_EQ(o.code, 0);
  CHECK(o.out.find("succeeded") != std::string::npos);
  std::string id = o.out.substr(0, o.out.find('\n'));
  Out lg = ctl(d.url, "task logs " + id);
  CHECK_EQ(lg.code, 0); CHECK_EQ(lg.out, std::string("hello-ctl\n"));
  Out fl = ctl(d.url, "task submit sh 'exit 3' --wait");
  CHECK_EQ(fl.code, 6);
  Out nf = ctl(d.url, "task get 1000000000-deadbeef");
  CHECK_EQ(nf.code, 5);
  Out js = ctl(d.url, "--json task get " + id);
  CHECK_EQ(js.code, 0);
  CHECK_EQ(J(js.out).get("state").str(), std::string("succeeded"));
  Out st = ctl(d.url, "--json status");
  CHECK_EQ(st.code, 0); CHECK_EQ(J(st.out).get("draining").as_bool(), false);
  CHECK_EQ(ctl(d.url, "task bogus x").code, 2);
}

TEST(backpressure_cancel_and_unreachable) {
  TmpDir td;
  Daemon d;
  Json o = Json::object(); o["max_running"] = 1; o["max_backlog"] = 1;
  d.start(td.path, o);
  Out busy = ctl(d.url, "task submit sleep 30");
  CHECK_EQ(busy.code, 0);
  std::string bid = busy.out.substr(0, busy.out.find('\n'));
  CHECK(wait_for([&] { return ctl(d.url, "--json task get " + bid).out.find("\"running\"") != std::string::npos; }));
  Out q = ctl(d.url, "task submit sleep 30");
  CHECK_EQ(q.code, 0);
  std::string qid = q.out.substr(0, q.out.find('\n'));
  CHECK_EQ(ctl(d.url, "task submit echo x").code, 3);   // backlog full -> 429 -> exit 3
  Out c = ctl(d.url, "task cancel " + qid);
  CHECK_EQ(c.code, 0); CHECK(c.out.find("cancelled") != std::string::npos);
  CHECK_EQ(ctl(d.url, "task cancel " + bid).code, 0);
  CHECK(wait_for([&] { return J(ctl(d.url, "--json task list --state cancelled").out).get("tasks").arr().size() == 2; }));
  CHECK_EQ(ctl("http://127.0.0.1:1", "status").code, 4);   // nothing listens: unreachable
}

TEST_MAIN()
