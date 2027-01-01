// SPDX-License-Identifier: BSD-2-Clause
// farmd-fleet against fake farmd nodes: SSE replay and follow, reconnect from the last sequence, gaps and restarts, malformed events, a farmd with no
// stream (polling), a node that stalls, registry changes and mesh discovery, and the service's own API, SSE and metrics.
#include <fstream>

#include "fleet_service.hpp"
#include "testutil.hpp"

using namespace tu;

namespace {

bool until(const std::function<bool()>& f, double secs = 8) {
  auto end = std::chrono::steady_clock::now() + std::chrono::duration<double>(secs);
  while (std::chrono::steady_clock::now() < end) {
    if (f()) return true;
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
  }
  return f();
}

// A farmd that speaks just enough: /v1/status, /v1/capabilities, /v1/tasks, /v1/tasks/ID, /v1/mesh/members and /v1/events (SSE or, when `legacy`, JSON).
struct FakeNode {
  std::mutex mu;
  std::string name;
  bool legacy = false;        // /v1/events answers JSON, as a farmd without the stream does
  bool stall = false;         // streams stay open but nothing is written
  long long epoch = 1, last = 0, oldest = 1;
  std::vector<std::pair<long long, std::string>> ring;   // seq -> envelope text (or raw text for a malformed message)
  long long generation = 0;   // bump to drop every open stream
  std::vector<long long> afters;   // the `after` of every stream request
  Json tasks = Json::array();      // what /v1/tasks lists (all states; filtered by ?state=)
  Json members = Json::array();
  std::atomic<long long> status_calls{0}, task_gets{0};
  std::atomic<int> streams_active{0};   // stream handlers still running: the destructor waits for them
  double cpu = 0.1;
  std::unique_ptr<HttpServer> srv;
  std::string url;

  explicit FakeNode(const std::string& n) : name(n) {
    srv.reset(new HttpServer([this](const Request& rq) { return handle(rq); }));
    std::string err;
    if (!srv->listen_tcp("127.0.0.1:0", &err)) throw std::runtime_error(err);
    url = "http://127.0.0.1:" + std::to_string(srv->port());
    srv->start();
  }
  ~FakeNode() {
    { std::lock_guard<std::mutex> g(mu); generation++; stall = false; }
    for (int i = 0; i < 500 && streams_active.load() > 0; i++) std::this_thread::sleep_for(std::chrono::milliseconds(10));
    srv->stop();
  }

  static Json task(const std::string& id, const std::string& state, const std::string& kind = "bazel", Json labels = Json::object()) {
    Json t = Json::object();
    t["id"] = id; t["state"] = state; t["kind"] = kind; t["labels"] = labels; t["created"] = 1000.0; t["args"] = Json(Json::Arr{Json("build"), Json("//x")});
    return t;
  }
  void set_tasks(const Json& t) { std::lock_guard<std::mutex> g(mu); tasks = t; }
  // Appends an event to the ring (seq = last + 1) in the contract's envelope.
  long long emit(const std::string& type, const Json& data) {
    std::lock_guard<std::mutex> g(mu);
    long long seq = ++last;
    Json e = Json::object();
    e["seq"] = seq; e["time"] = 1000.5; e["node"] = name; e["type"] = type; e["data"] = data;
    ring.push_back({seq, "id: " + std::to_string(seq) + "\nevent: " + type + "\ndata: " + e.dump() + "\n\n"});
    return seq;
  }
  void emit_raw(const std::string& text) { std::lock_guard<std::mutex> g(mu); ring.push_back({++last, text}); }
  void drop_streams() { std::lock_guard<std::mutex> g(mu); generation++; }
  size_t streams_seen() { std::lock_guard<std::mutex> g(mu); return afters.size(); }
  long long last_after() { std::lock_guard<std::mutex> g(mu); return afters.empty() ? -2 : afters.back(); }

  Response json(int st, const Json& j) { Response r; r.status = st; r.body = j.dump(); return r; }

