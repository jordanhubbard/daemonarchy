// SPDX-License-Identifier: BSD-2-Clause
// Port of the Python reference tests/test_scheduler.py (13 scenarios) plus JSON tests.
#include "json.hpp"
#include "scheduler.hpp"
#include "testing.hpp"

using namespace farmd;

namespace {
struct Fix {
  double v = 0, now = 0;
  std::vector<std::string> started;
  Scheduler s;
  explicit Fix(SchedConfig c = SchedConfig{0.8, 0.95, 3, 2, 7, 0})
      : s(c, [this] { Util u; u.cpu = v; u.max = v; return u; }, [this] { return now; }) {}
  void pump() { s.pump([this](const TaskPtr& t) { started.push_back(t->id); }); }
};
TaskPtr task(int i, int prio = 0) {
  auto t = std::make_shared<Task>();
  t->id = "t" + std::to_string(i); t->seq = i; t->priority = prio;
  return t;
}
std::vector<std::string> ids(const std::vector<TaskPtr>& v) { std::vector<std::string> o; for (auto& t : v) o.push_back(t->id); return o; }
using V = std::vector<std::string>;
}  // namespace

TEST(idle_node_runs_head_immediately) { Fix f; f.s.admit(task(1)); f.pump(); CHECK_EQ(f.started, V{"t1"}); }

TEST(backlog_first_fifo_when_load_drains) {
  Fix f; f.v = 0.9;
  for (int i : {1, 2, 3}) f.s.admit(task(i));
  f.pump(); CHECK(f.started.empty());
  f.v = 0.1; f.pump();
  CHECK_EQ(f.started, (V{"t1", "t2"}));
  f.s.admit(task(4)); f.pump();
  CHECK_EQ(f.started, (V{"t1", "t2"}));
  f.s.finished("t1"); f.pump();
  CHECK_EQ(f.started, (V{"t1", "t2", "t3"}));
  f.s.finished("t2"); f.pump();
  CHECK_EQ(f.started, (V{"t1", "t2", "t3", "t4"}));
}

TEST(priority_then_fifo) {
  Fix f; f.v = 0.9; f.s.config().max_backlog = 10;
  f.s.admit(task(1, 0)); f.s.admit(task(2, 5)); f.s.admit(task(3, 5)); f.s.admit(task(4, -1));
  CHECK_EQ(ids(f.s.queue()), (V{"t2", "t3", "t1", "t4"}));
  f.v = 0; f.s.config().max_running = 10; f.pump();
  CHECK_EQ(f.started, (V{"t2", "t3", "t1", "t4"}));
}

TEST(reprioritize) {
  Fix f; f.v = 0.9;
  auto a = task(1), b = task(2);
  f.s.admit(a); f.s.admit(b);
  b->priority = 9; f.s.reprioritize();
  CHECK_EQ(f.s.queue()[0]->id, std::string("t2"));
}

TEST(cancel_queued) {
  Fix f; f.v = 0.9;
  f.s.admit(task(1)); f.s.admit(task(2));
  CHECK(f.s.remove_queued("t1") != nullptr);
  CHECK(f.s.remove_queued("t1") == nullptr);
  f.v = 0; f.pump();
  CHECK_EQ(f.started, V{"t2"});
}

TEST(reject_at_threshold_is_explicit) {
  Fix f; f.v = 0.95;
  auto r = f.s.admit(task(1));
  CHECK(r.has_value());
  CHECK_EQ(r->status, 503); CHECK_EQ(r->code, std::string("overloaded")); CHECK_EQ(r->retry_after, 7);
  CHECK_EQ(r->util.max, 0.95);
  CHECK_EQ(f.s.accepting(), std::string("reject"));
}

TEST(backlog_band_and_bound) {
  Fix f; f.v = 0.8;
  CHECK_EQ(f.s.accepting(), std::string("backlog"));
  for (int i : {1, 2, 3}) CHECK(!f.s.admit(task(i)).has_value());
  auto r = f.s.admit(task(4));
  CHECK(r.has_value());
  CHECK_EQ(r->status, 429); CHECK_EQ(r->code, std::string("backlog_full"));
  CHECK_EQ(r->backlog_length, 3); CHECK_EQ(r->backlog_max, 3);
  CHECK_EQ(f.s.accepting(), std::string("reject"));
}

TEST(accepting_levels) {
  Fix f;
  CHECK_EQ(f.s.accepting(), std::string("run"));
  f.v = 0.5; CHECK_EQ(f.s.accepting(), std::string("run"));
  f.v = 0.85; CHECK_EQ(f.s.accepting(), std::string("backlog"));
  f.v = 0.99; CHECK_EQ(f.s.accepting(), std::string("reject"));
}

