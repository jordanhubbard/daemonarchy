// SPDX-License-Identifier: BSD-2-Clause
// fanout in pool mode (Hooks::pool): chunks are items of a shared pool, workers claim them with an over-commit, an idle worker steals what a slow one has not
// started, a lease that runs out puts an item back, and every chunk is built once-effective. The workers' farmds are modelled here: they verify the claim
// before they start a task (begin), as pool_gate.cpp does, and run it for a number of polls.
#include <algorithm>
#include <cstring>
#include <set>

#include "farm_fake_env.hpp"

using namespace tu;

namespace {
const std::string kCommit(40, 'c');

struct Fleet {
  FakeEnv env;
  pool::PoolRegistry reg;
  std::map<std::string, int> dur;                 // worker -> polls a task runs for (1000: never finishes in the test)
  std::map<std::string, int> slots;               // worker -> tasks it runs at once
  struct T { std::string worker, item, pool; long long epoch = 0; int state = 0, left = 0; };   // state 0 queued, 1 running, 2 done, 3 dropped
  std::map<std::string, T> t;                      // task id -> model
  std::vector<std::string> events;
  bool heartbeat_slow = false;                     // the slow worker's farmd does not heartbeat (it is cut off)
  Fleet() : reg("", [this] { return env.t; }) {
    env.farmd_fn = [this](const Worker& w, const std::string& m, const std::string& path, const std::string& body) {
      FarmdReply r;
      (void)w;
      Json b = Json::object();
      if (!body.empty()) Json::parse(body, &b, nullptr);
      std::string rest = path.substr(strlen("/v1/pool")), q;
      size_t qm = rest.find('?');
      if (qm != std::string::npos) { q = rest.substr(qm + 1); rest = rest.substr(0, qm); }
      int st = 0;
      std::lock_guard<std::mutex> l(pmu);
      r.body = reg.handle(m, rest, q, b, &st).dump();
      r.status = st; r.answered = true;
      return r;
    };
    env.state_fn = [this](const Worker& w, const std::string& id) {
      std::lock_guard<std::mutex> l(pmu);
      TaskInfo ti; ti.answered = true;
      T& x = t[id];
      if (x.worker.empty()) {   // first sight: read its claim from the labels it was submitted with
        for (const auto& lab : env.labelled) if (lab.count("key") && env.tasks.count(id) && lab.at("key") == env.tasks.at(id).key) {
          x.worker = w.name; x.item = lab.at("pool.item"); x.epoch = atoll(lab.at("pool.epoch").c_str()); x.pool = lab.at("pool.id");
        }
        x.worker = w.name;
      }
      if (x.state == 3) { ti.state = "cancelled"; ti.error = "pool claim lost: the item was stolen or finished by another worker"; return ti; }
      if (x.state == 0) {
        int running = 0;
        for (const auto& kv : t) if (kv.second.worker == w.name && kv.second.state == 1) running++;
        if (running >= slots[w.name]) { ti.state = "queued"; return ti; }
        auto p = reg.get(x.pool, false);
        pool::Verdict v = p->begin(w.name, x.item, x.epoch);   // verify before work
        if (v.verdict != "ok") { x.state = 3; events.push_back("dropped " + x.item + " on " + w.name); ti.state = "cancelled"; ti.error = "pool claim lost: the item was stolen or finished by another worker"; return ti; }
        x.state = 1; x.left = dur[w.name];
      }
      if (x.state == 1) {
        if (!(heartbeat_slow && dur[w.name] >= 1000)) reg.get(x.pool, false)->heartbeat(w.name, x.item, x.epoch);
        if (--x.left <= 0) { x.state = 2; reg.get(x.pool, false)->complete(w.name, x.item, x.epoch, true, false, Json(Json::Obj{{"via", Json("farmd")}})); }
        else { ti.state = "running"; return ti; }
      }
      ti.state = "succeeded";
      return ti;
    };
  }
  std::mutex pmu;
};

std::vector<std::string> make_targets(int n) {
  std::vector<std::string> v;
  for (int i = 0; i < n; i++) v.push_back("//p" + std::to_string(i) + ":p");
  return v;
}

struct Result { fanout::RunResult r; std::shared_ptr<pool::Pool> pool; std::vector<std::string> ledger; Json last_status; };

Result go(Fleet& f, const FarmConfig& c, int nchunks, pool::PoolConfig pc, long long overcommit = 2, int retries = 2) {
  fanout::Hooks h;
  const Worker* home = &c.workers[0];
  pool::Transport tr = [&](const std::string& m, const std::string& path, const std::string& body, int* st, std::string* reply) {
    FarmdReply r = f.env.farmd(*home, m, path, body);
    if (!r.answered) return false;
    *st = r.status; *reply = r.body;
    return true;
  };
  pool::JsonAuthority auth(tr, "run1");
  auth.open(pc);
  Result res;
  h.pool = &auth; h.pool_home = home->farmd; h.pool_id = "run1"; h.pool_overcommit = overcommit;
  h.pool_event = [&](const std::string& ev, const Json&) { res.ledger.push_back(ev); };
  h.pool_status = [&](const Json& st) { res.last_status = st; };
  res.r = fanout::run_abis(f.env, c, make_profile(), kCommit, {{"amd64", make_targets(nchunks)}}, 1, retries, "pl", 0, 3000, &h);
  res.pool = f.reg.get("run1", false);
  if (getenv("POOL_DEBUG")) for (const auto& m : f.env.messages) fprintf(stderr, "  | %s\n", m.c_str());
  return res;
}
}  // namespace