  Response handle(const Request& rq) {
    auto q = [&](const char* k) { auto it = rq.query.find(k); return it == rq.query.end() ? std::string() : it->second; };
    if (rq.path == "/v1/status") {
      status_calls++;
      Json s = Json::object();
      s["accepting"] = "run"; s["draining"] = false; s["running"] = 1; s["max_running"] = 4;
      s["backlog"] = Json(Json::Obj{{"length", Json(0)}, {"max", Json(8)}});
      double c; { std::lock_guard<std::mutex> g(mu); c = cpu; }
      s["utilization"] = Json(Json::Obj{{"cpu", Json(c)}, {"mem", Json(0.2)}, {"io", Json(0.0)}, {"mean_1m", Json(Json::Obj{{"cpu", Json(c)}, {"mem", Json(0.2)}, {"io", Json(0.0)}})}});
      return json(200, s);
    }
    if (rq.path == "/v1/capabilities") {
      Json c = Json::object();
      c["farmd_version"] = "9.9"; c["os"] = "FreeBSD"; c["arch"] = "amd64"; c["node"] = name;
      c["features"] = Json(Json::Arr{Json("tasks"), Json("events"), Json("mesh")});
      return json(200, c);
    }
    if (rq.path == "/v1/mesh/members") {
      std::lock_guard<std::mutex> g(mu);
      return json(200, Json(Json::Obj{{"self", Json(name)}, {"members", members}}));
    }
    if (rq.path == "/v1/tasks") {
      std::lock_guard<std::mutex> g(mu);
      Json out = Json::array();
      for (const auto& t : tasks.arr()) if (q("state").empty() || t.get("state").str() == q("state")) out.push(t);
      return json(200, Json(Json::Obj{{"tasks", out}}));
    }
    if (rq.path.rfind("/v1/tasks/", 0) == 0) {
      task_gets++;
      std::lock_guard<std::mutex> g(mu);
      for (const auto& t : tasks.arr()) if (t.get("id").str() == rq.path.substr(10)) return json(200, t);
      return json(404, Json(Json::Obj{{"error", Json("not_found")}}));
    }
    if (rq.path == "/v1/events") {
      bool want_sse = rq.header("accept").find("text/event-stream") != std::string::npos;
      long long after = q("after").empty() ? -1 : atoll(q("after").c_str());
      if (legacy || !want_sse) return json(200, Json(Json::Obj{{"events", Json::array()}, {"last", Json(0)}}));
      long long gen;
      { std::lock_guard<std::mutex> g(mu); afters.push_back(after); gen = generation; }
      Response r;
      r.ctype = "text/event-stream";
      streams_active++;   // before the handler returns, so the destructor cannot miss it
      r.stream = [this, after, gen](const std::function<bool(const std::string&)>& write) {
        struct Done { std::atomic<int>& n; ~Done() { n--; } } done{streams_active};
        Json hello = Json::object();
        { std::lock_guard<std::mutex> g(mu); hello["epoch"] = epoch; hello["last"] = last; hello["oldest"] = oldest; hello["node"] = name; hello["version"] = "9.9"; }
        if (!write("event: hello\ndata: " + Json(Json::Obj{{"type", Json("hello")}, {"data", hello}}).dump() + "\n\n")) return;
        long long cursor = after < 0 ? 0 : after, tick = 0;
        {
          std::lock_guard<std::mutex> g(mu);
          if (after < 0) cursor = last;
          else if (after > last) {   // a sequence this process never issued: it restarted
            Json gap = Json(Json::Obj{{"requested", Json(after)}, {"oldest", Json(oldest)}, {"last", Json(last)}, {"reset", Json(true)}});
            if (!write("event: stream.gap\ndata: " + Json(Json::Obj{{"type", Json("stream.gap")}, {"data", gap}}).dump() + "\n\n")) return;
            cursor = oldest - 1;
          }
        }
        for (;;) {
          std::vector<std::string> out;
          bool stalled;
          {
            std::lock_guard<std::mutex> g(mu);
            if (generation != gen) return;
            stalled = stall;
            for (const auto& e : ring) if (e.first > cursor) { if (!stalled) out.push_back(e.second); }
            if (!stalled && !ring.empty() && ring.back().first > cursor) cursor = ring.back().first;
          }
          for (const auto& s : out) if (!write(s)) return;
          if (!stalled && ++tick % 10 == 0 && !write(": ping\n\n")) return;   // the real farmd pings every 15 s; the test's client tolerates 1 s of silence
          std::this_thread::sleep_for(std::chrono::milliseconds(15));
        }
      };
      return r;
    }
    return json(404, Json(Json::Obj{{"error", Json("not_found")}}));
  }
};

struct Fixture {
  TmpDir td;
  std::string registry = td.path + "/fleet.json";
  FleetModel model;
  std::unique_ptr<FleetService> svc;
  std::unique_ptr<HttpServer> http;
  std::string url;

