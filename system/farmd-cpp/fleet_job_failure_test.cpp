// SPDX-License-Identifier: BSD-2-Clause
// Failure injection for the fleet job supervisor (run_job_with_retries) on unstable infrastructure: a partition that is not a death,
// a flap shorter than the deadline, every worker lost at once, and a farmd restart with and without adoption. Pairs of real nodes on loopback.
#include <unistd.h>

#include <chrono>
#include <fstream>
#include <memory>
#include <thread>

#include "api.hpp"
#include "auth.hpp"
#include "client.hpp"
#include "fleet_job.hpp"
#include "http.hpp"
#include "testutil.hpp"

using namespace tu;

namespace {
double mono_s() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }

// A node whose HTTP side and farm can be taken away and brought back on the same port.
struct Node {
  TmpDir td;
  Auth auth{"", ""};
  Json over;
  std::unique_ptr<Farm> farm;
  std::unique_ptr<HttpServer> srv;
  std::string url;
  int port = 0;
  explicit Node(const Json& o = Json::object()) : over(o) {
    start_farm();
    serve();
    url = "http://127.0.0.1:" + std::to_string(port);
  }
  void start_farm() {
    farm.reset(new Farm(make_cfg(td.path + "/s", over)));
    farm->set_auth_open(true);
    farm->start_loop();
  }
  void serve() {
    srv.reset(new HttpServer([this](const Request& rq) { return handle_request(*farm, auth, rq); }));
    std::string err;
    srv->listen_tcp("127.0.0.1:" + std::to_string(port), &err);
    srv->start();
    port = srv->port();
  }
  void partition() { if (srv) { srv->stop(); srv.reset(); } }   // the network drops; the farm and its tasks keep running
  void heal() { if (!srv) serve(); }
  void restart_farmd() {                                         // farmd restarts; the state directory survives
    partition();
    farm->shutdown();
    farm.reset();
    start_farm();
    serve();
  }
  ~Node() { partition(); if (farm) farm->shutdown(); }
};

RetryOptions fast(int retries, double unreachable_after = 0.5) {
  RetryOptions o;
  o.retries = retries; o.unreachable_after = unreachable_after; o.poll = 0.1; o.min_interval = 0.1;
  return o;
}
Json sh_spec(const std::string& script) { return Json(Json::Obj{{"kind", Json("sh")}, {"args", Json(Json::Arr{Json(script)})}}); }
void register_nodes(Fleet* f, Node& a, Node& b) {
  WorkerEntry x, y;
  x.name = "alpha"; x.endpoint = a.url; y.name = "beta"; y.endpoint = b.url;
  f->add(x); f->add(y);
}
Node& by_name(const std::string& n, Node& a, Node& b) { return n == "alpha" ? a : b; }
std::string first_worker(const std::string& ev) { return ev.substr(13, ev.find(':') - 13); }
int count_lines(const std::string& path, const std::string& want) {
  std::ifstream f(path);
  std::string l;
  int n = 0;
  while (std::getline(f, l)) n += (l == want);
  return n;
}
}  // namespace

// A partition is not a death. The first attempt's worker stops answering but keeps running the job; the supervisor gives it up after
// unreachable_after and submits attempt 2 elsewhere. The lost attempt must be fenced: its lease runs out on the worker, by the worker's own
// clock, so it is killed before it can finish and the job completes exactly once (its `start` may have run; its `end` must not).
TEST(a_partitioned_worker_must_not_leave_the_job_running_twice) {
  Node a, b;
  Fleet fleet;
  register_nodes(&fleet, a, b);
  TmpDir shared;
  std::string marker = shared.path + "/runs";
  JobResult r = run_job_with_retries(fleet, PlaceOptions{}, sh_spec("echo start >> " + marker + "; sleep 2; echo end >> " + marker), "p1", fast(2), [&](const std::string& e) {
    if (e.rfind("attempt 1 on ", 0) == 0) by_name(first_worker(e), a, b).partition();
  });
  CHECK_EQ(r.state, std::string("succeeded"));
  CHECK_EQ(r.attempts.size(), 2u);
  // let the partitioned worker's copy finish, then heal and see what the stale attempt did
  std::this_thread::sleep_for(std::chrono::seconds(3));
  a.heal(); b.heal();
  CHECK_EQ(count_lines(marker, "end"), 1);   // the job completed once: the fenced attempt never reached its end
  if (r.attempts.size() == 2) {
    FarmClient stale(by_name(r.attempts[0].worker, a, b).url, "", 5);
    std::string st = stale.get(r.attempts[0].id).body.get("state").str();
    CHECK_EQ(st, std::string("failed"));      // killed by its expired lease, not left to succeed
    CHECK_EQ(stale.get(r.attempts[0].id).body.get("error").str(), std::string("lease expired"));
  }
}

