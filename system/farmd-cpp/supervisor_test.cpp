// SPDX-License-Identifier: BSD-2-Clause
// The supervisor's decisions on a fake clock with a fake child (hang simulator, crash loop, config/network/disk triggers, rate limit), and
// once against a real child process.
#include <signal.h>
#include <sys/wait.h>
#include <unistd.h>

#include <fstream>
#include <map>

#include "supervisor.hpp"
#include "testutil.hpp"

using namespace farmd;
using namespace tu;

namespace {
struct FakeEnv : SupervisorEnv {
  double t = 1000;
  pid_t next = 100;
  std::map<pid_t, int> exited;          // pid -> wait status, once it is gone
  std::vector<std::pair<pid_t, int>> signals;
  bool obeys_term = true;               // false: the child is wedged and only SIGKILL ends it
  bool answers = true, mesh = true;
  long long hb = 0, running = 0;
  bool hb_moves = true;
  std::string cfg = "c1", net = "eth0=10.0.0.5";
  double disk = 50;
  bool keep = true, stop = false;
  int spawns = 0;
  bool spawn_fails = false;
  double now() override { return t; }
  void sleep(double s) override { t += s; }
  pid_t spawn() override { if (spawn_fails) return -1; ++spawns; return next++; }
  bool reap(pid_t pid, int* st) override { auto it = exited.find(pid); if (it == exited.end()) return false; *st = it->second; exited.erase(it); return true; }
  void kill_child(pid_t pid, int sig) override {
    signals.push_back({pid, sig});
    if (sig == SIGKILL) exited[pid] = SIGKILL;                  // wait status of a signalled child: the signal number
    else if (sig == SIGTERM && obeys_term) exited[pid] = 0;
  }
  SupervisorHealth probe() override {
    SupervisorHealth h;
    h.answers = answers; h.mesh = mesh && answers; h.running = running;
    if (hb_moves) hb += 5;
    h.hb = hb;
    return h;
  }
  std::string config_stamp() override { return cfg; }
  std::string network_signature() override { return net; }
  double disk_free_pct() override { return disk; }
  bool keeps_tasks() override { return keep; }
  bool stop_requested() override { return stop; }
  void die(pid_t pid, int exit_code) { exited[pid] = exit_code << 8; }   // WIFEXITED with that code
  int count(int sig) const { int n = 0; for (const auto& s : signals) n += s.second == sig; return n; }
};

struct Rig {
  FakeEnv env;
  SupervisorOptions o;
  std::vector<std::string> log;
  std::unique_ptr<Supervisor> sup;
  Rig() { o.probe_interval = 5; o.start_grace = 30; o.hang_after = 60; o.term_grace = 10; o.min_up = 30; o.debounce = 15; }
  void init() { sup.reset(new Supervisor(o, &env, [this](const std::string& m) { log.push_back(m); })); }
  void run(double seconds, double dt = 1) { for (double s = 0; s < seconds; s += dt) { sup->step(); env.sleep(dt); } }
  bool logged(const std::string& part) const { for (const auto& l : log) if (l.find(part) != std::string::npos) return true; return false; }
};
}  // namespace

TEST(starts_the_child_at_once_and_keeps_it_while_it_is_healthy) {
  Rig r; r.init();
  r.run(600);
  CHECK_EQ(r.env.spawns, 1);
  CHECK(r.sup->phase() == Supervisor::Phase::Running);
  CHECK_EQ(r.sup->stats().hangs, 0);
  CHECK_EQ(r.env.signals.size(), 0u);
}

TEST(a_crash_loop_backs_off_and_a_long_run_resets_it) {
  Rig r; r.o.backoff_initial = 1; r.o.backoff_max = 8; r.init();
  r.run(1);
  std::vector<double> gaps;
  for (int i = 0; i < 6; ++i) {
    r.env.die(r.env.next - 1, 1);                 // dies young
    r.sup->step();
    gaps.push_back(r.sup->restart_delay());
    r.run(r.sup->restart_delay() + 1);
  }
  // 1, 2, 4, 8, then capped at 8 (the delay is read right after the death, one step after the child was started)
  CHECK(gaps[0] > 0.5 && gaps[0] <= 1.01);
  CHECK(gaps[1] > 1.5 && gaps[1] <= 2.01);
  CHECK(gaps[2] > 3.5 && gaps[2] <= 4.01);
  CHECK(gaps[3] > 7.5 && gaps[3] <= 8.01);
  CHECK(gaps[5] > 7.5 && gaps[5] <= 8.01);
  CHECK_EQ(r.sup->stats().crashes, 6);
  // a child that ran well past min_up and then died comes back after the initial delay
  r.run(100);
  r.env.die(r.env.next - 1, 1);
  r.sup->step();
  CHECK(r.sup->restart_delay() <= 1.01);
}

