// SPDX-License-Identifier: BSD-2-Clause
// The shared task pool: the protocol, its races, and a deterministic simulation of workers that are slow, partitioned, dead and skewed.
#include <unistd.h>

#include <atomic>
#include <cstring>
#include <cstdlib>
#include <random>
#include <set>
#include <thread>

#include "pool.hpp"
#include "testing.hpp"
#include "testutil.hpp"

using namespace farmd;
using namespace farmd::pool;

namespace {

struct Clock {
  double t = 1000;
  Pool::Clock fn() { return [this] { return t; }; }
};

std::vector<NewItem> items(int n, const std::string& abi = "amd64", const std::string& prefix = "i") {
  std::vector<NewItem> v;
  for (int i = 0; i < n; i++) {
    NewItem x;
    x.id = prefix + std::to_string(i); x.kind = "build"; x.abi = abi;
    x.payload = Json(Json::Obj{{"targets", Json(Json::Arr{Json("//pkg:" + std::to_string(i))})}});
    x.hint = Json(Json::Obj{{"shards", Json(Json::Arr{Json("sha" + std::to_string(i))})}});
    v.push_back(x);
  }
  return v;
}
ClaimReq req(const std::string& w, long long slots, long long want, long long running = 0) {
  ClaimReq r; r.worker = w; r.slots = slots; r.want = want; r.running = running; return r;
}
PoolConfig cfg(double claim_ttl = 100, double lease = 30) {
  PoolConfig c; c.claim_ttl = claim_ttl; c.lease_ttl = lease; c.min_hold = 5; c.overcommit = 2; return c;
}

}  // namespace

TEST(lifecycle_and_hint) {
  Clock k; Pool p("t", cfg(), k.fn());
  long long n = 0;
  CHECK(p.add(items(3), &n)); CHECK_EQ(n, 3LL);
  CHECK(p.add(items(3), &n)); CHECK_EQ(n, 0LL);   // idempotent
  ClaimReply r = p.claim(req("A", 1, 1));
  CHECK_EQ(r.claims.size(), 1u);
  CHECK_EQ(r.claims[0].epoch, 1LL);
  CHECK_EQ(r.claims[0].hint.get("shards").arr().size(), 1u);   // the working-set hint travels with the claim
  CHECK_EQ(r.claims[0].payload.get("targets").arr().size(), 1u);
  CHECK_EQ(p.begin("A", r.claims[0].id, 1).verdict, std::string("ok"));
  CHECK_EQ(p.heartbeat("A", r.claims[0].id, 1).verdict, std::string("ok"));
  CHECK_EQ(p.complete("A", r.claims[0].id, 1, true, false, Json()).verdict, std::string("accepted"));
  CHECK_EQ(p.complete("A", r.claims[0].id, 1, true, false, Json()).verdict, std::string("duplicate"));   // idempotent
  Pool::Counts c = p.counts();
  CHECK_EQ(c.done, 1LL); CHECK_EQ(c.pending, 2LL); CHECK_EQ(c.duplicates, 1LL);
}

TEST(overcommit_cap_is_the_authoritys) {
  Clock k; Pool p("t", cfg(), k.fn());
  p.add(items(20), nullptr);
  ClaimReply r = p.claim(req("A", 2, 50));   // asks for 50: 2 slots + 2 over-commit
  CHECK_EQ(r.claims.size(), 4u);
  CHECK_EQ(p.claim(req("A", 2, 50)).claims.size(), 0u);   // and no more until it finishes some
  CHECK_EQ(p.begin("A", r.claims[0].id, 1).verdict, std::string("ok"));
  p.complete("A", r.claims[0].id, 1, true, false, Json());
  CHECK_EQ(p.claim(req("A", 2, 50, 0)).claims.size(), 1u);
}

TEST(priority_order) {
  Clock k; Pool p("t", cfg(), k.fn());
  auto v = items(3);
  v[2].priority = 5;
  p.add(v, nullptr);
  ClaimReply r = p.claim(req("A", 1, 1));
  CHECK_EQ(r.claims[0].id, std::string("i2"));
}

TEST(abi_filter) {
  Clock k; Pool p("t", cfg(), k.fn());
  p.add(items(2, "aarch64", "a"), nullptr);
  ClaimReq q = req("A", 4, 4); q.abis = {"amd64"};
  CHECK_EQ(p.claim(q).claims.size(), 0u);
  q.abis = {"aarch64"};
  CHECK_EQ(p.claim(q).claims.size(), 2u);
}

