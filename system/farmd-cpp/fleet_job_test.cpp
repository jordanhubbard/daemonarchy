// SPDX-License-Identifier: BSD-2-Clause
// A job survives the loss of its worker: the fleet controller submits it again on an eligible worker (a pair of real nodes on loopback,
// one of them disappearing), records the attempts and causes, and never retries a cancelled or a failed job.
#include <unistd.h>

#include <atomic>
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
struct Node {
  TmpDir td;
  Auth auth{"", ""};
  std::unique_ptr<Farm> farm;
  std::unique_ptr<HttpServer> srv;
  std::string url;
  bool up = true;
  explicit Node(long long max_mem = 0) {
    Config cfg = make_cfg(td.path + "/s");
    if (max_mem > 0) cfg.max.mem_bytes = max_mem;      // this worker's own ceiling for one task's memory
    start(cfg);
  }
  // The same node again with another configuration.
  void restart(Config cfg) {
    vanish(); farm->shutdown(); srv.reset(); farm.reset();
    cfg.state_dir = td.path + "/s2";
    start(cfg);
  }
  void start(const Config& cfg) {
    up = true;
    farm.reset(new Farm(cfg));
    farm->set_auth_open(true);
    farm->start_loop();
    srv.reset(new HttpServer([this](const Request& rq) { return handle_request(*farm, auth, rq); }));
    std::string err;
    srv->listen_tcp("127.0.0.1:0", &err);
    srv->start();
    url = "http://127.0.0.1:" + std::to_string(srv->port());
  }
  void vanish() { if (up) { srv->stop(); up = false; } }       // the worker disappears: nothing answers any more
  ~Node() { vanish(); farm->shutdown(); }
};
RetryOptions fast(int retries) {
  RetryOptions o;
  o.retries = retries; o.unreachable_after = 0.5; o.poll = 0.1; o.min_interval = 0.1;
  return o;
}
Json sh_spec(const std::string& script) { return Json(Json::Obj{{"kind", Json("sh")}, {"args", Json(Json::Arr{Json(script)})}}); }
void register_nodes(Fleet* f, Node& a, Node& b) {
  WorkerEntry x, y;
  x.name = "alpha"; x.endpoint = a.url; y.name = "beta"; y.endpoint = b.url;
  f->add(x); f->add(y);
}
Node& by_name(const std::string& n, Node& a, Node& b) { return n == "alpha" ? a : b; }
}  // namespace

TEST(a_job_whose_worker_disappears_moves_to_the_other_worker_with_the_cause_recorded) {
  Node a, b;
  Fleet fleet;
  register_nodes(&fleet, a, b);
  std::vector<std::string> events;
  std::string first;
  JobResult r = run_job_with_retries(fleet, PlaceOptions{}, sh_spec("sleep 1; echo moved"), "j1", fast(2), [&](const std::string& e) {
    events.push_back(e);
    if (e.rfind("attempt 1 on ", 0) == 0) { first = e.substr(13, e.find(':') - 13); by_name(first, a, b).vanish(); }   // lose it right after it started
  });
  CHECK_EQ(r.state, std::string("succeeded"));
  CHECK_EQ(r.attempts.size(), 2u);
  if (r.attempts.size() == 2) {
    CHECK_EQ(r.attempts[0].cause, std::string("unreachable"));
    CHECK_EQ(r.attempts[0].state, std::string("lost"));
    CHECK(r.attempts[1].worker != r.attempts[0].worker);
    Node& other = by_name(r.attempts[1].worker, a, b);
    FarmClient c(other.url, "", 5);
    Json t = c.get(r.attempts[1].id).body;
    CHECK_EQ(t.get("state").str(), std::string("succeeded"));
    CHECK_EQ(t.get("labels").get("attempt").str(), std::string("2"));
    CHECK_EQ(t.get("labels").get("job").str(), std::string("j1"));
    CHECK_EQ(t.get("labels").get("retry_cause").str(), std::string("unreachable"));
    CHECK_EQ(t.get("labels").get("retry_from").str(), r.attempts[0].worker);
    CHECK_EQ(t.get("labels").get("retry_of").str(), r.attempts[0].id);
    CHECK_EQ(t.get("request_id").str(), std::string("j1-a2"));
    long long sz = 0;
    CHECK_EQ(other.farm->logs(Client{}, r.attempts[1].id, 0, 100, &sz), std::string("moved\n"));
    // the chain is visible across the registry (the vanished worker cannot answer, so only the surviving attempt is listed)
    Json chain = job_chain(fleet, "j1");
    CHECK_EQ(chain.arr().size(), 1u);
  }
  bool saw_lost = false;
  for (const auto& e : events) saw_lost = saw_lost || e.find("lost the job (unreachable)") != std::string::npos;
  CHECK(saw_lost);
}

