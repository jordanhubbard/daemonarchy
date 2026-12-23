// SPDX-License-Identifier: BSD-2-Clause
// farmctl task run / attach: streamed output, Ctrl-C cancel-and-wait, detach key and reattach, fleet attach.
#include <fcntl.h>
#include <signal.h>
#include <sys/ioctl.h>
#include <sys/wait.h>
#include <unistd.h>
#include <cstring>
#include <fstream>

#include "api.hpp"
#include "fleet.hpp"
#include "testutil.hpp"

using namespace tu;

namespace {
const char* kCtl = "system/farmd-cpp/farmctl";

struct Node {
  TmpDir td;
  UtilVar util;
  std::unique_ptr<Farm> farm;
  std::unique_ptr<Auth> auth;
  std::unique_ptr<HttpServer> srv;
  std::string url;
  explicit Node(const std::string& name) {
    Json o = Json::object(); o["node"] = name; o["max_running"] = 2;
    farm.reset(new Farm(make_cfg(td.path + "/state", o), util.fn()));
    auth.reset(new Auth("", ""));
    farm->set_auth_open(true);
    srv.reset(new HttpServer([this](const Request& rq) { return handle_request(*farm, *auth, rq); }));
    std::string err;
    if (!srv->listen_tcp("127.0.0.1:0", &err)) throw std::runtime_error(err);
    url = "http://127.0.0.1:" + std::to_string(srv->port());
    srv->start();
    farm->start_loop();
  }
  ~Node() { srv->stop(); farm->shutdown(); }
  std::string state_of(const std::string& id) { return farm->get(Client{}, id).get("state").str(); }
  std::string only_task_id() {
    Json l = farm->list(Client{}, "", "", 10);
    return l.get("tasks").arr().empty() ? "" : l.get("tasks").arr()[0].get("id").str();
  }
};

int run(const std::string& cmd, std::string* out = nullptr, bool merge = true) {
  FILE* p = popen((merge ? cmd + " 2>&1" : cmd + " 2>/dev/null").c_str(), "r");
  std::string o;
  char buf[2048];
  size_t n;
  while ((n = fread(buf, 1, sizeof buf, p)) > 0) o.append(buf, n);
  int st = pclose(p);
  if (out) *out = o;
  return WIFEXITED(st) ? WEXITSTATUS(st) : -1;
}

// A farmctl child with stdout (and stderr) on a pipe; stdin on a pty when asked.
struct Child {
  pid_t pid = -1;
  int out = -1, master = -1;
  std::string seen;
  bool read_until(const std::string& needle, double secs = 15) {
    return wait_for([&] {
      char b[1024];
      ssize_t n;
      while ((n = read(out, b, sizeof b)) > 0) seen.append(b, static_cast<size_t>(n));
      return seen.find(needle) != std::string::npos;
    }, secs);
  }
  int finish() {
    int st = 0;
    waitpid(pid, &st, 0);
    char b[1024];
    ssize_t n;
    while ((n = read(out, b, sizeof b)) > 0) seen.append(b, static_cast<size_t>(n));
    return WIFEXITED(st) ? WEXITSTATUS(st) : 128 + WTERMSIG(st);
  }
};

Child spawn(const std::vector<std::string>& args, bool pty) {
  Child c;
  int p[2];
  if (pipe(p) != 0) throw std::runtime_error("pipe");
  if (pty) {
    c.master = posix_openpt(O_RDWR | O_NOCTTY);
    grantpt(c.master); unlockpt(c.master);
  }
  std::string slave = pty ? ptsname(c.master) : "";
  c.pid = fork();
  if (c.pid == 0) {
    setsid();
    if (pty) {
      int s = open(slave.c_str(), O_RDWR);
      ioctl(s, TIOCSCTTY, 0);
      dup2(s, 0);
    }
    dup2(p[1], 1); dup2(p[1], 2);
    close(p[0]);
    std::vector<char*> av;
    av.push_back(const_cast<char*>(kCtl));
    for (const auto& a : args) av.push_back(const_cast<char*>(a.c_str()));
    av.push_back(nullptr);
    execv(kCtl, av.data());
    _exit(127);
  }
  close(p[1]);
  c.out = p[0];
  fcntl(c.out, F_SETFL, O_NONBLOCK);
  return c;
}
}  // namespace

TEST(run_streams_the_output_and_maps_the_exit_status) {
  Node n("alpha");
  std::string out;
  CHECK_EQ(run(std::string(kCtl) + " --endpoint " + n.url + " task run sh 'echo hello; echo there >&2'", &out), 0);
  CHECK(out.find("hello") != std::string::npos);
  CHECK(out.find("there") != std::string::npos);
  CHECK(out.find("succeeded") != std::string::npos);
  CHECK_EQ(run(std::string(kCtl) + " --endpoint " + n.url + " task run sh 'echo bad; exit 3'", &out), 6);
  CHECK(out.find("bad") != std::string::npos);
  CHECK(out.find("failed") != std::string::npos);
  // the shim path: submit --attach is the same as run; stdout carries only the job's output
  CHECK_EQ(run(std::string(kCtl) + " --endpoint " + n.url + " task submit --attach sh 'echo viaflag'", &out, false), 0);
  CHECK_EQ(out, std::string("viaflag\n"));
}