TEST(unstarted_claim_past_deadline_is_stolen_and_original_drops) {
  Clock k; Pool p("t", cfg(100, 30), k.fn());
  p.add(items(1), nullptr);
  Claim a = p.claim(req("A", 1, 1)).claims[0];
  CHECK_EQ(p.claim(req("B", 1, 1)).claims.size(), 0u);   // not yet: A's claim is fresh and A is not saturated
  k.t += 101;
  ClaimReply rb = p.claim(req("B", 1, 1));
  CHECK_EQ(rb.claims.size(), 1u);
  CHECK(rb.claims[0].stolen); CHECK_EQ(rb.claims[0].from, std::string("A"));
  CHECK_EQ(rb.claims[0].epoch, a.epoch + 1);   // the steal bumps the epoch
  CHECK_EQ(p.begin("A", "i0", a.epoch).verdict, std::string("stolen"));   // the late original loses
  CHECK_EQ(p.begin("B", "i0", rb.claims[0].epoch).verdict, std::string("ok"));
  CHECK_EQ(p.counts().steals, 1LL);
}

TEST(a_claim_its_claimant_does_not_report_is_forgotten_and_goes_back) {
  // found by the simulation: a worker whose release was lost still owned the item, and no other worker was left to steal it
  Clock k; PoolConfig c = cfg(100, 30); c.overcommit = 0;
  Pool p("t", c, k.fn());
  p.add(items(1), nullptr);
  Claim a = p.claim(req("A", 1, 1)).claims[0];
  ClaimReq q = req("A", 1, 1);
  q.has_holding = true; q.holding = {"i0"};
  CHECK_EQ(p.claim(q).claims.size(), 0u);   // it still holds it: nothing changes
  Item it; p.item("i0", &it); CHECK_EQ(it.epoch, 1LL); CHECK(it.st == St::Claimed);
  q.holding.clear();                         // now it says it holds nothing
  ClaimReply again = p.claim(q);
  CHECK_EQ(again.claims.size(), 1u);         // the item went back to the pool and is claimed again, at a new epoch
  CHECK_EQ(again.claims[0].epoch, a.epoch + 1);
  CHECK_EQ(p.begin("A", "i0", a.epoch).verdict, std::string("stolen"));   // the old claim is void
  CHECK_EQ(p.begin("A", "i0", again.claims[0].epoch).verdict, std::string("ok"));
}

TEST(original_may_still_start_past_deadline_if_nobody_stole) {
  Clock k; Pool p("t", cfg(100, 30), k.fn());
  p.add(items(1), nullptr);
  Claim a = p.claim(req("A", 1, 1)).claims[0];
  k.t += 500;   // a soft lease: nobody wants it, so the claim is still good
  CHECK_EQ(p.begin("A", "i0", a.epoch).verdict, std::string("ok"));
}

TEST(saturated_owner_loses_its_tail_to_an_idle_worker) {
  Clock k; Pool p("t", cfg(1000, 30), k.fn());
  p.add(items(6), nullptr);
  ClaimReply ra = p.claim(req("A", 2, 4));   // 2 slots + 2 over-commit = 4
  CHECK_EQ(ra.claims.size(), 4u);
  CHECK_EQ(p.begin("A", ra.claims[0].id, ra.claims[0].epoch).verdict, std::string("ok"));
  CHECK_EQ(p.begin("A", ra.claims[1].id, ra.claims[1].epoch).verdict, std::string("ok"));   // A is saturated: 2 running, 2 waiting
  // the pending backlog still has 2 items: B takes those first
  CHECK_EQ(p.claim(req("B", 2, 2)).claims.size(), 2u);
  k.t += 1;
  CHECK_EQ(p.claim(req("C", 1, 1)).claims.size(), 0u);   // min_hold: A's waiting claims are too fresh to take
  k.t += 10;
  ClaimReply rc = p.claim(req("C", 1, 1));
  CHECK_EQ(rc.claims.size(), 1u);
  CHECK(rc.claims[0].stolen);
  CHECK_EQ(rc.claims[0].id, ra.claims[3].id);   // the tail of A's queue, not its head
  // A has one free-slot-less waiting claim left; C has no free slot, so it takes no more
  CHECK_EQ(p.claim(req("C", 1, 1, 0)).claims.size(), 0u);
}