TEST(max_running_makes_new_work_wait_not_reject) {
  Fix f;
  for (int i : {1, 2, 3}) { f.s.admit(task(i)); f.pump(); }
  CHECK_EQ(f.started, (V{"t1", "t2"}));
  CHECK_EQ(f.s.queue().size(), size_t(1));
}

TEST(zero_backlog_still_runs_when_idle) {
  Fix f; f.s.config().max_backlog = 0;
  CHECK(!f.s.admit(task(1)).has_value()); f.pump();
  CHECK(!f.s.admit(task(2)).has_value()); f.pump();
  CHECK(f.s.admit(task(3)).has_value());
}

TEST(start_settle_spaces_starts) {
  Fix f; f.s.config().start_settle = 2.0;
  f.s.admit(task(1)); f.s.admit(task(2));
  f.pump(); CHECK_EQ(f.started, V{"t1"});
  f.now = 2.5; f.pump(); CHECK_EQ(f.started, (V{"t1", "t2"}));
}

TEST(draining_rejects_and_holds_backlog) {
  Fix f; f.v = 0.9;
  f.s.admit(task(1));
  f.s.set_draining(true); f.v = 0; f.pump();
  CHECK(f.started.empty());
  auto r = f.s.admit(task(2));
  CHECK(r.has_value()); CHECK_EQ(r->code, std::string("draining"));
  f.s.set_draining(false); f.pump();
  CHECK_EQ(f.started, V{"t1"});
}

TEST(strict_head_of_line_no_skipping) {
  Fix f;
  Scheduler s(SchedConfig{0.8, 0.95, 3, 2, 7, 0}, [] { return Util{}; }, [] { return 0.0; }, [] { return Totals{100, 8}; });
  auto big = task(1), small = task(2), run = task(0);
  big->res.mem_bytes = 90; small->res.mem_bytes = 5; run->res.mem_bytes = 50;
  s.add_running(run); s.admit(big); s.admit(small);
  std::vector<std::string> got;
  s.pump([&](const TaskPtr& t) { got.push_back(t->id); });
  CHECK(got.empty());
  s.finished("t0"); s.pump([&](const TaskPtr& t) { got.push_back(t->id); });
  CHECK_EQ(got, (V{"t1", "t2"}));
}

TEST(json_roundtrip_and_errors) {
  Json j;
  std::string err;
  CHECK(Json::parse(R"({"a":[1,2.5,"x\né",true,null],"b":{"c":-3}})", &j, &err));
  CHECK_EQ(j.get("a").arr().size(), size_t(5));
  CHECK_EQ(j.get("a").arr()[2].str(), std::string("x\n\xc3\xa9"));
  CHECK_EQ(j.get("b").get("c").as_int(), -3LL);
  Json k;
  CHECK(Json::parse(j.dump(), &k, &err));
  CHECK_EQ(k.dump(), j.dump());
  for (const char* bad : {"", "{", "[1,]", "{\"a\":}", "tru", "\"\x01\"", "[1] x", "{\"a\" 1}"}) {
    Json x; CHECK(!Json::parse(bad, &x, &err));
  }
  std::string deep(200, '[');
  Json x; CHECK(!Json::parse(deep, &x, &err));
}



TEST(a_node_refuses_work_at_its_own_queued_per_running_capacity) {
  double now = 0, v = 0.9;   // busy enough that nothing starts, not busy enough to reject on utilization
  Scheduler s(SchedConfig{0.8, 0.95, 100, 4, 7, 0}, [&] { Util u; u.max = v; return u; }, [&] { return now; }, [] { Totals t; t.cpus = 2; return t; });
  CHECK(!s.admit(task(1)));
  CHECK(!s.admit(task(2)));
  auto r = s.admit(task(3));   // nothing runs: 2 queued per (at least) 1 running reaches the 2-CPU node's capacity
  CHECK(r.has_value());
  CHECK_EQ(r->code, std::string("backlog_full"));
  CHECK_EQ(s.accepting(), std::string("reject"));
  s.add_running(task(10)); s.add_running(task(11));   // two running: the node takes twice the queue
  CHECK(!s.admit(task(4)));
  CHECK(!s.admit(task(5)));
  CHECK(s.admit(task(6)).has_value());
  Scheduler big(SchedConfig{0.8, 0.95, 100, 4, 7, 0}, [&] { Util u; u.max = v; return u; }, [&] { return now; }, [] { Totals t; t.cpus = 16; return t; });
  for (int i = 0; i < 16; ++i) CHECK(!big.admit(task(100 + i)));   // a bigger node says yes for longer: capacity is its own
  CHECK(big.admit(task(200)).has_value());
}