TEST(an_update_exit_restarts_at_once_without_counting_a_crash) {
  Rig r; r.o.backoff_initial = 5; r.init();
  r.run(2);
  r.env.die(r.env.next - 1, 75);
  r.sup->step();
  CHECK(r.sup->restart_delay() <= 0.01);
  r.run(2);
  CHECK_EQ(r.env.spawns, 2);
  CHECK_EQ(r.sup->stats().crashes, 0);
}

TEST(a_child_that_cannot_be_started_is_retried_with_backoff) {
  Rig r; r.env.spawn_fails = true; r.init();
  r.run(3);
  CHECK_EQ(r.env.spawns, 0);
  CHECK(r.logged("cannot start"));
  r.env.spawn_fails = false;
  r.run(10);
  CHECK_EQ(r.env.spawns, 1);
}

TEST(a_hung_http_server_gets_sigterm_then_sigkill_and_is_restarted) {
  Rig r; r.env.obeys_term = false; r.init();
  r.run(5);
  r.env.answers = false;                          // the wedge
  r.run(25);                                      // inside start_grace + hang_after: not yet
  CHECK_EQ(r.env.count(SIGTERM), 0);
  r.run(40);
  CHECK_EQ(r.env.count(SIGTERM), 1);
  CHECK_EQ(r.env.count(SIGKILL), 0);              // the grace has not run out
  r.run(12);
  CHECK_EQ(r.env.count(SIGKILL), 1);
  r.env.answers = true;
  r.run(10);
  CHECK_EQ(r.env.spawns, 2);
  CHECK_EQ(r.sup->stats().hangs, 1);
  CHECK(r.logged("hung"));
  CHECK_EQ(r.sup->stats().crashes, 0);            // our restart is not a crash
}

TEST(a_farmd_that_hangs_every_time_is_restarted_with_a_growing_delay) {
  // a stalled disk: every new farmd blocks the same way. Each hang restart waits longer, so there is no restart loop.
  Rig r; r.o.backoff_initial = 2; r.o.backoff_max = 64; r.init();
  r.run(5);
  r.env.answers = false;
  std::vector<double> gaps;
  for (int i = 0; i < 4; ++i) {
    for (int k = 0; k < 400 && r.sup->phase() != Supervisor::Phase::Down; ++k) r.run(1);
    gaps.push_back(r.sup->restart_delay());
    r.run(r.sup->restart_delay() + 1);
  }
  // the delay is read one second after the death: the first hang is back in 1 s, then 4, 8, 16 ...
  CHECK(gaps[0] <= 1.01);
  CHECK(gaps[1] > 2.5 && gaps[1] <= 4.01);
  CHECK(gaps[2] > 6.5 && gaps[2] <= 8.01);
  CHECK(gaps[3] > gaps[2]);
  r.env.answers = true;
  r.run(60);
  r.env.answers = false;
  for (int k = 0; k < 400 && r.sup->phase() != Supervisor::Phase::Down; ++k) r.run(1);
  CHECK(r.sup->restart_delay() <= 1.01);          // it answered once: the count starts over
}

TEST(a_child_that_obeys_sigterm_is_not_killed) {
  Rig r; r.init();
  r.run(5);
  r.env.answers = false;
  r.run(100);
  CHECK_EQ(r.env.count(SIGTERM), 1);
  CHECK_EQ(r.env.count(SIGKILL), 0);
  CHECK(r.env.spawns >= 2);
}