TEST(two_thieves_exactly_one_wins) {
  for (int round = 0; round < 200; round++) {
    Clock k; Pool p("t", cfg(10, 30), k.fn());
    p.add(items(1), nullptr);
    Claim a = p.claim(req("A", 1, 1)).claims[0];
    (void)a;
    k.t += 11;
    std::atomic<int> got{0};
    std::vector<std::thread> th;
    for (const char* w : {"B", "C"}) th.emplace_back([&, w] { got += static_cast<int>(p.claim(req(w, 1, 1)).claims.size()); });
    for (auto& t : th) t.join();
    CHECK_EQ(got.load(), 1);
    Item it; p.item("i0", &it);
    CHECK_EQ(it.epoch, 2LL);   // one steal, one epoch bump
  }
}

TEST(thief_vs_original_starting_simultaneously) {
  int stole = 0, began = 0;
  for (int round = 0; round < 500; round++) {
    Clock k; Pool p("t", cfg(10, 30), k.fn());
    p.add(items(1), nullptr);
    Claim a = p.claim(req("A", 1, 1)).claims[0];
    k.t += 11;
    std::string va; long long be = 0;
    ClaimReply rb;
    std::thread ta([&] { va = p.begin("A", "i0", a.epoch).verdict; });
    std::thread tb([&] { rb = p.claim(req("B", 1, 1)); });
    ta.join(); tb.join();
    if (!rb.claims.empty()) be = rb.claims[0].epoch;
    // exactly one of them may run: A began (then B could not take a Running item), or B stole first (then A's begin is refused)
    if (va == "ok") { CHECK(rb.claims.empty()); began++; }
    else { CHECK_EQ(va, std::string("stolen")); CHECK_EQ(rb.claims.size(), 1u); CHECK_EQ(p.begin("B", "i0", be).verdict, std::string("ok")); stole++; }
    CHECK_EQ(p.max_begins_per_epoch(), 1LL);
  }
  CHECK(began + stole == 500);
}

TEST(running_item_is_not_stolen_while_its_lease_is_renewed) {
  Clock k; Pool p("t", cfg(10, 30), k.fn());
  p.add(items(1), nullptr);
  Claim a = p.claim(req("A", 1, 1)).claims[0];
  p.begin("A", "i0", a.epoch);
  for (int i = 0; i < 20; i++) { k.t += 20; CHECK_EQ(p.heartbeat("A", "i0", a.epoch).verdict, std::string("ok")); CHECK_EQ(p.claim(req("B", 1, 1)).claims.size(), 0u); }
}

TEST(worker_partition_lease_expiry_requeue_and_late_original) {
  Clock k; Pool p("t", cfg(100, 30), k.fn());
  p.add(items(1), nullptr);
  Claim a = p.claim(req("A", 1, 1)).claims[0];
  p.begin("A", "i0", a.epoch);
  k.t += 31;   // A is partitioned: no heartbeat
  ClaimReply rb = p.claim(req("B", 1, 1));
  CHECK_EQ(rb.claims.size(), 1u);
  CHECK_EQ(rb.claims[0].epoch, 2LL);
  CHECK_EQ(p.begin("B", "i0", 2).verdict, std::string("ok"));
  CHECK_EQ(p.heartbeat("A", "i0", a.epoch).verdict, std::string("lost"));   // A learns when the partition heals
  CHECK_EQ(p.complete("A", "i0", a.epoch, false, true, Json()).verdict, std::string("ignored"));   // its late failure says nothing about the item
  CHECK_EQ(p.complete("B", "i0", 2, true, false, Json()).verdict, std::string("accepted"));
  CHECK_EQ(p.complete("A", "i0", a.epoch, true, false, Json()).verdict, std::string("duplicate"));   // first result wins
  CHECK_EQ(p.counts().done, 1LL);
}