TEST(a_node_starts_a_task_only_when_the_free_memory_covers_its_estimate_beyond_what_running_tasks_still_claim) {
  double now = 0;
  long long avail = 6LL << 30, growth = 0, need = 4LL << 30;
  Scheduler s(SchedConfig{0.8, 0.95, 100, 4, 7, 0}, [&] { Util u; u.max = 0.1; return u; }, [&] { return now; },
              [&] { Totals t; t.mem_total = 16LL << 30; t.cpus = 8; t.mem_avail = avail; t.mem_growth = growth; return t; });
  s.set_mem_need([&](const TaskPtr&) { return need; });
  std::vector<std::string> started;
  auto pump = [&] { s.pump([&](const TaskPtr& t) { started.push_back(t->id); }); };
  CHECK(!s.admit(task(1))); pump();
  CHECK_EQ(started, V{"t1"});                       // nothing running: it starts whatever it needs (a node must make progress)
  growth = 3LL << 30;                               // t1 is expected to claim 3 GiB more: 4 GiB needed + 3 GiB growth > 6 GiB free
  CHECK(!s.admit(task(2))); now += 10; pump();
  CHECK_EQ(started, V{"t1"});                       // t2 waits for memory, not for CPU or slots
  growth = 1LL << 30;                               // t1 has mostly claimed its memory: 4 + 1 <= 6
  now += 10; pump();
  CHECK_EQ(started, (V{"t1", "t2"}));
}


// The start gate (pool claims): a deferred head does not hold up the tasks behind it, a dropped one never starts, and without a gate nothing changes.
TEST(start_gate_defers_drops_and_does_not_block_the_queue) {
  Fix f;
  std::map<std::string, int> verdict{{"t1", 1}, {"t2", 2}, {"t3", 0}};
  std::vector<int> budgets;
  f.s.set_start_gate([&](const TaskPtr& t, int budget) { budgets.push_back(budget); return verdict[t->id]; });
  for (int i : {1, 2, 3}) f.s.admit(task(i));
  std::vector<std::string> dropped;
  f.s.pump([&](const TaskPtr& t) { f.started.push_back(t->id); }, [&](const TaskPtr& t) { dropped.push_back(t->id); });
  CHECK_EQ(f.started, V{"t3"});               // t1 was deferred (its claim is being verified), t2 dropped (stolen), t3 started
  CHECK_EQ(dropped, V{"t2"});
  CHECK_EQ(ids(f.s.queue()), V{"t1"});        // t1 stays queued, still ahead of whatever is admitted later
  CHECK(!budgets.empty() && budgets[0] == 2);
  verdict["t1"] = 0;
  f.s.pump([&](const TaskPtr& t) { f.started.push_back(t->id); });
  CHECK_EQ(f.started, (V{"t3", "t1"}));
}

namespace {
TaskPtr shared_task(int i, int slots = 5) { auto t = task(i); t->labels[kShareSlots] = std::to_string(slots); return t; }
struct Share : Fix {
  Share() : Fix([] { SchedConfig c{0.8, 0.95, 100, 100, 7, 100}; c.share_settle = 2; return c; }()) {}
  void admit_at_once(int first, int n, int slots = 5) { for (int i = first; i < first + n; i++) s.admit(shared_task(i, slots)); }
  void later() { now += 3; pump(); }
  std::string tokens(const std::string& id) { for (const auto& t : s.running()) if (t->id == id) return t->labels[kShareTokens]; return ""; }
};
}  // namespace

TEST(a_shared_task_alone_gets_the_node_but_for_the_reserve) {
  Share f; f.admit_at_once(1, 1);
  f.pump(); CHECK(f.started.empty());   // it waits to see whether others arrive
  f.later();
  CHECK_EQ(f.tokens("t1"), std::string("4"));
  f.admit_at_once(2, 2); f.later();     // what arrives behind it gets the reserved token, one at a time
  CHECK_EQ(f.started, (V{"t1", "t2"}));
  CHECK_EQ(f.tokens("t2"), std::string("1"));
}

TEST(many_shared_tasks_never_hold_more_than_the_nodes_slots) {
  Share f; f.admit_at_once(1, 25); f.later();
  CHECK_EQ(f.started.size(), size_t(5));   // not 25 Bazel servers
  for (const auto& id : f.started) CHECK_EQ(f.tokens(id), std::string("1"));
  f.s.admit(task(99)); f.pump();           // a task that does not share the node is not held up behind them
  CHECK_EQ(f.started.back(), std::string("t99"));
  f.s.finished(f.started[0]); f.pump();
  CHECK_EQ(f.started.size(), size_t(7));
}

TEST(few_shared_tasks_split_the_slots_and_the_nodes_own_number_wins) {
  Share f; f.admit_at_once(1, 2, 8); f.later();
  CHECK_EQ(f.tokens("t1"), std::string("4"));
  CHECK_EQ(f.tokens("t2"), std::string("4"));
  Share g; g.s.config().build_slots = 2; g.admit_at_once(1, 3, 8); g.later();
  CHECK_EQ(g.started.size(), size_t(2));
}

TEST_MAIN()