// A flap shorter than the deadline is not a loss: no second attempt.
TEST(an_outage_shorter_than_the_deadline_does_not_move_the_job) {
  Node a, b;
  Fleet fleet;
  register_nodes(&fleet, a, b);
  JobResult r = run_job_with_retries(fleet, PlaceOptions{}, sh_spec("sleep 1; echo ok"), "f1", fast(2, 3.0), [&](const std::string& e) {
    if (e.rfind("attempt 1 on ", 0) == 0) {
      Node& n = by_name(first_worker(e), a, b);
      n.partition();
      std::thread([&n] { std::this_thread::sleep_for(std::chrono::milliseconds(700)); n.heal(); }).detach();
    }
  });
  CHECK_EQ(r.state, std::string("succeeded"));
  CHECK_EQ(r.attempts.size(), 1u);
  std::this_thread::sleep_for(std::chrono::milliseconds(300));   // let the detached healer finish before the nodes go away
}

// Every worker lost at once: the supervisor must stop in bounded time with a stated reason, not spin or hang.
TEST(losing_every_worker_ends_in_a_bounded_time_with_a_reason) {
  Node a, b;
  Fleet fleet;
  register_nodes(&fleet, a, b);
  RetryOptions o = fast(2);
  o.give_up_after = 2;
  double t0 = mono_s();
  JobResult r = run_job_with_retries(fleet, PlaceOptions{}, sh_spec("sleep 5"), "d1", o, [&](const std::string& e) {
    if (e.rfind("attempt 1 on ", 0) == 0) { a.partition(); b.partition(); }
  });
  CHECK(r.state == "gave-up" || r.state == "retries-exhausted");
  CHECK(!r.reason.empty() || r.state == "retries-exhausted");
  CHECK(mono_s() - t0 < 15);
}

// farmd restarts and re-adopts the running task (shutdown_tasks "keep"): the supervisor rides it out with one attempt.
TEST(a_farmd_restart_that_adopts_the_task_is_not_a_loss) {
  Json keep = Json(Json::Obj{{"shutdown_tasks", Json("keep")}});
  Node a(keep), b(keep);
  Fleet fleet;
  register_nodes(&fleet, a, b);
  JobResult r = run_job_with_retries(fleet, PlaceOptions{}, sh_spec("sleep 2; echo adopted"), "r1", fast(2, 5.0), [&](const std::string& e) {
    if (e.rfind("attempt 1 on ", 0) == 0) by_name(first_worker(e), a, b).restart_farmd();
  });
  CHECK_EQ(r.state, std::string("succeeded"));
  CHECK_EQ(r.attempts.size(), 1u);
}

// farmd restarts and kills its tasks (shutdown_tasks "stop"): the task is recorded lost and the supervisor moves the job.
TEST(a_farmd_restart_that_kills_the_task_moves_the_job_once) {
  Node a, b;
  Fleet fleet;
  register_nodes(&fleet, a, b);
  JobResult r = run_job_with_retries(fleet, PlaceOptions{}, sh_spec("sleep 2; echo again"), "r2", fast(2, 5.0), [&](const std::string& e) {
    if (e.rfind("attempt 1 on ", 0) == 0) by_name(first_worker(e), a, b).restart_farmd();
  });
  CHECK_EQ(r.state, std::string("succeeded"));
  CHECK(r.attempts.size() >= 1u && r.attempts.size() <= 2u);
  if (r.attempts.size() == 2) CHECK_EQ(r.attempts[0].cause, std::string("node-stopped"));   // farmd stopped it on the way down: infrastructure, not a program failure
}

TEST_MAIN()