TEST(late_success_of_a_fenced_epoch_is_accepted_once) {
  Clock k; Pool p("t", cfg(100, 30), k.fn());
  p.add(items(1), nullptr);
  Claim a = p.claim(req("A", 1, 1)).claims[0];
  p.begin("A", "i0", a.epoch);
  k.t += 31;
  Claim b = p.claim(req("B", 1, 1)).claims[0];
  p.begin("B", "i0", b.epoch);
  // A finished the build in the dark: first result wins, B's work is a duplicate to be cancelled
  CHECK_EQ(p.complete("A", "i0", a.epoch, true, false, Json()).verdict, std::string("accepted"));
  CHECK_EQ(p.heartbeat("B", "i0", b.epoch).verdict, std::string("lost"));
  CHECK_EQ(p.complete("B", "i0", b.epoch, true, false, Json()).verdict, std::string("duplicate"));
  Item it; p.item("i0", &it);
  CHECK_EQ(it.winner, std::string("A"));
  CHECK_EQ(p.counts().late_wins, 1LL);
}

TEST(retry_bounded_and_build_failure_terminal) {
  Clock k; Pool p("t", cfg(), k.fn());
  p.add(items(2), nullptr);
  for (int i = 0; i < 3; i++) {
    Claim c = p.claim(req("A", 1, 1)).claims[0];
    CHECK_EQ(c.id, std::string("i0"));
    p.begin("A", c.id, c.epoch);
    p.complete("A", c.id, c.epoch, false, true, Json());   // infra failure
  }
  Item it; p.item("i0", &it);
  CHECK(it.st == St::Failed); CHECK_EQ(it.failure, std::string("attempts"));
  Claim c = p.claim(req("A", 1, 1)).claims[0];
  p.begin("A", c.id, c.epoch);
  p.complete("A", c.id, c.epoch, false, false, Json());   // a result
  p.item(c.id, &it);
  CHECK(it.st == St::Failed); CHECK_EQ(it.failure, std::string("build"));
  CHECK(p.all_terminal());
}

TEST(lease_losses_are_bounded) {
  Clock k; Pool p("t", cfg(100, 10), k.fn());
  p.add(items(1), nullptr);
  for (int i = 0; i < 6; i++) {
    ClaimReply r = p.claim(req("A", 1, 1));
    if (r.claims.empty()) break;
    p.begin("A", "i0", r.claims[0].epoch);
    k.t += 11;
    p.reap();
  }
  Item it; p.item("i0", &it);
  CHECK(it.st == St::Failed); CHECK_EQ(it.failure, std::string("lease"));
}

TEST(driver_restart_replays_the_journal) {
  std::string dir = tu::mkdtemp_dir();
  std::string path = dir + "/p.jsonl";
  Clock k;
  Claim a, b;
  {
    Pool p("t", cfg(100, 30), k.fn());
    std::string err;
    CHECK(p.open(path, &err));
    p.add(items(4), nullptr);
    a = p.claim(req("A", 1, 1)).claims[0];     // i0 claimed by A
    p.begin("A", a.id, a.epoch);               // and running
    b = p.claim(req("B", 1, 1)).claims[0];     // i1 claimed by B, unstarted
    Claim d = p.claim(req("C", 1, 1)).claims[0];
    p.begin("C", d.id, d.epoch);
    p.complete("C", d.id, d.epoch, true, false, Json());   // i2 done
  }
  k.t += 5000;   // the authority was down a long time: nothing may be treated as expired for that
  Pool p("t", cfg(100, 30), k.fn());
  std::string err;
  CHECK(p.open(path, &err));
  Pool::Counts c = p.counts();
  CHECK_EQ(c.done, 1LL); CHECK_EQ(c.running, 1LL); CHECK_EQ(c.claimed, 1LL); CHECK_EQ(c.pending, 1LL);
  CHECK_EQ(p.claim(req("D", 1, 1)).claims.size(), 1u);   // the pending one only: A's and B's claims are fresh again
  CHECK_EQ(p.heartbeat("A", a.id, a.epoch).verdict, std::string("ok"));   // the running item's lease survives the restart
  CHECK_EQ(p.begin("B", b.id, b.epoch).verdict, std::string("ok"));       // and the unstarted claim is still B's
  CHECK_EQ(p.complete("A", a.id, a.epoch, true, false, Json()).verdict, std::string("accepted"));
  // add after restart is idempotent and the driver's events can be tailed
  long long n = 0; p.add(items(4), &n); CHECK_EQ(n, 0LL);
  Json ev; p.events(0, &ev);
  CHECK(ev.get("events").arr().size() > 5);
  // a torn last line of the journal is skipped
  { FILE* f = fopen(path.c_str(), "a"); fputs("{\"t\":\"item\",\"item\":{\"id\":\"zz", f); fclose(f); }
  Pool q("t", cfg(), k.fn());
  CHECK(q.open(path, &err));
  Item it; CHECK(!q.item("zz", &it));
  CHECK(q.item("i2", &it)); CHECK(it.st == St::Done);
}

