// SPDX-License-Identifier: BSD-2-Clause
// The farmd-fleet model: events, snapshots, health semantics, builds, filters and redaction. No sockets; a fake clock.
#include "fleet_model.hpp"
#include "testing.hpp"

using namespace farmd;

namespace {

double g_now = 1000;

struct TM : FleetModel {
  TM() {
    clock = [] { return g_now; };
    g_now = 1000;
    std::vector<WorkerEntry> n;
    for (const char* x : {"a", "b"}) { WorkerEntry e; e.name = x; e.endpoint = std::string("http://") + x + ":1"; n.push_back(e); }
    std::vector<std::string> added, removed;
    set_nodes(n, {}, &added, &removed);
  }
};

Json env(long long seq, const char* type, Json data, double time = 0) {
  Json e = Json::object();
  e["seq"] = seq; e["type"] = type; e["data"] = data; e["time"] = time > 0 ? time : g_now; e["node"] = "x";
  return e;
}

Json task_data(const char* id, const char* kind, Json labels = Json::object()) {
  Json d = Json::object();
  d["id"] = id; d["kind"] = kind; d["labels"] = labels;
  return d;
}

const Json* find_worker(const Json& fleet, const std::string& name) {
  for (const auto& w : fleet.get("workers").arr()) if (w.get("name").str() == name) return &w;
  return nullptr;
}

}  // namespace

TEST(task_lifecycle_from_events) {
  TM m;
  CHECK(m.on_event("a", "task.queued", env(1, "task.queued", task_data("t1", "bazel", Json(Json::Obj{{"build", Json("ports")}})))));
  CHECK_EQ(m.tasks_json({{"state", "queued"}}).get("total").as_int(), 1);
  g_now = 1010;
  m.on_event("a", "task.started", env(2, "task.started", task_data("t1", "bazel")));
  Json t = m.tasks_json({}).get("tasks").arr()[0];
  CHECK_EQ(t.get("state").str(), "running");
  g_now = 1070;
  Json fin = task_data("t1", "bazel");
  fin["state"] = "succeeded"; fin["exit_code"] = 0; fin["wall_seconds"] = 60.0;
  m.on_event("a", "task.finished", env(3, "task.finished", fin));
  t = m.tasks_json({}).get("tasks").arr()[0];
  CHECK_EQ(t.get("state").str(), "succeeded");
  CHECK_EQ(t.get("duration").as_int(), 60);
  CHECK_EQ(t.get("labels").get("build").str(), "ports");   // an event that carries no labels would not erase them
  CHECK_EQ(t.get("exit_code").as_int(), 0);
}

TEST(old_news_never_regresses_a_task) {
  TM m;
  Json fin = task_data("t1", "bazel");
  fin["state"] = "failed"; fin["error"] = "boom";
  m.on_event("a", "task.finished", env(5, "task.finished", fin));
  // a snapshot taken before the finish says it is still running
  Json active = Json::array();
  active.push(Json(Json::Obj{{"id", Json("t1")}, {"kind", Json("bazel")}, {"state", Json("running")}, {"args", Json(Json::Arr{Json("build"), Json("//x")})}}));
  m.on_snapshot("a", Json::object(), Json(), active, Json::array(), 900);
  Json t = m.tasks_json({}).get("tasks").arr()[0];
  CHECK_EQ(t.get("state").str(), "failed");
  CHECK_EQ(t.get("args").arr().size(), 2u);   // but the arguments it brought are kept
}

TEST(duplicate_and_replayed_events_are_ignored) {
  TM m;
  CHECK(m.on_event("a", "task.queued", env(7, "task.queued", task_data("t1", "bazel"))));
  CHECK(!m.on_event("a", "task.queued", env(7, "task.queued", task_data("t2", "bazel"))));
  CHECK(!m.on_event("a", "task.queued", env(6, "task.queued", task_data("t3", "bazel"))));
  CHECK_EQ(m.tasks_json({}).get("total").as_int(), 1);
  CHECK_EQ(m.seq_of("a"), 7);
  // a gap in the numbers (events the subscriber may not see) is fine: only "greater" matters
  CHECK(m.on_event("a", "task.queued", env(20, "task.queued", task_data("t4", "bazel"))));
  CHECK_EQ(m.tasks_json({}).get("total").as_int(), 2);
}