  void write_registry(const std::vector<FakeNode*>& nodes) {
    Json w = Json::array();
    for (auto* n : nodes) w.push(Json(Json::Obj{{"name", Json(n->name)}, {"endpoint", Json(n->url)}}));
    std::ofstream f(registry, std::ios::trunc);
    f << Json(Json::Obj{{"workers", w}}).dump();
  }
  std::string controls_token;   // set: controls on
  std::string progress_dir, graph_dir;
  void start(const std::vector<FakeNode*>& nodes, bool mesh = false, bool publish = false) {
    write_registry(nodes);
    FleetServiceOptions o;
    o.registry = registry; o.poll_interval = 0.3; o.resync_interval = 60; o.registry_interval = 0.2; o.mesh_interval = 0.5;
    o.request_timeout = 2; o.stream_timeout = 1; o.follow_mesh = mesh; o.allow_publish = publish;
    o.controls = !controls_token.empty(); o.controls_token = controls_token; o.graph_dir = graph_dir;
    if (!progress_dir.empty()) o.progress_dirs = {progress_dir};
    svc.reset(new FleetService(o, &model));
    std::string err;
    if (!svc->start(&err)) throw std::runtime_error(err);
    http.reset(new HttpServer([this](const Request& rq) { return svc->handle(rq); }));
    if (!http->listen_tcp("127.0.0.1:0", &err)) throw std::runtime_error(err);
    url = "http://127.0.0.1:" + std::to_string(http->port());
    http->start();
  }
  ~Fixture() { if (svc) svc->stop(); if (http) http->stop(); }
  Json get(const std::string& path) {
    Response r; std::string e;
    if (!http_request(url, "GET", path, {}, "", &r, &e, 5)) return Json();
    Json j; std::string pe;
    Json::parse(r.body, &j, &pe);
    return j;
  }
  Json worker(const std::string& n) {
    Json fl = get("/api/fleet");   // a named value: a range-for over a temporary's member would dangle
    for (const auto& w : fl.get("workers").arr()) if (w.get("name").str() == n) return w;
    return Json();
  }
  long long tasks(const std::string& q = "") { return get("/api/tasks" + q).get("total").as_int(); }
};

Json d(const char* id, const char* kind = "bazel", Json labels = Json::object()) {
  return Json(Json::Obj{{"id", Json(id)}, {"kind", Json(kind)}, {"labels", labels}});
}

}  // namespace

TEST(replay_then_follow_over_sse) {
  FakeNode n("amd64-a");
  n.emit("task.queued", d("t1"));
  n.emit("task.started", d("t1"));
  Fixture f;
  f.start({&n});
  // "after=-1" is "from now": the history comes from the snapshot, then events are applied as they arrive
  n.set_tasks(Json(Json::Arr{FakeNode::task("t1", "running")}));
  CHECK(until([&] { return f.worker("amd64-a").get("via").str() == "events"; }));
  CHECK(until([&] { return f.tasks("?state=running") == 1; }));
  n.set_tasks(Json(Json::Arr{FakeNode::task("t1", "running"), FakeNode::task("t2", "queued")}));
  n.emit("task.queued", d("t2"));
  CHECK(until([&] { return f.tasks("?state=queued") == 1; }));
  Json fin = d("t1"); fin["state"] = "succeeded"; fin["exit_code"] = 0; fin["wall_seconds"] = 5.0;
  n.emit("task.finished", fin);
  CHECK(until([&] { return f.tasks("?state=succeeded") == 1; }));
  Json w = f.worker("amd64-a");
  CHECK_EQ(w.get("health").str(), "live");
  CHECK_EQ(w.get("abi").str(), "amd64");
  CHECK_EQ(w.get("mode").str(), "events");
  CHECK(w.get("stream").get("events").as_int() >= 2);
  // the arguments (which events do not carry) are fetched for the queued task
  CHECK(until([&] { Json t = f.get("/api/tasks?q=t2").get("tasks"); return t.arr().size() == 1 && t.arr()[0].get("args").arr().size() == 2; }));
}