TEST(events_carry_claim_steal_done_for_the_ledger) {
  Clock k; Pool p("t", cfg(10, 30), k.fn());
  std::vector<std::string> seen;
  p.on_event([&](const std::string& ev, const Json&) { seen.push_back(ev); });
  p.add(items(1), nullptr);
  p.claim(req("A", 1, 1));
  k.t += 11;
  Claim b = p.claim(req("B", 1, 1)).claims[0];
  p.begin("A", "i0", 1);
  p.begin("B", "i0", b.epoch);
  p.complete("B", "i0", b.epoch, true, false, Json());
  p.complete("A", "i0", 1, true, false, Json());
  std::vector<std::string> want = {"pool_claim", "pool_steal", "pool_stale_begin", "pool_begin", "pool_done", "pool_duplicate"};
  CHECK(seen == want);
}

TEST(registry_http_face_and_json_authority) {
  Clock k;
  PoolRegistry reg("", k.fn());
  Transport t = [&](const std::string& m, const std::string& path, const std::string& body, int* st, std::string* reply) {
    Json b = Json::object();
    if (!body.empty()) Json::parse(body, &b, nullptr);
    std::string rest = path.substr(strlen("/v1/pool")), q;
    size_t qm = rest.find('?');
    if (qm != std::string::npos) { q = rest.substr(qm + 1); rest = rest.substr(0, qm); }
    *reply = reg.handle(m, rest, q, b, st).dump();
    return true;
  };
  JsonAuthority a(t, "run1");
  CHECK(a.open(cfg()));
  long long n = 0;
  CHECK(a.add(items(3), &n)); CHECK_EQ(n, 3LL);
  ClaimReply r = a.claim(req("W", 2, 2));
  CHECK_EQ(r.claims.size(), 2u);
  CHECK_EQ(r.claims[0].hint.get("shards").arr().size(), 1u);
  CHECK_EQ(a.begin("W", r.claims[0].id, r.claims[0].epoch).verdict, std::string("ok"));
  CHECK_EQ(a.begin("X", r.claims[1].id, r.claims[1].epoch).verdict, std::string("stolen"));
  CHECK_EQ(a.complete("W", r.claims[0].id, r.claims[0].epoch, true, false, Json(Json::Obj{{"task", Json("t1")}})).verdict, std::string("accepted"));
  Json st; CHECK(a.status(&st));
  CHECK_EQ(st.get("done").as_int(), 1LL); CHECK_EQ(st.get("depth").as_int(), 1LL); CHECK_EQ(st.get("claimed").as_int(), 1LL);
  Json ev; CHECK(a.events(0, &ev)); CHECK(ev.get("last").as_int() >= 4);
  int code = 0;
  reg.handle("POST", "/bad id/items", "", Json::object(), &code); CHECK_EQ(code, 400);
  reg.handle("GET", "/nope", "", Json::object(), &code); CHECK_EQ(code, 404);
  Json bad = Json(Json::Obj{{"items", Json(Json::Arr{Json(Json::Obj{{"id", Json("x/../y")}})})}});
  reg.handle("POST", "/run1/items", "", bad, &code); CHECK_EQ(code, 400);
  // an unreachable authority is reported as such, never as a verdict
  JsonAuthority down([](const std::string&, const std::string&, const std::string&, int*, std::string*) { return false; }, "run1");
  CHECK(!down.begin("W", "i0", 1).reachable);
  CHECK(!down.claim(req("W", 1, 1)).reachable);
}

// ---- the worker side -------------------------------------------------------------------------------------------------------------------