TEST(interrupt_cancels_at_once_waits_for_farmd_and_exits_130) {
  Node n("alpha");
  Child c = spawn({"--endpoint", n.url, "task", "run", "sh", "echo started; exec sleep 120"}, false);
  CHECK(c.read_until("started"));
  kill(c.pid, SIGINT);
  CHECK_EQ(c.finish(), 130);
  // by the time farmctl has exited, farmd has settled the cancellation: nothing is left running
  CHECK_EQ(n.state_of(n.only_task_id()), std::string("cancelled"));
  CHECK_EQ(n.farm->status().get("running").as_int(), 0LL);
  CHECK(c.seen.find("cancelling") != std::string::npos);
}

TEST(detach_key_leaves_the_job_running_and_attach_replays_and_finishes) {
  Node n("alpha");
  Child c = spawn({"--endpoint", n.url, "task", "run", "sh", "echo one; sleep 4; echo two"}, true);
  CHECK(c.read_until("one"));
  CHECK_EQ(write(c.master, "\x1d", 1), 1);
  CHECK_EQ(c.finish(), 7);
  std::string id = n.only_task_id();
  CHECK_EQ(n.state_of(id), std::string("running"));              // still running after the detach
  CHECK(c.seen.find("detached") != std::string::npos);
  std::string out;
  CHECK_EQ(run(std::string(kCtl) + " --endpoint " + n.url + " task attach " + id, &out), 0);
  CHECK(out.find("one") != std::string::npos);                    // the whole persisted log, from the start
  CHECK(out.find("two") != std::string::npos);
  // attach to a finished job just replays it
  CHECK_EQ(run(std::string(kCtl) + " --endpoint " + n.url + " task attach " + id, &out), 0);
  CHECK(out.find("two") != std::string::npos);
  CHECK_EQ(run(std::string(kCtl) + " --endpoint " + n.url + " task attach nosuchid", &out), 5);
  close(c.master); close(c.out);
}

TEST(sighup_detaches_and_a_custom_detach_key_works) {
  Node n("alpha");
  Child c = spawn({"--endpoint", n.url, "task", "run", "sh", "echo up; sleep 30"}, false);
  CHECK(c.read_until("up"));
  kill(c.pid, SIGHUP);
  CHECK_EQ(c.finish(), 7);
  CHECK_EQ(n.state_of(n.only_task_id()), std::string("running"));
  n.farm->cancel(Client{}, n.only_task_id());
  Child d = spawn({"--endpoint", n.url, "--detach-key", "^X", "task", "run", "sh", "echo up2; sleep 30"}, true);
  CHECK(d.read_until("up2"));
  CHECK_EQ(write(d.master, "\x1d", 1), 1);                        // Ctrl-] is an ordinary byte now
  usleep(500 * 1000);
  CHECK_EQ(write(d.master, "\x18", 1), 1);                        // Ctrl-X
  CHECK_EQ(d.finish(), 7);
  close(d.master); close(d.out);
}

TEST(fleet_attach_finds_the_worker_and_submit_attach_streams) {
  Node a("alpha"), b("beta");
  TmpDir td;
  { std::ofstream(td.path + "/reg.json") << "{\"workers\":[{\"name\":\"alpha\",\"endpoint\":\"" + a.url + "\"},{\"name\":\"beta\",\"endpoint\":\"" + b.url + "\"}]}"; }
  Json spec = Json::object(); spec["kind"] = "sh"; spec["args"] = Json(Json::Arr{Json("echo on-beta")});
  std::string id = b.farm->submit(Client{}, spec).get("id").str();
  CHECK(wait_for([&] { return b.state_of(id) == "succeeded"; }));
  std::string out;
  CHECK_EQ(run(std::string(kCtl) + " --registry " + td.path + "/reg.json fleet attach " + id, &out), 0);
  CHECK(out.find("on-beta") != std::string::npos);
  CHECK(out.find("on beta") != std::string::npos);
  CHECK_EQ(run(std::string(kCtl) + " --registry " + td.path + "/reg.json fleet attach nosuch", &out), 5);
  CHECK_EQ(run(std::string(kCtl) + " --registry " + td.path + "/reg.json fleet submit --worker alpha --attach sh 'echo fa'", &out, false), 0);
  CHECK_EQ(out, std::string("fa\n"));
}

TEST_MAIN()