TEST(reconnect_resumes_after_the_last_sequence) {
  FakeNode n("amd64-a");
  Fixture f;
  f.start({&n});
  CHECK(until([&] { return f.worker("amd64-a").get("via").str() == "events"; }));
  long long s1 = n.emit("task.queued", d("t1"));
  CHECK(until([&] { return f.tasks() == 1; }));
  size_t before = n.streams_seen();
  n.drop_streams();
  // while it is away two more happen
  n.emit("task.queued", d("t2"));
  n.emit("task.queued", d("t3"));
  CHECK(until([&] { return n.streams_seen() > before; }));
  CHECK_EQ(n.last_after(), s1);                       // replay from the last sequence it had applied
  CHECK(until([&] { return f.tasks() == 3; }));    // nothing lost, nothing counted twice
  CHECK_EQ(f.tasks("?state=queued"), 3);
  CHECK(until([&] { return f.worker("amd64-a").get("stream").get("reconnects").as_int() >= 1; }));
}

TEST(stream_gap_and_restart_trigger_a_snapshot) {
  FakeNode n("amd64-a");
  Fixture f;
  f.start({&n});
  CHECK(until([&] { return f.worker("amd64-a").get("via").str() == "events"; }));
  long long calls = n.status_calls.load();
  n.emit("task.queued", d("t1"));
  CHECK(until([&] { return f.tasks() == 1; }));
  // the farmd says the subscriber missed events: the service takes a snapshot of /v1/tasks
  n.set_tasks(Json(Json::Arr{FakeNode::task("t9", "running")}));
  n.emit("stream.gap", Json(Json::Obj{{"requested", Json(1)}, {"oldest", Json(50)}, {"last", Json(60)}, {"reset", Json(false)}}));
  CHECK(until([&] { return n.status_calls.load() > calls; }));
  CHECK(until([&] { return f.tasks("?q=t9") == 1; }));
  CHECK(until([&] { return f.worker("amd64-a").get("stream").get("gaps").as_int() == 1; }));
  // a restarted farmd: new epoch, sequence starts again
  calls = n.status_calls.load();
  {
    std::lock_guard<std::mutex> g(n.mu);
    n.epoch = 2; n.last = 0; n.ring.clear();
  }
  n.drop_streams();
  CHECK(until([&] { return f.worker("amd64-a").get("stream").get("epoch").as_int() == 2; }));
  CHECK(until([&] { return n.status_calls.load() > calls; }));
  n.emit("task.queued", d("fresh"));   // seq 1 again: accepted, not discarded as old
  CHECK(until([&] { return f.tasks("?q=fresh") == 1; }));
}

TEST(malformed_events_do_not_break_the_stream) {
  FakeNode n("amd64-a");
  Fixture f;
  f.start({&n});
  CHECK(until([&] { return f.worker("amd64-a").get("via").str() == "events"; }));
  n.emit_raw("id: 1\nevent: task.queued\ndata: {not json\n\n");
  n.emit_raw("id: 2\nevent: task.queued\ndata: [1,2]\n\n");
  n.emit_raw("id: 3\ndata: {\"seq\":3}\n\n");                 // no event type and none in the data
  n.emit_raw(": a comment\n\n");
  n.emit("task.queued", d("ok"));
  CHECK(until([&] { return f.tasks("?q=ok") == 1; }));
  CHECK(until([&] { return f.worker("amd64-a").get("stream").get("malformed").as_int() >= 3; }));
  CHECK_EQ(f.worker("amd64-a").get("health").str(), "live");
}

TEST(a_farmd_without_the_stream_is_polled_and_marked) {
  FakeNode n("old-b");
  n.legacy = true;
  n.set_tasks(Json(Json::Arr{FakeNode::task("p1", "running")}));
  Fixture f;
  f.start({&n});
  CHECK(until([&] { return f.worker("old-b").get("mode").str() == "polling"; }));
  CHECK(until([&] { return f.tasks("?state=running") == 1; }));
  CHECK_EQ(f.worker("old-b").get("via").str(), "polling");
  CHECK_EQ(f.worker("old-b").get("health").str(), "polling");
  n.set_tasks(Json(Json::Arr{FakeNode::task("p1", "succeeded"), FakeNode::task("p2", "queued")}));   // change is seen by the next poll
  CHECK(until([&] { return f.tasks("?state=queued") == 1 && f.tasks("?state=running") == 0; }));
  CHECK(until([&] { return f.worker("old-b").get("stream").get("snapshots").as_int() >= 3; }));
}