namespace {
// An Authority that can be cut off from a worker.
static long long g_blocked_hb = 0, g_blocked_complete = 0;
struct Flaky : Authority {
  Authority* a; bool* cut;
  Flaky(Authority* x, bool* c) : a(x), cut(c) {}
  bool add(const std::vector<NewItem>& i, long long* n) override { return a->add(i, n); }
  ClaimReply claim(const ClaimReq& r) override { if (*cut) { ClaimReply o; o.reachable = false; return o; } return a->claim(r); }
  Verdict begin(const std::string& w, const std::string& i, long long e) override { if (*cut) { Verdict v; v.reachable = false; return v; } return a->begin(w, i, e); }
  Verdict heartbeat(const std::string& w, const std::string& i, long long e) override { if (*cut) { g_blocked_hb++; Verdict v; v.reachable = false; return v; } return a->heartbeat(w, i, e); }
  Verdict complete(const std::string& w, const std::string& i, long long e, bool ok, bool retry, const Json& r) override { if (*cut) { g_blocked_complete++; Verdict v; v.reachable = false; return v; } return a->complete(w, i, e, ok, retry, r); }
  Verdict release(const std::string& w, const std::string& i, long long e) override { if (*cut) { Verdict v; v.reachable = false; return v; } return a->release(w, i, e); }
  bool status(Json* o) override { return a->status(o); }
  bool events(long long s, Json* o) override { return a->events(s, o); }
};
}  // namespace

TEST(agent_drops_a_stolen_item_silently_and_does_not_start_it) {
  Clock k; Pool p("t", cfg(10, 30), k.fn());
  p.add(items(2), nullptr);
  std::vector<std::string> started, notes;
  Agent::Hooks h;
  h.start = [&](const Claim& c) { started.push_back(c.id); };
  h.note = [&](const std::string& ev, const std::string& id) { notes.push_back(ev + ":" + id); };
  Agent a("A", &p, 1, [&] { return k.t; }, h);
  a.set_overcommit(1);
  a.step();   // claims both, verifies and starts i0; i1 waits behind it
  CHECK(started == std::vector<std::string>{"i0"});
  CHECK_EQ(a.queued(), 1u);
  k.t += 11;
  Claim b = p.claim(req("B", 1, 1)).claims[0];   // B is idle and takes i1 from A's queue (its claim is past its deadline)
  CHECK_EQ(b.id, std::string("i1"));
  CHECK(b.stolen);
  p.begin("B", "i1", b.epoch);
  a.finished("i0", true);
  a.step();   // the slot is free: A verifies i1 before moving it to work, finds it stolen, and drops it without a word to anybody
  CHECK(started == std::vector<std::string>{"i0"});
  CHECK_EQ(a.dropped(), 1LL);
  Item it; p.item("i1", &it);
  CHECK_EQ(it.owner, std::string("B"));   // and did not disturb B
  CHECK(it.st == St::Running);
}

TEST(agent_keeps_a_result_it_could_not_deliver) {
  Clock k; Pool p("t", cfg(), k.fn());
  p.add(items(1), nullptr);
  bool cut = false;
  Flaky net(&p, &cut);
  Agent::Hooks h;
  Agent a("A", &net, 1, [&] { return k.t; }, h);
  a.step();
  cut = true;
  a.finished("i0", true);
  CHECK_EQ(a.unreported(), 1u);
  a.step();
  CHECK_EQ(a.unreported(), 1u);
  cut = false;
  a.step();
  CHECK_EQ(a.unreported(), 0u);
  CHECK_EQ(p.counts().done, 1LL);
}

namespace {

struct Exec { std::string id; long long epoch; double left; int fate; };   // fate: 0 ok, 1 infra failure, 2 build failure

struct Sim {
  struct W {
    std::string name;
    double rate = 1, offset = 0, speed = 1;         // its clock and how fast it builds
    double die_at = 1e18, cut_from = 1e18, cut_to = 1e18;
    bool cut = false, dead = false;
    std::unique_ptr<Flaky> net;
    std::unique_ptr<Agent> agent;
    std::vector<Exec> run;
  };
  Clock k;
  double t0 = k.t;
  std::unique_ptr<Pool> pool;
  std::vector<std::unique_ptr<W>> ws;
  std::mt19937 rng;
  std::map<std::pair<std::string, long long>, int> starts;   // (item, epoch) -> starts: must be 1 each
  std::set<std::string> bad;
  long long dup_runs = 0, cancelled = 0, dropped = 0, infra = 0;
  std::map<std::string, int> done_count;

