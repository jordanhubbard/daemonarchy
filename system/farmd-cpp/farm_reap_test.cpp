// SPDX-License-Identifier: BSD-2-Clause
// Cancelled chunks and orphaned Bazel servers: what is stopped on a worker and what never is; the memory-aware slot limit.
#include "farm_fake_env.hpp"
#include "farm_gc.hpp"
#include "farm_reap.hpp"

using namespace tu;
namespace reap = farmd::drv::reap;
namespace gc = farmd::drv::gc;

namespace {
const std::string kCommit(40, 'c');
const std::string kHome = "/home/u";
const std::string kRoot = kHome + "/bz/farm-out";

std::string ps_line(long pid, long ppid, const std::string& args) { return std::to_string(pid) + " " + std::to_string(ppid) + " " + args + "\n"; }
std::string server(long pid, const std::string& base) {
  return ps_line(pid, 1, "/usr/bin/java -Xmx3g -jar " + kHome + "/bz/install/A-server.jar --output_user_root=" + kRoot + "/" + base + " --output_base=" + kRoot + "/" + base + "/abc");
}

struct Rig {
  FakeEnv env;
  FarmConfig cfg;
  std::string ps;                       // the worker's process list
  std::string killed_term, killed_kill; // the kill commands sent
  std::vector<std::string> scripts;
  int shutdowns = 0;
  std::string other_task_args;          // a running task other than the one being cleaned up
  bool farmd_up = true, include_mine = true;
  int ps_calls = 0;
  std::string ps_after_term;            // the list the worker shows after TERM (default: everything is gone)
  Rig() {
    cfg = make_config({{"w1", "amd64"}});
    cfg.workers[0].out_root = "~/bz/farm-out";
    env.rsh_fn = [this](const Worker&, const std::string& s, const std::string*) {
      ExecResult r; r.rc = 0;
      { std::lock_guard<std::mutex> l(env.mu); scripts.push_back(s); }
      if (s.find("ps -axww") != std::string::npos) { r.out = "HOME " + kHome + "\n" + (killed_term.empty() ? ps : ps_after_term); }
      else if (s.find("kill -TERM") != std::string::npos) killed_term = s;
      else if (s.find("kill -KILL") != std::string::npos) killed_kill = s;
      else if (s.find(" shutdown ") != std::string::npos) shutdowns++;
      return r;
    };
    env.farmd_fn = [this](const Worker&, const std::string&, const std::string& path, const std::string&) {
      FarmdReply r; r.answered = farmd_up; r.status = 200;
      std::string mine = include_mine ? "{\"id\":\"mine\",\"args\":[\"cd x && bazel --output_user_root=$HOME/bz/farm-out/rb1 build //a:a\"]}" : "";
      std::string other = other_task_args.empty() ? "" : "{\"id\":\"other\",\"args\":[\"" + other_task_args + "\"]}";
      r.body = path.find("state=running") != std::string::npos ? "{\"tasks\":[" + mine + (!mine.empty() && !other.empty() ? "," : "") + other + "]}" : "{\"tasks\":[]}";
      return r;
    };
  }
};
}  // namespace

TEST(the_processes_of_a_base_are_its_server_its_client_its_sandboxed_compilers_and_their_children_and_no_other_base) {
  std::string text = server(100, "rb1") + ps_line(101, 100, "/bin/cc1plus -o x.o") + ps_line(102, 101, "as x.s") + ps_line(110, 1, "/bin/clang -I" + kRoot + "/rb1/abc/sandbox/1/execroot/_main/x.c") +
                     server(200, "rb10") + ps_line(300, 1, "sshd: u") + ps_line(301, 1, "bazel --output_user_root=" + kRoot + "/rb1 build //a:a");
  auto procs = reap::parse_ps(text);
  auto mine = reap::processes_of_base(procs, kRoot + "/rb1");
  CHECK((mine == std::set<long>{100, 101, 102, 110, 301}));            // not rb10 (a longer name), not sshd
  auto sv = reap::servers(procs);
  CHECK_EQ(sv.size(), size_t(2));
  CHECK_EQ(sv[0].root, kRoot + "/rb1");
  CHECK(reap::has_task_wrapper(reap::parse_ps(ps_line(5, 1, "sh -c cd t && bazel --output_user_root=$HOME/bz/farm-out/rb1 build x")), "rb1", {}));
  CHECK(!reap::has_task_wrapper(reap::parse_ps(ps_line(5, 1, "sh -c cd t && bazel --output_user_root=$HOME/bz/farm-out/rb10 build x")), "rb1", {}));
}