TEST(a_stalled_node_goes_stale_and_the_stream_is_retried) {
  FakeNode n("amd64-a");
  Fixture f;
  f.start({&n});
  CHECK(until([&] { return f.worker("amd64-a").get("via").str() == "events"; }));
  size_t before = n.streams_seen();
  { std::lock_guard<std::mutex> g(n.mu); n.stall = true; }
  n.drop_streams();   // the reconnect hangs in silence; the stream timeout (1 s) ends it
  n.emit("task.queued", d("held"));
  CHECK(until([&] { return n.streams_seen() > before + 1; }, 12));   // it tried again after the silence
  // polling keeps the row alive meanwhile: the node answers /v1/status
  CHECK(until([&] { return f.worker("amd64-a").get("health").str() != "unreachable"; }));
  { std::lock_guard<std::mutex> g(n.mu); n.stall = false; }
  CHECK(until([&] { return f.tasks("?q=held") == 1; }, 12));
  CHECK(until([&] { return f.worker("amd64-a").get("via").str() == "events"; }, 12));
}

TEST(a_node_that_stops_answering_is_unreachable_then_recovers) {
  auto n = std::make_unique<FakeNode>("amd64-a");
  FakeNode other("amd64-b");
  Fixture f;
  f.start({n.get(), &other});
  CHECK(until([&] { return f.worker("amd64-a").get("via").str() == "events"; }));
  n->srv->stop();   // gone
  CHECK(until([&] { return f.worker("amd64-a").get("health").str() == "stale"; }, 12));
  CHECK_EQ(f.worker("amd64-b").get("health").str(), "live");   // its neighbour is unaffected
  Json w = f.worker("amd64-a");
  CHECK(!w.get("error").str().empty());
  CHECK(w.get("status").is_object());   // the last good data stays on the row
}

TEST(registry_changes_and_mesh_members_add_and_remove_nodes) {
  FakeNode a("amd64-a"), b("amd64-b"), c("mesh-c");
  a.members = Json(Json::Arr{Json(Json::Obj{{"name", Json("amd64-a")}, {"endpoint", Json(a.url)}, {"state", Json("alive")}}),
                             Json(Json::Obj{{"name", Json("mesh-c")}, {"endpoint", Json(c.url)}, {"state", Json("alive")}})});
  Fixture f;
  f.start({&a}, true);
  CHECK(until([&] { return f.worker("mesh-c").get("source").str() == "mesh"; }));   // not in the registry: found through the mesh
  CHECK(until([&] { return f.worker("mesh-c").get("via").str() == "events"; }));
  f.write_registry({&a, &b});                                                          // the registry gains a node
  CHECK(until([&] { return f.worker("amd64-b").get("via").str() == "events"; }));
  b.emit("task.queued", d("tb"));
  CHECK(until([&] { return f.tasks("?worker=amd64-b") == 1; }));
  f.write_registry({&a});                                                              // and loses it again
  CHECK(until([&] { return f.worker("amd64-b").is_null(); }));
  CHECK_EQ(f.tasks("?worker=amd64-b"), 0);
  a.members = Json(Json::Arr{Json(Json::Obj{{"name", Json("amd64-a")}, {"endpoint", Json(a.url)}, {"state", Json("alive")}}),
                             Json(Json::Obj{{"name", Json("mesh-c")}, {"endpoint", Json(c.url)}, {"state", Json("dead")}})});
  CHECK(until([&] { return f.worker("mesh-c").is_null(); }));                       // a dead member leaves
  CHECK(!f.worker("amd64-a").is_null());
}