TEST(malformed_events_are_counted_not_applied) {
  TM m;
  m.on_event("a", "task.queued", Json(Json::Obj{{"type", Json("task.queued")}}));      // no seq, no data
  m.on_event("a", "task.queued", env(1, "task.queued", Json(Json::Obj{{"kind", Json("x")}})));   // no id
  m.on_event("a", "task.bogus", env(2, "task.bogus", task_data("t1", "x")));
  m.count_malformed("a");
  CHECK_EQ(m.tasks_json({}).get("total").as_int(), 0);
  CHECK_EQ(m.fleet_json().get("workers").arr()[0].get("stream").get("malformed").as_int(), 4);
  CHECK(m.on_event("a", "task.queued", env(3, "task.queued", task_data("ok", "x"))));   // and the stream goes on
  CHECK_EQ(m.tasks_json({}).get("total").as_int(), 1);
}

TEST(hello_epoch_change_and_gap_request_a_resync) {
  TM m;
  CHECK(m.take_resync("a"));   // new nodes start unsynchronised
  CHECK(!m.take_resync("a"));
  CHECK(!m.on_hello("a", Json(Json::Obj{{"epoch", Json(11)}, {"last", Json(5)}})));
  m.on_event("a", "task.queued", env(9, "task.queued", task_data("t1", "x")));
  CHECK(!m.on_hello("a", Json(Json::Obj{{"epoch", Json(11)}, {"last", Json(9)}})));   // same process
  CHECK(m.on_hello("a", Json(Json::Obj{{"epoch", Json(12)}, {"last", Json(1)}})));    // restarted
  CHECK_EQ(m.seq_of("a"), 1);   // numbering starts again; what the snapshot covers is up to its `last`
  CHECK(m.take_resync("a"));
  m.on_event("a", "task.queued", env(2, "task.queued", task_data("t2", "x")));
  CHECK_EQ(m.seq_of("a"), 2);
  m.on_gap("a", Json(Json::Obj{{"requested", Json(2)}, {"oldest", Json(100)}, {"last", Json(150)}, {"reset", Json(false)}}));
  CHECK(m.take_resync("a"));
  CHECK(m.on_event("a", "task.queued", env(100, "task.queued", task_data("t3", "x"))));   // the replay from `oldest` is accepted
}

TEST(snapshot_replaces_active_and_keeps_fresh_events) {
  TM m;
  g_now = 1000;
  m.on_event("a", "task.queued", env(1, "task.queued", task_data("gone", "x")));
  g_now = 1100;
  m.on_event("a", "task.queued", env(2, "task.queued", task_data("fresh", "x")));
  Json active = Json::array();
  active.push(Json(Json::Obj{{"id", Json("listed")}, {"kind", Json("x")}, {"state", Json("running")}}));
  // the snapshot was taken at 1050: "gone" is older than it and not listed (it ended), "fresh" arrived after it
  m.on_snapshot("a", Json::object(), Json(), active, Json::array(), 1050);
  Json all = m.tasks_json({});
  CHECK_EQ(all.get("total").as_int(), 2);
  CHECK_EQ(m.tasks_json({{"q", "gone"}}).get("total").as_int(), 0);
  CHECK_EQ(m.tasks_json({{"q", "fresh"}}).get("total").as_int(), 1);
  // finished lists not fetched: the vanished task is shown as ended, not silently dropped
  g_now = 1200;
  m.on_snapshot("a", Json::object(), Json(), Json::array(), Json(), 1150);
  CHECK_EQ(m.tasks_json({{"state", "ended"}}).get("total").as_int(), 2);
}

TEST(health_semantics) {
  TM m;
  auto health = [&](const char* n) { return find_worker(m.fleet_json(), n)->get("health").str(); };
  CHECK_EQ(health("a"), "connecting");
  Json st = Json(Json::Obj{{"accepting", Json("run")}, {"running", Json(1)}, {"max_running", Json(4)}});
  m.on_snapshot("a", st, Json(), Json::array(), Json::array(), g_now);
  CHECK_EQ(health("a"), "polling");
  m.on_stream("a", true);
  CHECK_EQ(health("a"), "live");
  g_now += 20;   // nothing for 20 s: stale, row keeps its data
  CHECK_EQ(health("a"), "stale");
  CHECK_EQ(find_worker(m.fleet_json(), "a")->get("status").get("running").as_int(), 1);
  m.on_failure("a", "timeout");
  g_now += 5;
  CHECK_EQ(health("a"), "stale");
  m.on_failure("a", "timeout"); m.on_failure("a", "timeout");
  g_now += 40;
  CHECK_EQ(health("a"), "unreachable");
  m.on_snapshot("a", st, Json(), Json::array(), Json::array(), g_now);   // one success clears it
  CHECK_EQ(health("a"), "live");
  // a node that never answered: connecting until it has failed long enough
  m.on_failure("b", "refused");
  CHECK_EQ(health("b"), "connecting");
  m.on_failure("b", "refused"); m.on_failure("b", "refused");
  g_now += 31;
  CHECK_EQ(health("b"), "unreachable");
}