TEST(a_task_that_vanished_after_a_restart_counts_as_lost_and_is_resubmitted) {
  Node a, b;
  Fleet fleet;
  register_nodes(&fleet, a, b);
  bool done = false;
  JobResult r = run_job_with_retries(fleet, PlaceOptions{}, sh_spec("sleep 1; echo again"), "j2", fast(1), [&](const std::string& e) {
    if (!done && e.rfind("attempt 1 on ", 0) == 0) {
      done = true;
      std::string w = e.substr(13, e.find(':') - 13);
      Node& n = by_name(w, a, b);
      FarmClient c(n.url, "", 5);
      Json l = c.list("", "job:j2", 10).body;
      std::string id = l.get("tasks").arr()[0].get("id").str();
      c.cancel(id);
      wait_for([&] { return c.get(id).body.get("state").str() == "cancelled"; });
      c.remove(id);                                                     // as if the node had lost its state
    }
  });
  CHECK_EQ(r.state, std::string("succeeded"));
  CHECK_EQ(r.attempts.size(), 2u);
  if (r.attempts.size() == 2) CHECK_EQ(r.attempts[0].cause, std::string("node-restart"));
}

TEST(cancelled_and_failed_jobs_are_never_retried) {
  Node a, b;
  Fleet fleet;
  register_nodes(&fleet, a, b);
  JobResult f = run_job_with_retries(fleet, PlaceOptions{}, sh_spec("echo no; exit 3"), "j3", fast(3), nullptr);
  CHECK_EQ(f.state, std::string("failed"));
  CHECK_EQ(f.exit_code, 3);
  CHECK_EQ(f.attempts.size(), 1u);
  bool cancelled_once = false;
  JobResult c = run_job_with_retries(fleet, PlaceOptions{}, sh_spec("sleep 30"), "j4", fast(3), [&](const std::string& e) {
    if (!cancelled_once && e.rfind("attempt 1 on ", 0) == 0) {
      cancelled_once = true;
      std::string w = e.substr(13, e.find(':') - 13), id = e.substr(e.find(": ") + 2);
      FarmClient cl(by_name(w, a, b).url, "", 5);
      cl.cancel(id);
    }
  });
  CHECK_EQ(c.state, std::string("cancelled"));
  CHECK_EQ(c.attempts.size(), 1u);
}

TEST(the_retry_budget_is_bounded_and_the_last_loss_is_reported) {
  Node a, b;
  Fleet fleet;
  register_nodes(&fleet, a, b);
  JobResult r = run_job_with_retries(fleet, PlaceOptions{}, sh_spec("sleep 20"), "j5", fast(1), [&](const std::string& e) {
    if (e.rfind("attempt ", 0) == 0) { std::string w = e.substr(e.find(" on ") + 4, e.find(':') - e.find(" on ") - 4); by_name(w, a, b).vanish(); }
  });
  CHECK_EQ(r.state, std::string("retries-exhausted"));
  CHECK_EQ(r.attempts.size(), 2u);                                      // the first try and one retry
}