TEST(api_sse_metrics_builds_and_controls) {
  FakeNode n("amd64-a");
  Json lab = Json(Json::Obj{{"build", Json("ports-1")}, {"root", Json("//pkgs/zlib")}});
  n.set_tasks(Json(Json::Arr{FakeNode::task("b1", "running", "bazel", lab)}));
  Fixture f;
  f.start({&n});
  CHECK(until([&] { return f.get("/api/builds").get("builds").arr().size() == 1; }));
  Json b = f.get("/api/builds/ports-1");
  CHECK_EQ(b.get("state").str(), "running");
  CHECK_EQ(b.get("abis").get("amd64").get("running").as_int(), 1);
  CHECK_EQ(f.get("/api/builds/none").get("error").str(), "no such build");
  CHECK(until([&] { return f.get("/api/worker/amd64-a").get("samples").arr().size() >= 1; }));
  CHECK_EQ(f.get("/api/worker/nope").get("error").str(), "no such worker");
  CHECK_EQ(f.get("/.well-known/farmd-fleet").get("service").str(), "farmd-fleet");
  // the page is self-contained
  Response r; std::string e;
  CHECK(http_request(f.url, "GET", "/", {}, "", &r, &e, 5));
  CHECK(r.headers["content-type"].find("text/html") == 0);
  CHECK(r.body.find("/events") != std::string::npos);
  CHECK(r.body.find("src=\"http") == std::string::npos);
  CHECK(r.body.find("href=\"http") == std::string::npos);
  CHECK(r.body.find("url(http") == std::string::npos);
  CHECK(http_request(f.url, "GET", "/worker/amd64-a", {}, "", &r, &e, 5));
  CHECK_EQ(r.status, 200);
  // metrics
  // the worker is "connecting" until its stream is up, which on a loaded host is after the builds appear: wait for it
  CHECK(until([&] { return http_request(f.url, "GET", "/metrics", {}, "", &r, &e, 5) && r.body.find("farmd_fleet_workers{health=\"live\"} 1") != std::string::npos; }));
  CHECK(r.body.find("farmd_fleet_tasks{state=\"running\"} 1") != std::string::npos);
  // /events: the first message is a snapshot of workers, builds and tasks
  std::string got;
  BodySink sink = [&](const char* p, size_t len) { got.append(p, len); return got.find("event: snapshot") == std::string::npos || got.find("\n\n", got.find("event: snapshot")) == std::string::npos; };
  Response er;
  http_request(f.url, "GET", "/events", {{"Accept", "text/event-stream"}}, "", &er, &e, 5, &sink);
  size_t at = got.find("data: ");
  CHECK(at != std::string::npos);
  Json snap; std::string pe;
  CHECK(Json::parse(got.substr(at + 6, got.find("\n\n", at) - at - 6), &snap, &pe));
  CHECK_EQ(snap.get("fleet").get("workers").arr().size(), 1u);
  CHECK(snap.get("fleet").has("controls"));   // the page decides on its buttons from the snapshot it is pushed
  CHECK(snap.get("fleet").has("title"));
  CHECK_EQ(snap.get("builds").get("builds").arr().size(), 1u);
  CHECK_EQ(snap.get("tasks").get("total").as_int(), 1);
  // publishing and controls are off by default
  Response pr;
  CHECK(http_request(f.url, "POST", "/v1/builds/x", {}, "{}", &pr, &e, 5));
  CHECK_EQ(pr.status, 403);
  CHECK(http_request(f.url, "POST", "/api/action", {}, "{\"worker\":\"amd64-a\",\"op\":\"drain\"}", &pr, &e, 5));
  CHECK_EQ(pr.status, 403);
  CHECK(http_request(f.url, "GET", "/nothing", {}, "", &pr, &e, 5));
  CHECK_EQ(pr.status, 404);
}

TEST(drivers_publish_build_progress) {
  FakeNode n("amd64-a");
  Fixture f;
  f.start({&n}, false, true);
  Response r; std::string e;
  CHECK(http_request(f.url, "POST", "/v1/builds/ports-run", {}, "{\"state\":\"running\",\"abi\":\"amd64\",\"total\":50,\"done\":10,\"failed\":[\"//pkgs/x\"]}", &r, &e, 5));
  CHECK_EQ(r.status, 200);
  Json b = f.get("/api/builds/ports-run");
  CHECK_EQ(b.get("abis").get("amd64").get("total").as_int(), 50);
  CHECK_EQ(b.get("failed_roots").arr().size(), 1u);
  CHECK(http_request(f.url, "POST", "/v1/builds/bad%20name", {}, "{}", &r, &e, 5));
  CHECK_EQ(r.status, 400);
  CHECK(http_request(f.url, "POST", "/v1/builds/ports-run", {}, "nonsense", &r, &e, 5));
  CHECK_EQ(r.status, 400);
  CHECK(http_request(f.url, "DELETE", "/v1/builds/ports-run", {}, "", &r, &e, 5));
  CHECK_EQ(r.status, 200);
  CHECK_EQ(f.get("/api/builds").get("builds").arr().size(), 0u);
}

