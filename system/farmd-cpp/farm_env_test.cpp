// SPDX-License-Identifier: BSD-2-Clause
// The real Env of the farm drivers: processes (stdin, stderr, timeout), a real farmd node over loopback for room, submit, task state and log, and a
// real git repository synced to a "worker" whose ssh invocation is a shell that evals the command line (it runs the script on this host).
#include <unistd.h>

#include <memory>

#include "api.hpp"
#include "auth.hpp"
#include "farm_driver.hpp"
#include "http.hpp"
#include "testutil.hpp"

using namespace tu;
using namespace farmd::drv;

namespace {
struct Node {
  TmpDir td;
  Auth auth{"", ""};
  std::unique_ptr<Farm> farm;
  std::unique_ptr<HttpServer> srv;
  std::string url;
  Node() {
    farm.reset(new Farm(make_cfg(td.path + "/s")));
    farm->set_auth_open(true);
    farm->start_loop();
    srv.reset(new HttpServer([this](const Request& rq) { return handle_request(*farm, auth, rq); }));
    std::string err;
    srv->listen_tcp("127.0.0.1:0", &err);
    srv->start();
    url = "http://127.0.0.1:" + std::to_string(srv->port());
  }
  ~Node() { srv->stop(); farm->shutdown(); }
};
}  // namespace

TEST(exec_capture_feeds_stdin_reads_both_streams_and_times_out) {
  std::string big(3 << 20, 'x');   // larger than a pipe buffer: stdin and stdout must be pumped together
  ExecResult r = exec_capture({"cat"}, &big);
  CHECK_EQ(r.rc, 0);
  CHECK(r.out == big);
  ExecResult e = exec_capture({"sh", "-c", "echo out; echo err >&2; exit 3"});
  CHECK_EQ(e.rc, 3);
  CHECK_EQ(e.out, std::string("out\n"));
  CHECK_EQ(e.err, std::string("err\n"));
  ExecResult t = exec_capture({"sleep", "5"}, nullptr, 1);
  CHECK(t.timed_out);
  CHECK_EQ(exec_capture({"/nonexistent/program"}).rc, 127);
  CHECK_EQ(sh_quote("a b'c"), std::string("'a b'\"'\"'c'"));
  CHECK_EQ(sh_quote("plain/path-1"), std::string("plain/path-1"));
}

TEST(the_real_env_asks_room_submits_reads_state_and_log_of_a_farmd) {
  Node node;
  auto env = make_real_env(".");
  Worker w;
  w.name = "n"; w.abi = "amd64"; w.farmd = node.url;
  CHECK(env->room(w) > 0);
  Submitted s = env->submit(w, "k1", 60, "fanout", "1", "echo hello-from-chunk");
  CHECK(s.kind == Sub::Ok);
  Submitted again = env->submit(w, "k1", 60, "fanout", "1", "echo hello-from-chunk");   // the key makes a repeated submit the same task
  CHECK_EQ(again.id, s.id);
  TaskInfo ti;
  CHECK(wait_for([&] { ti = env->task(w, s.id); return ti.answered && ti.state == "succeeded"; }, 20));
  CHECK(env->task_log(w, s.id).find("hello-from-chunk") != std::string::npos);
  Worker gone = w;
  gone.farmd = "http://127.0.0.1:1";
  CHECK_EQ(env->room(gone), -1);
  CHECK(env->submit(gone, "k2", 60, "fanout", "1", "true").kind == Sub::Away);
  CHECK(!env->task(gone, s.id).answered);
}

TEST(a_real_git_tree_is_synced_by_archive_then_by_diff_and_then_found_present) {
  TmpDir td;
  std::string repo = td.path + "/repo", farm = td.path + "/farm";
  auto sh = [&](const std::string& cmd) { return exec_capture({"sh", "-c", cmd}); };
  CHECK_EQ(sh("mkdir -p " + repo + " " + farm + " && cd " + repo + " && git init -q . && git config user.email t@example.invalid && git config user.name t && "
              "echo one > a.txt && echo keep > b.txt && git add . && git commit -q -m one").rc, 0);
  auto env = make_real_env(repo);
  FarmConfig c;
  c.workdir = farm;
  c.out_root = td.path + "/out";
  Worker w;
  // a stand-in for ssh: it runs the remote command line on this host
  w.name = "w"; w.abi = "amd64"; w.ssh = {"sh", "-c", "eval \"$1\"", "ssh"}; w.workdir = farm; w.out_root = c.out_root;
  c.workers.push_back(w);
  std::string first = resolve_commit(*env, "HEAD");
  CHECK_EQ(first.size(), 40u);
  CHECK_EQ(sync_one(*env, c, w, first).str(), std::string("synced"));   // the first time: the whole tree by git archive over the ssh path
  CHECK_EQ(slurp(farm + "/" + first.substr(0, 12) + "/a.txt"), std::string("one\n"));
  CHECK_EQ(access((farm + "/" + first.substr(0, 12) + "/.synced").c_str(), F_OK), 0);
  CHECK_EQ(sync_one(*env, c, w, first).str(), std::string("present"));
  CHECK_EQ(sh("cd " + repo + " && echo two > a.txt && echo new > c.txt && git add . && git commit -q -m two").rc, 0);
  std::string second = resolve_commit(*env, "HEAD");
  Json r = sync_one(*env, c, w, second);   // the second time: a copy of the first tree plus the diff
  CHECK(r.str().find("incremental from " + first.substr(0, 12)) == 0);
  CHECK_EQ(slurp(farm + "/" + second.substr(0, 12) + "/a.txt"), std::string("two\n"));
  CHECK_EQ(slurp(farm + "/" + second.substr(0, 12) + "/c.txt"), std::string("new\n"));
  CHECK_EQ(slurp(farm + "/" + second.substr(0, 12) + "/b.txt"), std::string("keep\n"));
  bool bad = false;
  try { resolve_commit(*env, "no-such-ref"); } catch (const std::runtime_error&) { bad = true; }
  CHECK(bad);
}

TEST_MAIN()
