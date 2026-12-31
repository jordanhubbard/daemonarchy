// SPDX-License-Identifier: BSD-2-Clause
// The self-resuming driver: a crash is restarted with --resume and a result is not, the restarts are bounded with a backoff, Ctrl-C and SIGTERM
// are passed on and end the run, and the run directory and the child's arguments are what resuming needs.
#include <signal.h>
#include <unistd.h>

#include <fstream>
#include <thread>

#include "build_supervisor.hpp"
#include "testutil.hpp"

using namespace tu;
using namespace farmd::drv::release;

namespace {
int lines(const std::string& path) {
  std::ifstream f(path);
  std::string l;
  int n = 0;
  while (std::getline(f, l)) n++;
  return n;
}
SuperviseOptions quiet(std::vector<double>* delays) {
  SuperviseOptions o;
  o.sleep = [delays](double s) { if (delays) delays->push_back(s); };
  o.log = [](const std::string&) {};
  return o;
}
ArgvFn sh(const std::string& script) { return [script]() { return std::vector<std::string>{"/bin/sh", "-c", script}; }; }
}  // namespace

TEST(exits_are_told_apart_into_results_and_crashes) {
  CHECK(classify_exit(0) == End::Done);
  for (int rc : {1, 2, 3}) CHECK(classify_exit(rc) == End::Result);   // blockers failed, usage, advisory failures
  CHECK(classify_exit(130) == End::Interrupted);
  CHECK(classify_exit(143) == End::Interrupted);
  CHECK(classify_exit(137) == End::Crashed);       // SIGKILL: the OOM killer
  CHECK(classify_exit(139) == End::Crashed);       // SIGSEGV
  CHECK(classify_exit(134) == End::Crashed);       // abort
  CHECK(classify_exit(127) == End::Crashed);       // could not be started
  CHECK(classify_exit(42) == End::Crashed);        // a status the driver never returns
}

TEST(a_crashed_driver_is_started_again_and_the_second_run_finishes) {
  TmpDir td;
  const std::string m = td.path + "/runs";
  std::vector<double> delays;
  // the first run records itself and kills itself; the second records itself and succeeds
  int rc = supervise(sh("echo run >> " + m + "; [ $(wc -l < " + m + ") -ge 2 ] && exit 0; kill -9 $$"), quiet(&delays));
  CHECK_EQ(rc, 0);
  CHECK_EQ(lines(m), 2);
  CHECK_EQ(delays.size(), 1u);
  CHECK_EQ(delays[0], 5.0);
}

TEST(a_result_is_never_restarted) {
  for (int want : {1, 3, 2}) {
    TmpDir td;
    const std::string m = td.path + "/runs";
    int rc = supervise(sh("echo run >> " + m + "; exit " + std::to_string(want)), quiet(nullptr));
    CHECK_EQ(rc, want);
    CHECK_EQ(lines(m), 1);
  }
}

TEST(restarts_are_bounded_and_back_off) {
  TmpDir td;
  const std::string m = td.path + "/runs";
  std::vector<double> delays;
  SuperviseOptions o = quiet(&delays);
  o.max_restarts = 3; o.backoff = 5; o.backoff_max = 12;
  int rc = supervise(sh("echo run >> " + m + "; kill -9 $$"), o);
  CHECK_EQ(rc, kGaveUp);
  CHECK_EQ(lines(m), 4);                           // the first run and three restarts
  CHECK_EQ(delays.size(), 3u);
  CHECK_EQ(delays[0], 5.0); CHECK_EQ(delays[1], 10.0); CHECK_EQ(delays[2], 12.0);   // doubling, capped
}

TEST(a_run_that_lasted_a_long_time_starts_the_count_again) {
  TmpDir td;
  const std::string m = td.path + "/runs";
  double clock = 0;
  SuperviseOptions o = quiet(nullptr);
  o.max_restarts = 1; o.window = 100;
  o.now = [&]() { double t = clock; clock += 1000; return t; };   // every run "lasts" 1000 s: longer than the window
  int rc = supervise(sh("echo run >> " + m + "; [ $(wc -l < " + m + ") -ge 4 ] && exit 0; kill -9 $$"), o);
  CHECK_EQ(rc, 0);                                 // four runs although only one restart is allowed in a window
  CHECK_EQ(lines(m), 4);
}

TEST(sigterm_is_passed_to_the_driver_and_ends_the_run_without_a_restart) {
  TmpDir td;
  const std::string up = td.path + "/up", runs = td.path + "/runs";
  std::thread killer([&] {
    for (int i = 0; i < 200 && lines(up) == 0; i++) usleep(50000);   // the child is running
    kill(getpid(), SIGTERM);
  });
  int rc = supervise(sh("echo run >> " + runs + "; echo up >> " + up + "; sleep 30"), quiet(nullptr));
  killer.join();
  CHECK_EQ(rc, 143);                               // the child died of the SIGTERM it was sent
  CHECK_EQ(lines(runs), 1);                        // and was not started again
}

TEST(the_run_directory_comes_from_report_then_resume_and_must_be_a_directory) {
  TmpDir td;
  std::string err;
  CHECK_EQ(run_dir_of({"--report", td.path}, "release", 1, &err), td.path);
  CHECK_EQ(run_dir_of({"--resume=" + td.path}, "release", 1, &err), td.path);
  CHECK_EQ(run_dir_of({"--report", td.path + "/new/"}, "release", 1, &err), td.path + "/new");   // a trailing slash makes it
  CHECK(run_dir_of({"--report", td.path + "/no-such-dir"}, "release", 1, &err).empty());
  CHECK(err.find("run directory") != std::string::npos);
  setenv("HOME", td.path.c_str(), 1);
  std::string d = run_dir_of({"--manifest", "base"}, "world", 1234, &err);   // none given: a new one
  CHECK_EQ(d, td.path + "/.local/state/farmctl/runs/world-1234");
}

TEST(the_child_gets_report_the_first_time_and_resume_once_the_ledger_has_content) {
  TmpDir td;
  std::vector<std::string> in = {"--supervise", "--manifest", "base", "--max-restarts=4", "--report", "/old", "--resume", "/older", "--abis", "amd64"};
  std::vector<std::string> first = child_args(in, td.path);
  CHECK_EQ(first, (std::vector<std::string>{"--manifest", "base", "--abis", "amd64", "--report", td.path}));
  { std::ofstream l(td.path + "/release.ledger.jsonl"); }                       // an empty ledger: the run died before it recorded anything
  CHECK_EQ(child_args(in, td.path).back(), td.path);
  CHECK_EQ(child_args(in, td.path)[child_args(in, td.path).size() - 2], std::string("--report"));
  { std::ofstream l(td.path + "/release.ledger.jsonl"); l << "{\"ev\":\"x\"}\n"; }
  std::vector<std::string> again = child_args(in, td.path);
  CHECK_EQ(again, (std::vector<std::string>{"--manifest", "base", "--abis", "amd64", "--resume", td.path}));
}

TEST_MAIN()