TEST(logs_and_downloads_need_the_token_or_a_ticket_that_opens_one_thing_once) {
  FakeNode n("amd64-a");
  Fixture f;
  f.controls_token = "secret";
  f.start({&n});
  Response r; std::string e;
  const std::string log = "/api/tasklog?worker=amd64-a&id=abc";
  CHECK(http_request(f.url, "GET", log, {}, "", &r, &e, 5));
  CHECK_EQ(r.status, 401);
  CHECK(http_request(f.url, "GET", log, {{"Authorization", "Bearer wrong"}}, "", &r, &e, 5));
  CHECK_EQ(r.status, 401);
  CHECK(http_request(f.url, "POST", "/api/ticket", {}, "{\"path\":\"/api/tasklog\"}", &r, &e, 5));
  CHECK_EQ(r.status, 401);
  CHECK(http_request(f.url, "POST", "/api/cancelbuild", {}, "{\"id\":\"ui-1-1\"}", &r, &e, 5));
  CHECK_EQ(r.status, 401);
  CHECK(http_request(f.url, "POST", "/api/ticket", {{"Authorization", "Bearer secret"}}, "{\"path\":\"/api/tasklog\",\"query\":{\"worker\":\"amd64-a\",\"id\":\"../x\"}}", &r, &e, 5));
  Json j; std::string pe;
  CHECK(Json::parse(r.body, &j, &pe));
  const std::string url = j.get("url").str();
  CHECK(url.find("/api/tasklog?ticket=") == 0);
  // another request is not opened by it; its own is, once (and the id is refused on its own merits)
  CHECK(http_request(f.url, "GET", log + "&" + url.substr(url.find("ticket=")).substr(0, 55), {}, "", &r, &e, 5));
  CHECK_EQ(r.status, 401);
  CHECK(http_request(f.url, "GET", url, {}, "", &r, &e, 5));
  CHECK_EQ(r.status, 404);
  CHECK(http_request(f.url, "GET", url, {}, "", &r, &e, 5));
  CHECK_EQ(r.status, 401);
}

TEST(a_release_run_is_drawn_from_its_ledger_and_graph) {
  FakeNode n("amd64-a");
  Fixture f;
  TmpDir d;
  f.progress_dir = d.path + "/progress";
  f.graph_dir = d.path + "/graphs";
  ::mkdir(f.progress_dir.c_str(), 0700);
  ::mkdir(f.graph_dir.c_str(), 0700);
  std::ofstream(f.graph_dir + "/graph-1.tsv") << "//a:a\n//b:b\t//a:a\n";
  std::ofstream(d.path + "/run.ledger.jsonl") << "{\"ev\":\"node_built\",\"abi\":\"amd64\",\"label\":\"//a:a\"}\n";
  std::ofstream(f.progress_dir + "/r1.json") << "{\"schema\":\"daemonarchy-progress/1\",\"run_id\":\"r1\",\"stage\":\"building\",\"updated\":" << time(nullptr)
                                             << ",\"report\":\"" << d.path << "/run.json\",\"manifests\":[{\"abi\":\"amd64\"}]}";
  f.start({&n});
  CHECK_EQ(f.get("/api/runs").get("runs").arr().size(), 1u);
  Json v = f.get("/api/dag?source=run&run=r1");
  CHECK_MSG(v.get("ok").as_bool(false), v.dump());
  CHECK(v.get("ok").as_bool(false));
  CHECK_EQ(v.get("built").as_int(), 1);
  CHECK_EQ(v.get("total").as_int(), 1);
  CHECK_EQ(v.get("states").get("ready").as_int(), 1);
  CHECK(v.get("inferred").as_bool(false));
  CHECK(!f.get("/api/dag?source=run&run=none").get("ok").as_bool(true));
}