TEST(admission_states_and_node_status_samples) {
  TM m;
  Json u = Json(Json::Obj{{"cpu", Json(0.95)}, {"mem", Json(0.1)}, {"io", Json(0.1)}});
  m.on_snapshot("a", Json(Json::Obj{{"accepting", Json("run")}, {"utilization", u}}), Json(), Json::array(), Json::array(), g_now);
  auto adm = [&] { return find_worker(m.fleet_json(), "a")->get("admission").str(); };
  CHECK_EQ(adm(), "busy");
  // node.status carries instantaneous values; a 1-minute mean is kept here
  for (int i = 0; i < 6; i++) {
    g_now += 10;
    Json d = Json(Json::Obj{{"accepting", Json("reject")}, {"running", Json(2)}, {"utilization", Json(Json::Obj{{"cpu", Json(0.2)}, {"mem", Json(0.2)}, {"io", Json(0.2)}})}});
    m.on_event("a", "node.status", env(i + 1, "node.status", d));
  }
  CHECK_EQ(adm(), "accepting");   // refusing for 50 s only, and the 1-minute mean has come down
  g_now += 15;
  m.on_event("a", "node.status", env(10, "node.status", Json(Json::Obj{{"accepting", Json("reject")}, {"utilization", Json(Json::Obj{{"cpu", Json(0.2)}})}})));
  CHECK_EQ(adm(), "overloaded");   // refusing for 65 s: sustained
  Json w = m.worker_json("a");
  CHECK(w.get("samples").arr().size() >= 7u);
  m.on_event("a", "node.drain", env(11, "node.drain", Json(Json::Obj{{"draining", Json(true)}})));
  CHECK_EQ(find_worker(m.fleet_json(), "a")->get("admission").str(), "draining");
  CHECK(m.worker_json("nope").is_null());
}

TEST(builds_from_labels_and_published_progress) {
  TM m;
  Json caps = Json(Json::Obj{{"arch", Json("x86_64")}, {"farmd_version", Json("1.7.5")}});
  m.on_snapshot("a", Json::object(), caps, Json::array(), Json::array(), g_now);
  Json lab = Json(Json::Obj{{"build", Json("ports-1")}, {"root", Json("//pkgs/a")}});
  m.on_event("a", "task.queued", env(1, "task.queued", task_data("t1", "bazel", lab)));
  Json fin = task_data("t2", "bazel", Json(Json::Obj{{"build", Json("ports-1")}, {"root", Json("//pkgs/b")}, {"abi", Json("aarch64")}}));
  fin["state"] = "failed"; fin["error"] = "compile error";
  m.on_event("a", "task.finished", env(2, "task.finished", fin));
  Json b = m.build_json("ports-1");
  CHECK_EQ(b.get("state").str(), "running");
  CHECK_EQ(b.get("tasks").get("queued").as_int(), 1);
  CHECK_EQ(b.get("abis").get("amd64").get("total").as_int(), 1);        // the worker's ABI
  CHECK_EQ(b.get("abis").get("aarch64").get("failed").as_int(), 1);     // the label's ABI
  CHECK_EQ(b.get("failed_roots").arr().size(), 1u);
  CHECK_EQ(b.get("failed_roots").arr()[0].get("root").str(), "//pkgs/b");
  std::string err;
  CHECK(!m.publish_build("bad name!", Json::object(), &err));
  CHECK(!m.publish_build("p", Json(Json::Obj{{"state", Json("weird")}}), &err));
  Json pub = Json(Json::Obj{{"state", Json("running")}, {"abi", Json("amd64")}, {"total", Json(1200)}, {"done", Json(300)}, {"failed", Json(Json::Arr{Json("//pkgs/zlib"), Json("//pkgs/token=abc")})}});
  CHECK(m.publish_build("rel-1", pub, &err));
  b = m.build_json("rel-1");
  CHECK_EQ(b.get("abis").get("amd64").get("total").as_int(), 1200);
  CHECK_EQ(b.get("failed_roots").arr().size(), 2u);
  CHECK(b.get("failed_roots").arr()[1].get("root").str().find("abc") == std::string::npos);   // redacted
  CHECK(m.publish_build("rel-1", Json(Json::Obj{{"done", Json(400)}}), &err));   // an update replaces only what it sends
  CHECK_EQ(m.build_json("rel-1").get("abis").get("amd64").get("done").as_int(), 400);
  CHECK_EQ(m.build_json("rel-1").get("abis").get("amd64").get("total").as_int(), 1200);
  CHECK(m.publish_build("rel-1", Json(Json::Obj{{"state", Json("done")}}), &err));
  CHECK_EQ(m.build_json("rel-1").get("state").str(), "done");
  CHECK_EQ(m.builds_json().get("builds").arr()[0].get("name").str(), "ports-1");   // running builds first
  CHECK(m.delete_build("rel-1"));
  CHECK(m.build_json("rel-1").is_null());
  g_now += 90000;
  CHECK(m.publish_build("x", Json::object(), &err));   // old published builds are dropped at the next publish
}