TEST(a_cancelled_chunks_server_is_shut_down_then_terminated_then_killed_over_ssh) {
  Rig g;
  g.ps = server(100, "rb1") + ps_line(101, 100, "/bin/cc1plus x.c") + ps_line(300, 1, "sshd: u");
  g.ps_after_term = ps_line(101, 1, "/bin/cc1plus x.c");                // the compiler ignored TERM
  reap::Outcome o = reap::reap_base(g.env, g.cfg, g.cfg.workers[0], "rb1", "mine");
  CHECK(!o.skipped);
  CHECK_EQ(g.shutdowns, 1);                                              // `bazel shutdown` first
  CHECK(g.killed_term.find("kill -TERM 100 101") != std::string::npos);
  CHECK(g.killed_term.find("300") == std::string::npos);                 // never an unrelated process
  CHECK(g.killed_kill.find("kill -KILL 101") != std::string::npos);      // what survived TERM
  CHECK(g.env.farmd_calls.size() >= 1);                                  // farmd was asked who else uses the base; the work itself went over ssh
}

TEST(a_base_another_task_builds_in_or_a_protected_base_is_left_alone) {
  Rig g;
  g.ps = server(100, "rb1");
  g.other_task_args = "cd y && bazel --output_user_root=$HOME/bz/farm-out/rb1 build //b:b";
  reap::Outcome o = reap::reap_base(g.env, g.cfg, g.cfg.workers[0], "rb1", "mine");
  CHECK(o.skipped && g.killed_term.empty() && g.shutdowns == 0);        // another task's: its server stays
  Rig p;
  p.ps = server(100, "chromium-x") + server(101, "farmd-build");
  CHECK(reap::reap_base(p.env, p.cfg, p.cfg.workers[0], "chromium-x", "mine").skipped);
  CHECK(reap::reap_base(p.env, p.cfg, p.cfg.workers[0], "farmd-build", "mine").skipped);
  CHECK(p.killed_term.empty());
  Rig w;   // farmd does not answer: a live task's shell on the process list stands in
  w.farmd_up = false;
  w.ps = server(100, "rb1") + ps_line(50, 1, "sh -c cd y && bazel --output_user_root=$HOME/bz/farm-out/rb1 build //b:b");
  CHECK(reap::reap_base(w.env, w.cfg, w.cfg.workers[0], "rb1", "mine").skipped);
  Rig n;   // and with no such shell the base is cleaned although farmd is down
  n.farmd_up = false;
  n.ps = server(100, "rb1");
  CHECK(!reap::reap_base(n.env, n.cfg, n.cfg.workers[0], "rb1", "mine").skipped && !n.killed_term.empty());
}

TEST(a_stopped_run_cleans_up_after_every_chunk_it_cancelled) {
  Rig g;
  g.cfg.workers[0].mem_gib = 12;
  g.ps = server(100, "rel-amd64-0") + server(101, "rel-amd64-1");
  g.env.state_fn = [&](const Worker&, const std::string&) { TaskInfo t; t.answered = true; t.state = "running"; return t; };
  g.env.submit_fn = [&](const Worker&, const std::string&) { static int n = 0; Submitted s; s.kind = Sub::Ok; s.id = "t" + std::to_string(++n); return s; };
  g.env.farmd_fn = [&](const Worker&, const std::string&, const std::string&, const std::string&) { FarmdReply r; r.answered = true; r.status = 200; r.body = "{\"tasks\":[]}"; return r; };
  int polls = 0;
  fanout::Hooks h; h.base_prefix = "rel"; h.disk_limit = 0;
  h.stop = [&] { return ++polls > 2; };                                   // Ctrl-C after the chunks were placed
  std::map<std::string, std::vector<std::string>> t = {{"amd64", {"//a:a", "//b:b"}}};
  auto r = fanout::run_abis(g.env, g.cfg, make_profile(), kCommit, t, 1, 2, "rb", 0, 0, &h);
  CHECK_EQ(g.env.cancelled.size(), size_t(2));
  CHECK(g.shutdowns == 2);                                                // each cancelled chunk's base: `bazel shutdown`
  CHECK(g.killed_term.find("kill -TERM") != std::string::npos);
  (void)r;
}

