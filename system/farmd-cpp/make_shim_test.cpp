// SPDX-License-Identifier: BSD-2-Clause
// The make shim: targets read statically from the Makefile, run as farmd jobs, streamed; Ctrl-C, detach and `make attach`.
#include <fcntl.h>
#include <signal.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#include <cstring>
#include <fstream>

#include "api.hpp"
#include "testutil.hpp"

using namespace tu;

namespace {
const char* kMake = "system/farmd-cpp/make";

struct Node {
  TmpDir td;
  UtilVar util;
  std::unique_ptr<Farm> farm;
  std::unique_ptr<Auth> auth;
  std::unique_ptr<HttpServer> srv;
  std::string url;
  Node() {
    Json k = kinds_json();
    // a stand-in for the bazel kind: it echoes its arguments; FAIL fails; SLEEP waits to be cancelled
    k["bazel"] = Json(Json::Obj{{"argv", J("[\"/bin/sh\",\"-c\",\"echo \\\"$@\\\"; case \\\"$*\\\" in *FAIL*) exit 1;; *SLEEP*) sleep 60;; esac\",\"fake\"]")}, {"max_args", Json(64)}});
    Json o = Json::object(); o["node"] = "alpha"; o["max_running"] = 2; o["kinds"] = k;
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
  std::string last_id() { Json l = farm->list(Client{}, "", "", 50); std::string b; for (const auto& t : l.get("tasks").arr()) if (t.get("id").str() > b) b = t.get("id").str(); return b; }
  size_t count() { return farm->list(Client{}, "", "", 50).get("tasks").arr().size(); }
};

int run(const std::string& cmd, std::string* out = nullptr) {
  FILE* p = popen((cmd + " 2>&1").c_str(), "r");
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

Child spawn(const std::vector<std::string>& args, bool pty, const std::string& cwd, const std::string& endpoint) {
  Child c;
  int p[2];
  if (pipe(p) != 0) throw std::runtime_error("pipe");
  if (pty) {
    c.master = posix_openpt(O_RDWR | O_NOCTTY);
    grantpt(c.master); unlockpt(c.master);
  }
  std::string slave = pty ? ptsname(c.master) : "";
  std::string mk = std::string(getenv("PWD") ? getenv("PWD") : ".") + "/" + kMake;   // absolute: the child changes directory
  c.pid = fork();
  if (c.pid == 0) {
    setsid();
    setenv("FARMD_ENDPOINT", endpoint.c_str(), 1);
    if (chdir(cwd.c_str()) != 0) _exit(126);
    if (pty) {
      int s = open(slave.c_str(), O_RDWR);
      ioctl(s, TIOCSCTTY, 0);
      dup2(s, 0);
    }
    dup2(p[1], 1); dup2(p[1], 2);
    close(p[0]);
    std::vector<char*> av;
    av.push_back(const_cast<char*>(mk.c_str()));
    for (const auto& a : args) av.push_back(const_cast<char*>(a.c_str()));
    av.push_back(nullptr);
    execv(mk.c_str(), av.data());
    _exit(127);
  }
  close(p[1]);
  c.out = p[0];
  fcntl(c.out, F_SETFL, O_NONBLOCK);
  return c;
}

// A workspace with a package directory whose Makefile names the targets.
struct Tree {
  TmpDir td;
  std::string ws, pkg;
  Tree() {
    ws = td.path + "/ws"; pkg = ws + "/pkgs/gzip";
    mkdir(ws.c_str(), 0755); mkdir((ws + "/pkgs").c_str(), 0755); mkdir(pkg.c_str(), 0755);
    { std::ofstream(ws + "/MODULE.bazel") << "module(name = \"t\")\n"; }
    std::ofstream(pkg + "/Makefile") <<
      "# plain make syntax is never executed\n"
      "all:\n\t@false\n"
      "# bazel: all build //pkgs/gzip:gzip\n"
      "# bazel: check test //pkgs/gzip:tests //pkgs/gzip:more\n"
      "# bazel: bad build //pkgs/gzip:FAIL\n"
      "# bazel: sleepy run //pkgs/gzip:SLEEP\n"
      "# bazel: two build //a:a\n"
      "# bazel: two test //b:b\n";
  }
  std::string cmd(const Node& n, const std::string& args) const { return "cd " + pkg + " && env FARMD_ENDPOINT=" + n.url + " " + std::string(std::getenv("PWD") ? std::getenv("PWD") : ".") + "/" + kMake + " " + args; }
};
}  // namespace

TEST(targets_come_from_the_makefile_comments_and_run_as_streamed_farmd_jobs) {
  Node n;
  Tree t;
  std::string out;
  CHECK_EQ(run(t.cmd(n, ""), &out), 0);                                   // no target: "all"
  CHECK(out.find(t.ws + " build //pkgs/gzip:gzip") != std::string::npos);  // workspace dir first, then the Bazel verb and labels
  CHECK(out.find("succeeded") != std::string::npos);
  CHECK_EQ(run(t.cmd(n, "check"), &out), 0);
  CHECK(out.find(t.ws + " test //pkgs/gzip:tests //pkgs/gzip:more") != std::string::npos);
  // several targets and several lines per target run in order
  CHECK_EQ(run(t.cmd(n, "two all"), &out), 0);
  size_t a = out.find(" build //a:a"), b = out.find(" test //b:b"), c = out.find(" build //pkgs/gzip:gzip");
  CHECK(a != std::string::npos && b != std::string::npos && c != std::string::npos && a < b && b < c);
  // the job is labelled so a later `make attach` can find it
  Json l = n.farm->list(Client{}, "", "origin:make", 50);
  CHECK(l.get("tasks").arr().size() >= 5);
}

TEST(a_failing_job_stops_the_run_with_make_s_exit_status_2) {
  Node n;
  Tree t;
  std::string out;
  CHECK_EQ(run(t.cmd(n, "bad check"), &out), 2);
  CHECK(out.find("failed") != std::string::npos);
  CHECK(out.find("//pkgs/gzip:tests") == std::string::npos);              // check never ran
}

TEST(dry_run_prints_the_bazel_commands_and_unknown_things_are_make_errors) {
  Node n;
  Tree t;
  std::string out;
  CHECK_EQ(run(t.cmd(n, "-n check two"), &out), 0);
  CHECK_EQ(out, std::string("bazel test //pkgs/gzip:tests //pkgs/gzip:more\nbazel build //a:a\nbazel test //b:b\n"));
  CHECK_EQ(n.count(), size_t(0));                                         // nothing submitted
  CHECK_EQ(run(t.cmd(n, "nosuch"), &out), 2);
  CHECK(out.find("No rule to make target 'nosuch'") != std::string::npos);
  CHECK_EQ(run(t.cmd(n, "--frobnicate"), &out), 2);
  CHECK_EQ(run("cd " + t.ws + " && env FARMD_ENDPOINT=" + n.url + " " + std::string(std::getenv("PWD")) + "/" + kMake, &out), 2);   // no Makefile there
  CHECK(out.find("no makefile found") != std::string::npos);
  char tmpl[] = "/tmp/mkXXXXXX";                                            // outside any workspace
  std::string loose = mkdtemp(tmpl);
  { std::ofstream(loose + "/Makefile") << "# bazel: all build //x:y\n"; }
  CHECK_EQ(run("cd " + loose + " && env FARMD_ENDPOINT=" + n.url + " " + std::string(std::getenv("PWD")) + "/" + kMake, &out), 2);   // no workspace above it
  CHECK(out.find("no Bazel workspace") != std::string::npos);
  rmrf(loose);
  CHECK_EQ(n.count(), size_t(0));
}

TEST(interrupt_cancels_the_job_waits_for_farmd_and_exits_130) {
  Node n;
  Tree t;
  Child c = spawn({"sleepy"}, false, t.pkg, n.url);
  CHECK(c.read_until("SLEEP"));
  kill(c.pid, SIGINT);
  CHECK_EQ(c.finish(), 130);
  CHECK_EQ(n.farm->get(Client{}, n.last_id()).get("state").str(), std::string("cancelled"));
  CHECK(c.seen.find("cancelling") != std::string::npos);
}

TEST(detach_key_leaves_the_job_and_make_attach_rejoins_it_with_or_without_an_id) {
  Node n;
  Tree t;
  Child c = spawn({"sleepy"}, true, t.pkg, n.url);
  CHECK(c.read_until("SLEEP"));
  CHECK_EQ(write(c.master, "\x1d", 1), 1);
  CHECK_EQ(c.finish(), 7);
  std::string id = n.last_id();
  CHECK_EQ(n.farm->get(Client{}, id).get("state").str(), std::string("running"));
  CHECK(c.seen.find("make attach " + id) != std::string::npos);
  close(c.master); close(c.out);
  // no id: the newest make job; a second terminal could do this
  Child d = spawn({"attach"}, false, t.pkg, n.url);
  CHECK(d.read_until("SLEEP"));                                           // the log is replayed from the start
  kill(d.pid, SIGINT);
  CHECK_EQ(d.finish(), 130);
  CHECK_EQ(n.farm->get(Client{}, id).get("state").str(), std::string("cancelled"));
  std::string out;
  int arc = run(t.cmd(n, "attach " + id), &out); if (arc != 2) fprintf(stderr, "rc=%d out=%s\n", arc, out.c_str());
  CHECK_EQ(arc, 2);                    // a finished job replays its log; a cancelled one is a failure to make
  CHECK(out.find("SLEEP") != std::string::npos && out.find("cancelled") != std::string::npos);
  CHECK_EQ(run(t.cmd(n, "attach nosuchid"), &out), 5);
  CHECK_EQ(run("cd " + t.ws + " && env FARMD_ENDPOINT=" + n.url + " " + std::string(std::getenv("PWD")) + "/" + kMake + " attach nosuchid", &out), 5);
}

TEST_MAIN()