TEST(a_job_that_needs_another_architecture_waits_and_says_why_instead_of_failing) {
  Node a, b;
  Fleet fleet;
  register_nodes(&fleet, a, b);
  PlaceOptions p;
  p.arch = normalize_arch(Farm(make_cfg(a.td.path + "/x")).capabilities(Client{}).get("arch").str()) == "amd64" ? "aarch64" : "amd64";
  RetryOptions o = fast(1);
  o.give_up_after = 0.6;
  std::vector<std::string> events;
  JobResult r = run_job_with_retries(fleet, p, sh_spec("echo hi"), "j6", o, [&](const std::string& e) { events.push_back(e); });
  CHECK_EQ(r.state, std::string("gave-up"));
  CHECK(r.attempts.empty());
  CHECK(!events.empty() && events[0].find("waiting for an eligible worker") == 0 && events[0].find("needs arch=" + p.arch) != std::string::npos);
  CHECK(r.reason.find("alpha: arch") != std::string::npos && r.reason.find("beta: arch") != std::string::npos);
}

TEST(a_job_above_one_workers_ceiling_goes_to_a_worker_that_can_take_it) {
  Node a(64LL << 20), b(4LL << 30);          // alpha takes at most 64 MiB per task, beta 4 GiB
  Fleet fleet;
  register_nodes(&fleet, a, b);
  Json spec = sh_spec("echo big");
  spec["resources"] = Json(Json::Obj{{"mem_bytes", Json(static_cast<long long>(512LL << 20))}});
  std::vector<std::string> events;
  JobResult r = run_job_with_retries(fleet, PlaceOptions(), spec, "j7", fast(1), [&](const std::string& e) { events.push_back(e); });
  CHECK_EQ(r.state, std::string("succeeded"));                       // alpha (first by name) refused it; the job was not failed for that
  CHECK_EQ(r.attempts.size(), 1u);
  CHECK_EQ(r.attempts[0].worker, std::string("beta"));
}

TEST(a_job_above_every_workers_ceiling_is_refused_and_says_so) {
  Node a(64LL << 20), b(64LL << 20);
  Fleet fleet;
  register_nodes(&fleet, a, b);
  Json spec = sh_spec("echo big");
  spec["resources"] = Json(Json::Obj{{"mem_bytes", Json(static_cast<long long>(512LL << 20))}});
  JobResult r = run_job_with_retries(fleet, PlaceOptions(), spec, "j8", fast(1), nullptr);
  CHECK_EQ(r.state, std::string("refused"));
  CHECK(r.reason.find("exceeds_capacity") != std::string::npos && r.reason.find("every eligible worker") != std::string::npos);
  CHECK(r.attempts.empty());
}

// A worker that cannot meet the job's host requirements refuses it; the job runs on one that can. The package commands are true and false.
TEST(a_job_refused_for_its_host_requirements_moves_to_a_worker_that_can) {
  Node a, b;
  Fleet fleet;
  register_nodes(&fleet, a, b);
  // alpha cannot install anything; beta has everything
  Config ca = make_cfg(a.td.path + "/c", J(R"({"host_packages":{"check":["/bin/false"],"plan":[],"install":[]}})"));
  Config cb = make_cfg(b.td.path + "/c", J(R"({"host_packages":{"check":["/bin/true"],"plan":[],"install":[]}})"));
  a.restart(ca); b.restart(cb);
  Fleet f2;
  register_nodes(&f2, a, b);
  Json spec = sh_spec("echo ran");
  spec["requires"] = J(R"({"packages":["rust"]})");
  JobResult r = run_job_with_retries(f2, PlaceOptions{}, spec, "j-req", fast(0), [](const std::string&) {});
  CHECK_EQ(r.state, std::string("succeeded"));
  CHECK(!r.attempts.empty() && r.attempts.back().worker == "beta");
}

TEST_MAIN()