TEST(a_stuck_mesh_heartbeat_with_a_live_http_server_counts_as_a_hang) {
  Rig r; r.init();
  r.run(40);
  CHECK_EQ(r.sup->stats().hangs, 0);
  r.env.hb_moves = false;                         // the heartbeat stops advancing; HTTP still answers
  r.run(90);
  CHECK_EQ(r.sup->stats().hangs, 1);
  CHECK(r.logged("heartbeat"));
}

TEST(no_hang_verdict_while_the_child_is_starting) {
  Rig r; r.init();
  r.env.answers = false;
  r.run(25);                                      // start_grace is 30
  CHECK_EQ(r.env.count(SIGTERM), 0);
}

TEST(a_changed_config_restarts_after_the_debounce_and_a_flapping_one_does_not) {
  Rig r; r.init();
  r.run(10);
  // flapping: changes every 8 s, never stable for 15 s
  for (int i = 0; i < 6; ++i) { r.env.cfg = "flap" + std::to_string(i); r.run(8); }
  CHECK_EQ(r.sup->stats().triggered, 0);
  r.env.cfg = "final";
  r.run(40);
  CHECK_EQ(r.sup->stats().triggered, 1);
  CHECK(r.env.count(SIGTERM) == 1);
  r.run(10);
  CHECK_EQ(r.env.spawns, 2);
  r.run(100);
  CHECK_EQ(r.sup->stats().triggered, 1);          // the new child was started for the new config: no loop
}

TEST(a_network_change_restarts_the_child) {
  Rig r; r.init();
  r.run(20);
  r.env.net = "eth0=10.0.0.77";
  r.run(60);
  CHECK_EQ(r.sup->stats().triggered, 1);
  CHECK(r.logged("addresses were eth0=10.0.0.5 now eth0=10.0.0.77"));
  CHECK_EQ(r.env.spawns, 2);
}

TEST(freed_disk_space_restarts_the_child_only_after_it_had_run_low) {
  Rig r; r.init();
  r.run(20);
  r.env.disk = 6;                                 // between low (3) and ok (8): nothing
  r.run(60);
  CHECK_EQ(r.sup->stats().triggered, 0);
  r.env.disk = 1;                                 // low
  r.run(30);
  CHECK_EQ(r.sup->stats().triggered, 0);
  r.env.disk = 30;                                // storage freed
  r.run(60);
  CHECK_EQ(r.sup->stats().triggered, 1);
  CHECK(r.logged("free space is back"));
  r.run(100);
  CHECK_EQ(r.sup->stats().triggered, 1);
}

TEST(triggered_restarts_are_rate_limited_per_window) {
  Rig r; r.o.max_triggered = 2; r.o.restart_window = 1000; r.init();
  r.run(10);
  for (int i = 0; i < 4; ++i) { r.env.cfg = "v" + std::to_string(i); r.run(80); }
  CHECK_EQ(r.sup->stats().triggered, 2);
  CHECK(r.sup->stats().rate_limited >= 1);
  CHECK_EQ(r.env.spawns, 3);
  r.run(1200);                                    // the window passes: the held-back change goes through
  CHECK_EQ(r.sup->stats().triggered, 3);
}

TEST(a_restart_that_would_kill_tasks_waits_until_they_are_done) {
  Rig r; r.env.keep = false; r.env.running = 2; r.init();
  r.run(10);
  r.env.cfg = "new";
  r.run(120);
  CHECK_EQ(r.sup->stats().triggered, 0);
  CHECK_EQ(r.sup->stats().deferred, 1);           // logged once, not every probe
  CHECK_EQ(r.env.count(SIGTERM), 0);
  r.env.running = 0;
  r.run(30);
  CHECK_EQ(r.sup->stats().triggered, 1);
}

TEST(with_shutdown_tasks_keep_running_tasks_do_not_hold_a_restart_back) {
  Rig r; r.env.keep = true; r.env.running = 5; r.init();
  r.run(10);
  r.env.cfg = "new";
  r.run(40);
  CHECK_EQ(r.sup->stats().triggered, 1);
}

TEST(a_hung_child_is_restarted_even_when_tasks_run_and_shutdown_tasks_is_stop) {
  Rig r; r.env.keep = false; r.env.running = 3; r.init();
  r.run(5);
  r.env.answers = false;
  r.run(120);
  CHECK(r.sup->stats().hangs >= 1);
}

