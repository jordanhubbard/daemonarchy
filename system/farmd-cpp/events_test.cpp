// SPDX-License-Identifier: BSD-2-Clause
// The event bus: ordering, replay from the ring, gaps, visibility, type filters, SSE framing, the stream limit and a slow subscriber.
#include <unistd.h>

#include <atomic>
#include <chrono>
#include <mutex>
#include <thread>

#include "events.hpp"
#include "testing.hpp"

using namespace farmd;

namespace {
Json d(const char* id) { return Json(Json::Obj{{"id", Json(id)}}); }
EventBus::Who alice() { return {"alice", false}; }
EventBus::Who admin() { return {"admin", true}; }
size_t count(const Json& r, const char* type) { size_t n = 0; for (const Json& e : r.get("events").arr()) if (e.get("type").str() == type) n++; return n; }
}  // namespace

TEST(events_are_numbered_in_order_and_replayed_after_a_position) {
  EventBus b("n1");
  long long s1 = b.publish("task.queued", "alice", d("a")), s2 = b.publish("task.started", "alice", d("a")), s3 = b.publish("task.finished", "alice", d("a"));
  CHECK_EQ(s2, s1 + 1); CHECK_EQ(s3, s2 + 1);
  Json r = b.read(alice(), s1, 0, 100, "");
  CHECK_EQ(r.get("events").arr().size(), size_t(2));
  CHECK_EQ(r.get("events").arr()[0].get("type").str(), std::string("task.started"));
  CHECK_EQ(r.get("events").arr()[1].get("seq").as_int(), s3);
  CHECK_EQ(r.get("events").arr()[0].get("node").str(), std::string("n1"));
  CHECK_EQ(r.get("last").as_int(), s3);
  CHECK(!r.get("epoch").str().empty());
  CHECK(b.read(alice(), -1, 0, 100, "").get("events").arr().empty());   // from now: nothing, just the position
  CHECK_EQ(b.read(alice(), -1, 0, 100, "").get("last").as_int(), s3);
}

TEST(a_client_sees_its_own_task_events_and_every_node_event_and_an_admin_sees_all) {
  EventBus b("n1");
  b.publish("task.finished", "bob", d("x"));
  b.publish("task.finished", "alice", d("y"));
  b.publish("node.status", "", Json::object());
  Json a = b.read(alice(), 0, 0, 100, "");
  CHECK_EQ(a.get("events").arr().size(), size_t(2));
  CHECK_EQ(count(a, "node.status"), size_t(1));
  CHECK_EQ(b.read(admin(), 0, 0, 100, "").get("events").arr().size(), size_t(3));
}

TEST(type_filters_match_a_name_or_a_family_prefix) {
  EventBus b("n1");
  b.publish("task.queued", "alice", d("x")); b.publish("node.status", "", Json::object()); b.publish("node.drain", "", Json::object());
  CHECK_EQ(b.read(alice(), 0, 0, 100, "task.").get("events").arr().size(), size_t(1));
  CHECK_EQ(b.read(alice(), 0, 0, 100, "node.drain,task.queued").get("events").arr().size(), size_t(2));
  CHECK_EQ(b.read(alice(), 0, 0, 100, "node.stat").get("events").arr().size(), size_t(0));   // no partial match without the dot
}

TEST(a_position_older_than_the_ring_or_from_another_process_gets_a_gap_event_then_the_replay) {
  EventBus b("n1", 4);
  for (int i = 0; i < 10; i++) b.publish("node.status", "", Json::object());
  Json r = b.read(alice(), 2, 0, 100, "task.");   // the gap is sent whatever the filter says
  CHECK_EQ(r.get("events").arr()[0].get("type").str(), std::string("stream.gap"));
  CHECK_EQ(r.get("events").arr()[0].get("data").get("oldest").as_int(), 7);
  CHECK(!r.get("events").arr()[0].get("data").get("reset").as_bool());
  Json all = b.read(alice(), 2, 0, 100, "");
  CHECK_EQ(all.get("events").arr().size(), size_t(5));   // the gap and the four the ring still holds
  Json rs = b.read(alice(), 99, 0, 100, "");             // after a restart the subscriber's position is ahead of this process
  CHECK(rs.get("events").arr()[0].get("data").get("reset").as_bool());
}

TEST(a_long_poll_returns_when_an_event_arrives_and_not_before) {
  EventBus b("n1");
  std::thread t([&] { usleep(200000); b.publish("task.finished", "alice", d("z")); });
  auto t0 = std::chrono::steady_clock::now();
  Json r = b.read(alice(), b.last(), 20, 100, "");
  double s = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
  t.join();
  CHECK_EQ(r.get("events").arr().size(), size_t(1));
  CHECK(s > 0.1 && s < 5);
  Json none = b.read(alice(), b.last(), 0.3, 100, "");
  CHECK(none.get("events").arr().empty());
}

TEST(the_stream_writes_hello_the_replay_and_live_events_as_sse_and_pings_when_idle) {
  EventBus b("n1");
  b.publish("task.queued", "alice", d("a"));
  b.publish("task.finished", "bob", d("hidden"));
  std::mutex m;
  std::string got;
  std::atomic<bool> done{false};
  std::thread t([&] {
    b.stream(alice(), 0, "", [&](const std::string& s) { std::lock_guard<std::mutex> l(m); got += s; return !done.load(); }, 0.2);
  });
  usleep(100000);
  b.publish("node.drain", "", Json(Json::Obj{{"draining", Json(true)}}));
  usleep(700000);   // long enough for a ping
  done = true;
  b.publish("node.status", "", Json::object());   // wakes the writer, which then sees the peer gone
  t.join();
  std::lock_guard<std::mutex> l(m);
  CHECK(got.rfind("event: hello\n", 0) == 0);
  CHECK(got.find("id: 1\nevent: task.queued\ndata: {") != std::string::npos);
  CHECK(got.find("hidden") == std::string::npos);                         // another client's task
  CHECK(got.find("event: node.drain") != std::string::npos);
  CHECK(got.find(": ping\n\n") != std::string::npos);
  CHECK_EQ(b.open_streams(), 0);
}

TEST(stream_limit_and_shutdown) {
  EventBus b("n1");
  std::vector<std::thread> ts;
  std::atomic<int> started{0};
  for (int i = 0; i < EventBus::kMaxStreams; i++) ts.emplace_back([&] { started++; b.stream(admin(), -1, "", [](const std::string&) { return true; }, 5); });
  while (started < EventBus::kMaxStreams || b.open_streams() < EventBus::kMaxStreams) usleep(10000);
  CHECK(!b.stream(admin(), -1, "", [](const std::string&) { return true; }));   // the 65th is refused with nothing written
  b.shutdown();
  for (auto& t : ts) t.join();
  CHECK_EQ(b.open_streams(), 0);
}

TEST_MAIN()