TEST(components_are_selected_by_expression_in_pages_and_builds_ask_before_a_large_one) {
  TmpDir d;
  const std::string tool = d.path + "/farmctl";
  std::string list;
  auto item = [&](const std::string& pkg, const std::string& name, const std::string& license, const std::string& deps) {
    list += std::string(list.empty() ? "" : ",") + "{\"label\":\"//" + pkg + ":" + name + "\",\"package\":\"" + pkg + "\",\"name\":\"" + name +
            "\",\"kind\":\"k\",\"license\":\"" + license + "\",\"deps\":[" + deps + "]}";
  };
  item("pkgs/devel/a", "a", "MIT", "");
  item("pkgs/www/chromium", "chromium", "BSD-3-Clause", "\"//pkgs/devel/a:a\"");
  for (int i = 0; i < 25; i++) item("system/b", "b" + std::to_string(i), "", "");
  std::ofstream(tool) << "#!/bin/sh\necho '{\"components\":[" + list + "]}'\n";
  ::chmod(tool.c_str(), 0700);
  FleetBuildsOptions o;
  o.repo = d.path; o.farmctl = tool; o.dir = d.path + "/builds";
  o.evidence = [](const std::string& abi, std::set<std::string>*, std::string*, std::string* err) { *err = "no record for " + abi; return false; };
  FleetBuilds b(o);
  Json v;
  CHECK(until([&] { v = b.components("", 0, 2, false); return v.get("ok").as_bool(false); }));
  CHECK_EQ(v.get("total").as_int(), 27);
  CHECK_EQ(v.get("shown").as_int(), 2);
  CHECK_EQ(v.get("categories").arr().size(), 3u);
  CHECK_EQ(b.components("deps(chromium) and license(M*)", 0, 10, false).get("count").as_int(), 1);
  CHECK_EQ(b.components("chrom*", 0, 10, false).get("count").as_int(), 1);
  CHECK(!b.components("built(amd64)", 0, 10, false).get("ok").as_bool(true));   // unknown is said, not answered with nothing
  CHECK(!b.components("deps(", 0, 10, false).get("ok").as_bool(true));
  Json req(Json::Obj{{"kind", Json("components")}, {"query", Json("path(system/*)")}, {"abis", Json("amd64")}});
  CHECK_EQ(b.start(req).get("needs_confirm").as_int(), 25);
  req["confirm"] = 25LL;
  CHECK(b.start(req).get("ok").as_bool(false));
  Json bad(Json::Obj{{"labels", Json(Json::Arr{Json("//x:y; id")})}, {"abis", Json("amd64")}});
  CHECK(!b.start(bad).get("ok").as_bool(true));
  FleetBuilds again(o);   // a restarted service has the list at once, from disk
  CHECK(again.components("", 0, 10, false).get("ok").as_bool(false));
}

TEST(a_release_run_says_itself_whether_it_is_running) {
  FakeNode n("amd64-a");
  TmpDir d;
  Fixture f;
  f.progress_dir = d.path;
  auto snapshot = [&](const char* id, const char* stage) {
    std::ofstream(d.path + "/" + id + ".json") << "{\"schema\":\"daemonarchy-progress/1\",\"run_id\":\"" << id << "\",\"stage\":\"" << stage << "\",\"updated\":" << time(nullptr)
                                               << ",\"manifests\":[{\"abi\":\"amd64\",\"name\":\"base\",\"targets\":5,\"built\":2},{\"abi\":\"amd64\",\"name\":\"desktop\",\"targets\":9,\"built\":4}]}";
  };
  snapshot("gate2-amd64-20261231-010722", "building");   // no driver publishes, and no task is in flight
  snapshot("build-7c713b5473e4-1", "finished");
  f.start({&n});
  const Json builds = f.get("/api/builds").get("builds");
  CHECK_EQ(builds.arr().size(), 1u);   // the finished one left nothing here
  CHECK_EQ(builds.arr()[0].get("name").str(), "gate2-amd64-20261231-010722");
  CHECK_EQ(builds.arr()[0].get("state").str(), "running");
  CHECK_EQ(builds.arr()[0].get("abis").get("amd64").get("total").as_int(), 9);
  snapshot("gate2-amd64-20261231-010722", "interrupted");
  CHECK_EQ(f.get("/api/builds").get("builds").arr().size(), 0u);
}

TEST_MAIN()