TEST(gc_stops_orphaned_servers_that_no_task_names_and_that_have_been_idle_and_nothing_else) {
  Rig g;
  g.include_mine = false;
  g.cfg.workers[0].out_root = "~/bz/farm-out";
  g.ps = server(100, "rb1") + ps_line(101, 100, "/bin/cc1plus x.c") + server(200, "rb2") + server(300, "rb3") + server(400, "chromium-a");
  g.other_task_args = "cd y && bazel --output_user_root=$HOME/bz/farm-out/rb3 build //b:b";   // rb3 is in use
  auto base = g.env.rsh_fn;
  g.env.rsh_fn = [&](const Worker& w, const std::string& s, const std::string* in) {
    if (s.find("command.log") != std::string::npos) {                                              // idle: rb1 for 2 h, rb2 for 5 minutes
      ExecResult r; r.rc = 0;
      bool rb2 = s.find("/rb2") != std::string::npos;
      r.out = std::to_string(rb2 ? 1800000000 - 300 : 1800000000 - 7200) + "\n1800000000\n";
      return r;
    }
    if (s.find("NOW $(date") != std::string::npos) { ExecResult r; r.rc = 0; r.out = "NOW 1800000000\\nDF /dev/x 2000000 1000000 1000000 50% /\\n"; return r; }
    return base(w, s, in);
  };
  gc::Options o; o.trees = false;
  gc::Result r = gc::gc_worker(g.env, g.cfg, g.cfg.workers[0], o);
  CHECK(r.error.empty());
  CHECK_EQ(r.reaped.size(), size_t(1));                                    // rb1 only: rb2 is recent, rb3 is named by a task, chromium* is protected
  CHECK(r.reaped[0].find("rb1") == 0);
  CHECK(g.killed_term.find("kill -TERM 100 101") != std::string::npos && g.killed_term.find("200") == std::string::npos && g.killed_term.find("300") == std::string::npos);
  g.killed_term.clear();
  o.dry_run = true;
  gc::Result rd = gc::gc_worker(g.env, g.cfg, g.cfg.workers[0], o);
  CHECK(rd.reaped.size() == 1 && g.killed_term.empty());
  CHECK(gc::summary_line(rd).find("to stop") != std::string::npos);
}

TEST(the_slot_limit_follows_measured_memory_and_fanout_slots) {
  Worker w; w.name = "m"; w.abi = "amd64"; w.mem_gib = 16;
  CHECK_EQ(fanout::slot_limit(w, -1), 2LL);               // unknown utilization: one server per 6 GiB
  CHECK_EQ(fanout::slot_limit(w, 0.2), 4LL);              // measured: one per 4 GiB as a cap
  w.fanout_slots = 3;
  CHECK_EQ(fanout::slot_limit(w, 0.2), 3LL);              // the operator's number wins
}

TEST(placement_follows_the_workers_room_not_its_memory_utilization) {
  FarmConfig c = make_config({{"a1", "amd64"}, {"a2", "amd64"}});
  c.workers[0].mem_gib = 16; c.workers[1].mem_gib = 16;
  FakeEnv env;
  env.mem["a1"] = 0.80;                                    // 3.2 GiB free: no server fits
  env.mem["a2"] = 0.10;                                    // 14.4 GiB free: two at once
  env.room_fn["a1"] = [] { return 8; }; env.room_fn["a2"] = [] { return 8; };
  env.state_fn = [&](const Worker&, const std::string&) { TaskInfo t; t.answered = true; t.state = "running"; return t; };
  fanout::Hooks h; h.disk_limit = 0;
  int rounds = 0;
  h.stop = [&] { return ++rounds > 2; };
  std::map<std::string, std::vector<std::string>> t = {{"amd64", {"//a:a", "//b:b", "//c:c", "//d:d", "//e:e", "//f:f"}}};
  fanout::run_abis(env, c, make_profile(), kCommit, t, 1, 2, "fo", 0, 0, &h);
  int on1 = 0, on2 = 0;
  for (const auto& s : env.submitted) (s.first == "a1" ? on1 : on2)++;
  CHECK(on1 >= 2 && on2 >= 2);                             // both are topped up from their room; the memory of a worker is its farmd's business
}

TEST_MAIN()