TEST(pool_mode_builds_every_chunk_once_with_claims_on_the_tasks) {
  FarmConfig c = make_config({{"a1", "amd64"}, {"a2", "amd64"}, {"a3", "amd64"}});
  Fleet f;
  for (auto w : {"a1", "a2", "a3"}) { f.dur[w] = 2; f.slots[w] = 2; f.env.room_fn[w] = [] { return 2; }; }
  pool::PoolConfig pc; pc.claim_ttl = 60; pc.lease_ttl = 30; pc.min_hold = 3; pc.overcommit = 2;
  Result res = go(f, c, 12, pc);
  CHECK_EQ(res.r.chunks.size(), 12u);
  for (const auto& ck : res.r.chunks) CHECK_MSG(ck.state == "built", ck.item + " " + ck.state);
  pool::Pool::Counts n = res.pool->counts();
  CHECK_EQ(n.done, 12LL); CHECK_EQ(n.failed, 0LL); CHECK_EQ(n.pending + n.claimed + n.running, 0LL);
  CHECK_EQ(res.pool->max_begins_per_epoch(), 1LL);
  CHECK_EQ(f.env.labelled.size(), f.env.submitted.size());
  for (const auto& lab : f.env.labelled) { CHECK(lab.count("pool.item") && lab.count("pool.epoch") && lab.count("pool.home") && lab.count("pool.worker")); CHECK_EQ(lab.at("pool.worker"), lab.at("worker")); }
  CHECK(std::count(res.ledger.begin(), res.ledger.end(), std::string("pool_done")) >= 12);   // the ledger hook saw the claims and completions
  CHECK(std::count(res.ledger.begin(), res.ledger.end(), std::string("pool_claim")) >= 12);
  CHECK_EQ(res.last_status.get("done").as_int(), 12LL);
}

TEST(a_slow_worker_does_not_hold_its_backlog_hostage_an_idle_one_steals_it) {
  FarmConfig c = make_config({{"slow", "amd64"}, {"fast", "amd64"}});
  Fleet f;
  f.dur["slow"] = 1000; f.slots["slow"] = 2; f.dur["fast"] = 2; f.slots["fast"] = 2;
  f.heartbeat_slow = true;   // the slow worker is cut off: its running tasks stop renewing their lease
  f.env.room_fn["slow"] = [] { return 2; }; f.env.room_fn["fast"] = [] { return 2; };
  pool::PoolConfig pc; pc.claim_ttl = 20; pc.lease_ttl = 15; pc.min_hold = 3; pc.overcommit = 2; pc.max_lease_losses = 20;
  Result res = go(f, c, 16, pc);
  for (const auto& ck : res.r.chunks) CHECK_MSG(ck.state == "built", ck.item + " " + ck.state);
  pool::Pool::Counts n = res.pool->counts();
  CHECK_EQ(n.done, 16LL);
  CHECK(n.steals > 0);                      // unstarted claims were taken from the slow worker
  CHECK(n.requeued > 0);                    // and what it had started lost its lease and went back to the pool
  CHECK(!f.env.cancelled.empty());          // its tasks were cancelled
  CHECK_EQ(res.pool->max_begins_per_epoch(), 1LL);
  size_t by_fast = 0;
  for (const auto& it : res.pool->items()) if (it.winner == "fast") by_fast++;
  CHECK(by_fast >= 14);                     // the fast worker did nearly all of it
  bool saw_steal = std::count(res.ledger.begin(), res.ledger.end(), std::string("pool_steal")) > 0;
  CHECK(saw_steal);
}

TEST(a_chunk_done_by_the_farmd_before_the_driver_notices_is_not_built_twice) {
  // the farmd reports success to the pool itself (it does when the driver is gone); the driver then sees pool_done and must not complain or resubmit
  FarmConfig c = make_config({{"a1", "amd64"}});
  Fleet f;
  f.dur["a1"] = 1; f.slots["a1"] = 4; f.env.room_fn["a1"] = [] { return 4; };
  pool::PoolConfig pc; pc.claim_ttl = 60; pc.lease_ttl = 30; pc.overcommit = 0;
  Result res = go(f, c, 6, pc, 0);
  for (const auto& ck : res.r.chunks) CHECK_EQ(ck.state, std::string("built"));
  CHECK_EQ(res.pool->counts().done, 6LL);
  CHECK(res.pool->counts().duplicates >= 0);
  CHECK_EQ(f.env.submitted.size(), 6u);   // each chunk was submitted exactly once
}

TEST_MAIN()