TEST(tasks_alone_never_say_a_build_is_done) {
  TM m;
  Json caps = Json(Json::Obj{{"arch", Json("x86_64")}, {"farmd_version", Json("1.7.5")}});
  m.on_snapshot("a", Json::object(), caps, Json::array(), Json::array(), g_now);
  auto end = [&](int seq, const char* id, const char* build, const char* state) {
    Json t = task_data(id, "bazel", Json(Json::Obj{{"build", Json(build)}}));
    t["state"] = state;
    m.on_event("a", "task.finished", env(seq, "task.finished", t));
  };
  end(1, "c1", "release-6be7275130c0", "cancelled");
  end(2, "s1", "gate2-amd64-20261231-010722", "succeeded");
  end(3, "m1", "mixed", "succeeded");
  end(4, "m2", "mixed", "cancelled");
  CHECK_EQ(m.build_json("release-6be7275130c0").get("state").str(), "cancelled");
  CHECK_EQ(m.build_json("mixed").get("state").str(), "cancelled");
  CHECK_EQ(m.build_json("gate2-amd64-20261231-010722").get("state").str(), "no tasks running");   // between two chunks, or over: not known
}

TEST(filters_redaction_and_bounds) {
  TM m;
  Json active = Json::array();
  Json t = Json(Json::Obj{{"id", Json("t1")}, {"kind", Json("bazel")}, {"state", Json("running")},
                          {"args", Json(Json::Arr{Json("build"), Json("--token"), Json("hunter2"), Json("//x")})},
                          {"labels", Json(Json::Obj{{"owner", Json("me")}, {"api_key", Json("s3cr3t")}})}});
  active.push(t);
  m.on_snapshot("a", Json::object(), Json(), active, Json::array(), g_now);
  Json r = m.tasks_json({{"label", "owner=me"}});
  CHECK_EQ(r.get("total").as_int(), 1);
  CHECK_EQ(r.get("tasks").arr()[0].get("args").arr()[2].str(), "***");
  CHECK_EQ(r.get("tasks").arr()[0].get("labels").get("api_key").str(), "***");
  CHECK_EQ(m.tasks_json({{"label", "owner=you"}}).get("total").as_int(), 0);
  CHECK_EQ(m.tasks_json({{"worker", "b"}}).get("total").as_int(), 0);
  CHECK_EQ(m.tasks_json({{"kind", "bazel"}, {"state", "active"}}).get("total").as_int(), 1);
  CHECK_EQ(m.tasks_json({{"q", "hunter2"}}).get("total").as_int(), 0);
  FleetPolicy p;
  p.finished_per_node = 5;
  FleetModel small(p);
  small.clock = [] { return g_now; };
  std::vector<WorkerEntry> n(1);
  n[0].name = "a"; n[0].endpoint = "http://a:1";
  small.set_nodes(n, {}, nullptr, nullptr);
  for (int i = 0; i < 20; i++) {
    std::string id = "t" + std::to_string(i);
    Json d = task_data(id.c_str(), "x");
    d["state"] = "succeeded";
    small.on_event("a", "task.finished", env(i + 1, "task.finished", d, 1000 + i));
  }
  CHECK_EQ(small.tasks_json({}).get("total").as_int(), 5);   // bounded: the oldest finished are dropped
}

TEST(node_set_changes_and_moves) {
  TM m;
  m.on_event("a", "task.queued", env(1, "task.queued", task_data("t1", "x")));
  std::vector<WorkerEntry> n(2);
  n[0].name = "a"; n[0].endpoint = "http://a:2";   // moved
  n[1].name = "c"; n[1].endpoint = "http://c:1";   // new; b is gone
  std::vector<std::string> added, removed;
  m.set_nodes(n, {{"c", "mesh"}}, &added, &removed);
  CHECK_EQ(added.size(), 2u);     // c, and a again (restart its connection)
  CHECK_EQ(removed.size(), 2u);   // b, and a
  CHECK(m.worker_json("b").is_null());
  CHECK_EQ(m.worker_json("c").get("source").str(), "mesh");
  CHECK_EQ(m.seq_of("a"), -1);
  std::string txt = m.metrics_text();
  CHECK(txt.find("farmd_fleet_workers{health=\"connecting\"} 2") != std::string::npos);
}

TEST_MAIN()