TEST(a_stop_request_ends_the_child_with_sigterm_and_then_the_supervisor) {
  Rig r; r.init();
  r.run(10);
  r.env.stop = true;
  r.run(5);
  CHECK(r.sup->done());
  CHECK_EQ(r.env.count(SIGTERM), 1);
  CHECK_EQ(r.env.spawns, 1);
}

TEST(a_stop_request_kills_a_child_that_ignores_sigterm) {
  Rig r; r.env.obeys_term = false; r.init();
  r.run(10);
  r.env.stop = true;
  r.run(20);
  CHECK(r.sup->done());
  CHECK_EQ(r.env.count(SIGKILL), 1);
}

TEST(a_deadline_fires_unless_it_is_cancelled_first) {
  std::atomic<int> fired{0};
  auto a = arm_deadline(0.2, [&] { ++fired; });
  auto b = arm_deadline(0.2, [&] { fired += 10; });
  *b = true;
  CHECK(wait_for([&] { return fired.load() > 0; }, 3));
  std::this_thread::sleep_for(std::chrono::milliseconds(300));
  CHECK_EQ(fired.load(), 1);                      // a fired, b was cancelled
  (void)a;
}

TEST(options_come_from_the_supervisor_section_of_the_config) {
  Json j; std::string e;
  CHECK(Json::parse("{\"hang_after\":9,\"max_triggered\":7,\"watch_network\":false,\"disk_ok_pct\":12}", &j, &e));
  SupervisorOptions o = SupervisorOptions::from_json(j);
  CHECK_EQ(o.hang_after, 9.0);
  CHECK_EQ(o.max_triggered, 7);
  CHECK(!o.watch_network);
  CHECK(o.watch_config);
  CHECK_EQ(o.disk_ok_pct, 12.0);
  CHECK_EQ(o.term_grace, 20.0);                   // untouched keys keep their defaults
}

// Against a real child: a crash comes back, and a replaced config file restarts it.
TEST(the_system_environment_restarts_a_real_child_that_dies_and_when_the_config_is_replaced) {
  TmpDir td;
  std::string cfg = td.path + "/farmd.json";
  { std::ofstream f(cfg); f << "{\"state_dir\":\"" << td.path << "\"}"; }
  Json j; std::string e;
  CHECK(Json::parse("{\"state_dir\":\"" + td.path + "\"}", &j, &e));
  auto env = make_system_env(cfg, j, {"/bin/sh", "-c", "echo $$ >> " + td.path + "/pids; exec sleep 30"});
  SupervisorOptions o; o.probe_interval = 0.1; o.debounce = 0.3; o.term_grace = 2; o.backoff_initial = 0.05; o.min_up = 0.01; o.watch_network = false; o.watch_disk = false;
  std::vector<std::string> log;
  Supervisor sup(o, env.get(), [&](const std::string& m) { log.push_back(m); });
  auto pids = [&] { std::ifstream f(td.path + "/pids"); int n = 0; std::string l; while (std::getline(f, l)) ++n; return n; };
  auto drive = [&](double secs, const std::function<bool()>& until) { double end = env->now() + secs; while (env->now() < end && !until()) { sup.step(); env->sleep(0.05); } };
  drive(5, [&] { return pids() >= 1; });
  CHECK_EQ(pids(), 1);
  pid_t first = sup.child();
  kill(first, SIGKILL);                                         // a crash
  drive(5, [&] { return pids() >= 2; });
  CHECK_EQ(pids(), 2);
  CHECK(sup.child() != first);
  CHECK(sup.stats().crashes >= 1);
  { std::ofstream f(cfg); f << "{\"state_dir\":\"" << td.path << "\",\"node\":\"changed\"}"; }   // the config is replaced
  drive(8, [&] { return pids() >= 3; });
  CHECK_EQ(pids(), 3);
  CHECK_EQ(sup.stats().triggered, 1);
  pid_t last = sup.child();
  kill(last, SIGTERM);                                          // clean up: ask it to stop, then stop supervising
  waitpid(last, nullptr, 0);
  CHECK(true);
}

TEST_MAIN()