  Sim(unsigned seed, int nworkers, int nitems, PoolConfig c, int nbad = 2) : rng(seed) {
    pool.reset(new Pool("sim", c, k.fn()));
    std::vector<NewItem> v = items(nitems);
    for (int i = 0; i < nbad && i < nitems; i++) bad.insert(v[static_cast<size_t>(i) * 7 % static_cast<size_t>(nitems)].id);
    pool->add(v, nullptr);
    std::uniform_real_distribution<double> U(0, 1);
    for (int i = 0; i < nworkers; i++) {
      auto w = std::make_unique<W>();
      w->name = "w" + std::to_string(i);
      w->rate = 0.5 + 1.5 * U(rng);              // clocks that run half to twice as fast ...
      w->offset = (U(rng) - 0.5) * 2e9;           // ... and are decades apart
      w->speed = 0.3 + 2.0 * U(rng);
      if (i > 0 && U(rng) < 0.3) w->die_at = 50 + 600 * U(rng);          // some die for good (never all)
      if (U(rng) < 0.7) { w->cut_from = 5 + 100 * U(rng); w->cut_to = w->cut_from + 25 + 120 * U(rng); }   // some are partitioned for a while
      W* wp = w.get();
      w->net.reset(new Flaky(pool.get(), &wp->cut));
      Agent::Hooks h;
      h.start = [this, wp](const Claim& cl) {
        starts[{cl.id, cl.epoch}]++;
        std::uniform_real_distribution<double> U2(0, 1);
        double dur = 4 + 40 * U2(rng);
        int fate = bad.count(cl.id) ? 2 : U2(rng) < 0.10 ? 1 : 0;
        wp->run.push_back(Exec{cl.id, cl.epoch, dur / wp->speed, fate});
      };
      h.cancel = [this, wp](const std::string& id, long long) {
        cancelled++;
        wp->run.erase(std::remove_if(wp->run.begin(), wp->run.end(), [&](const Exec& e) { return e.id == id; }), wp->run.end());
      };
      h.note = [this](const std::string& ev, const std::string&) { if (ev == "dropped") dropped++; if (ev == "duplicate") dup_runs++; };
      w->agent.reset(new Agent(w->name, w->net.get(), 2, [this, wp] { return k.t * wp->rate + wp->offset; }, h));
      ws.push_back(std::move(w));
    }
  }

  // One virtual second.
  void tick() {
    k.t += 1;
    for (auto& w : ws) {
      if (!w->dead && k.t - t0 >= w->die_at) { w->dead = true; w->run.clear(); }
      if (w->dead) continue;
      w->cut = k.t - t0 >= w->cut_from && k.t - t0 < w->cut_to;
      for (size_t i = 0; i < w->run.size();) {
        Exec& e = w->run[i];
        e.left -= 1;
        if (e.left > 0) { i++; continue; }
        Exec x = e;
        w->run.erase(w->run.begin() + static_cast<long>(i));
        if (x.fate == 1) infra++;
        w->agent->finished(x.id, x.fate == 0, x.fate == 1, Json(Json::Obj{{"worker", Json(w->name)}}));
      }
      w->agent->step();
    }
    // the invariant: never two executions of one item under the epoch the authority holds now
    std::map<std::string, int> live;
    for (auto& w : ws) for (const Exec& e : w->run) {
      Item it;
      if (pool->item(e.id, &it) && it.epoch == e.epoch && (it.st == St::Running || it.st == St::Claimed)) live[e.id]++;
    }
    for (const auto& kv : live) CHECK_MSG(kv.second <= 1, kv.first);
  }
};

void check_outcome(Sim& s, int nitems) {
  CHECK(s.pool->all_terminal());
  Pool::Counts c = s.pool->counts();
  CHECK_EQ(c.done + c.failed, static_cast<long long>(nitems));
  for (const Item& it : s.pool->items()) {
    if (s.bad.count(it.id)) { CHECK(it.st == St::Failed); CHECK_EQ(it.failure, std::string("build")); }
    else { CHECK_MSG(it.st == St::Done, it.id + " " + st_name(it.st) + " " + it.failure); CHECK(!it.winner.empty()); }
  }
  CHECK_EQ(s.pool->max_begins_per_epoch(), 1LL);   // at most one RUNNING per (item, epoch)
  for (const auto& kv : s.starts) CHECK_MSG(kv.second == 1, kv.first.first);
}

}  // namespace

TEST(simulation_every_item_completes_exactly_once_effective_and_none_starves) {
  long long steals = 0, late = 0, requeued = 0, dups = 0, cancelled = 0, dropped = 0, stale = 0;
  int runs = 0;
  const unsigned nseeds = getenv("POOL_SIM_SEEDS") ? static_cast<unsigned>(atoi(getenv("POOL_SIM_SEEDS"))) : 60;
  for (unsigned seed = 1; seed <= nseeds; seed++) {
    int nw = 1 + static_cast<int>(seed % 8);
    int ni = 60 + static_cast<int>(seed % 5) * 20;
    PoolConfig c; c.claim_ttl = 60; c.lease_ttl = 20; c.min_hold = 8; c.overcommit = 2; c.max_attempts = 8; c.max_lease_losses = 50;
    Sim s(seed, nw, ni, c);
    int guard = 0;
    while (!s.pool->all_terminal() && guard++ < 40000) s.tick();
    CHECK_MSG(guard < 40000, "seed " + std::to_string(seed) + ": the pool did not drain (starvation)");
    if (guard >= 40000) {
      for (const Item& it : s.pool->items()) if (it.st != St::Done && it.st != St::Failed) std::cerr << "  stuck " << it.id << " " << st_name(it.st) << " owner " << it.owner << " epoch " << it.epoch << "\n";
      for (auto& w : s.ws) std::cerr << "  " << w->name << " dead " << w->dead << " cut " << w->cut << " queued " << w->agent->queued() << " running " << w->agent->running() << " execs " << w->run.size() << "\n";
    }
    check_outcome(s, ni);
    Pool::Counts pc = s.pool->counts();
    steals += pc.steals; late += pc.late_wins; requeued += pc.requeued; dups += pc.duplicates; cancelled += s.cancelled; dropped += s.dropped; stale += pc.stale_begins;
    runs++;
  }
  CHECK_EQ(static_cast<unsigned>(runs), nseeds);
  CHECK(steals > 0);      // the runs really did steal ...
  CHECK(requeued > 0);    // ... and lose leases
  CHECK(cancelled + dups + late > 0);   // fenced-out runs were cancelled or their results ignored
  CHECK(dropped > 0 && stale > 0);      // and stolen items were dropped at verification
  std::cout << "     simulation: steals " << steals << ", late wins " << late << ", lease requeues " << requeued << ", duplicate results " << dups << ", cancelled runs " << cancelled
            << ", dropped at verify " << dropped << ", refused begins " << stale << " over " << nseeds << " seeds; partition-blocked heartbeats " << g_blocked_hb << ", completions " << g_blocked_complete << "\n";
}

TEST(simulation_slow_worker_does_not_hold_its_backlog_hostage) {
  // one worker 20x slower than the other; the claim deadline is long, so only the saturated-owner rule can move work
  PoolConfig c; c.claim_ttl = 100000; c.lease_ttl = 30; c.min_hold = 5; c.overcommit = 4;
  Sim s(7, 2, 40, c, 0);
  s.ws[0]->speed = 0.05; s.ws[1]->speed = 4;
  for (auto& w : s.ws) { w->die_at = 1e18; w->cut_from = w->cut_to = 1e18; w->rate = 1; w->offset = 0; }
  int guard = 0;
  while (!s.pool->all_terminal() && guard++ < 6000) s.tick();
  check_outcome(s, 40);
  CHECK(s.pool->counts().steals > 0);
  size_t slow = 0;
  for (const Item& it : s.pool->items()) if (it.winner == "w0") slow++;
  CHECK(slow < 12);   // the fast worker did the bulk
  CHECK(guard < 1500);   // without stealing the slow worker would need 40 items x 24s / 0.05 x ...
}

TEST(simulation_clock_skew_changes_nothing) {
  // the same run with every worker clock offset by decades and run at half or twice the speed: only durations are exchanged
  for (unsigned seed : {3u, 4u, 5u}) {
    PoolConfig c; c.claim_ttl = 60; c.lease_ttl = 20; c.min_hold = 8; c.max_attempts = 8; c.max_lease_losses = 50;
    Sim s(seed, 4, 50, c);
    for (auto& w : s.ws) { w->die_at = 1e18; w->cut_from = w->cut_to = 1e18; }
    s.ws[0]->rate = 0.5; s.ws[0]->offset = -1.5e9;
    s.ws[1]->rate = 2; s.ws[1]->offset = 2e9;
    int guard = 0;
    while (!s.pool->all_terminal() && guard++ < 20000) s.tick();
    CHECK(guard < 20000);
    check_outcome(s, 50);
  }
}

TEST_MAIN()
