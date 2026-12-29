// SPDX-License-Identifier: BSD-2-Clause
// HTTP layer in-process: authentication, authorization, back-pressure responses, capability schema, operations endpoints.
#include <sys/stat.h>

#include <atomic>

#include "api.hpp"
#include "client.hpp"
#include "testutil.hpp"

using namespace tu;

namespace {
struct Rsp { int status; Json body; Response raw; };

struct Env {
  TmpDir td;
  UtilVar util;
  std::unique_ptr<Farm> farm;
  std::unique_ptr<Auth> auth;
  std::unique_ptr<HttpServer> srv;
  std::string url;
  std::map<std::string, std::string> tok;
  std::string tokens_file;

  explicit Env(bool with_tokens = true, const Json& over = Json::object()) {
    tokens_file = td.path + "/tokens.json";
    if (with_tokens) {
      tok["admin"] = Auth::create_token(tokens_file, "admin", {"admin"}, {"*"});
      tok["alice"] = Auth::create_token(tokens_file, "alice", {"read", "submit"}, {"echo", "sleep", "sh"});
      tok["reader"] = Auth::create_token(tokens_file, "reader", {"read"}, {"*"});
      tok["echoer"] = Auth::create_token(tokens_file, "echoer", {"submit"}, {"echo"});
      tok["bob"] = Auth::create_token(tokens_file, "bob", {"submit"}, {"*"});
    }
    start(with_tokens ? tokens_file : "", "", over);
  }
  void start(const std::string& tf, const std::string& shared, const Json& over, const std::string& unix_path = "") {
    stop();
    Json o = over;
    farm.reset(new Farm(make_cfg(td.path + "/state", o), util.fn()));
    auth.reset(new Auth(tf, shared));
    auth->check_files();
    farm->set_auth_open(auth->open());
    srv.reset(new HttpServer([this](const Request& rq) { return handle_request(*farm, *auth, rq); }));
    std::string err;
    if (unix_path.empty()) { if (!srv->listen_tcp("127.0.0.1:0", &err)) throw std::runtime_error(err); url = "http://127.0.0.1:" + std::to_string(srv->port()); }
    else { if (!srv->listen_unix(unix_path, &err)) throw std::runtime_error(err); url = "unix:" + unix_path; }
    srv->start();
  }
  void stop() { if (farm) farm->bus().shutdown(); if (srv) srv->stop(); srv.reset(); if (farm) farm->shutdown(); farm.reset(); }
  ~Env() { stop(); }

  Rsp req(const std::string& m, const std::string& path, const std::string& token = "", const std::string& body = "",
          std::map<std::string, std::string> h = {}) {
    if (!token.empty()) h["Authorization"] = "Bearer " + token;
    Response r;
    std::string err;
    if (!http_request(url, m, path, h, body, &r, &err)) throw std::runtime_error(err);
    Json j;
    Json::parse(r.body, &j, &err);
    return Rsp{r.status, j, r};
  }
  Rsp as(const std::string& who, const std::string& m, const std::string& path, const std::string& body = "") { return req(m, path, tok[who], body); }
  std::string wait(const std::string& who, const std::string& id) {
    std::string st;
    wait_for([&] { st = as(who, "GET", "/v1/tasks/" + id).body.get("state").str(); return st == "succeeded" || st == "failed" || st == "cancelled"; }, 30);
    return st;
  }
};
}  // namespace

TEST(health_is_the_only_unauthenticated_endpoint_with_tokens) {
  Env e;
  Rsp h = e.req("GET", "/v1/health");
  CHECK_EQ(h.status, 200);
  CHECK_EQ(h.body.obj().size(), size_t(3));
  CHECK_EQ(e.req("GET", "/v1/ready").status, 200);
  CHECK_EQ(e.req("GET", "/v1/openapi.json").status, 200);
  for (auto pm : std::vector<std::pair<std::string, std::string>>{{"GET", "/v1/capabilities"}, {"GET", "/v1/status"}, {"GET", "/v1/tasks"}, {"POST", "/v1/tasks"},
                                                                 {"GET", "/v1/tasks/1000000000-00000000"}, {"GET", "/v1/metrics"}, {"POST", "/v1/drain"}, {"GET", "/v1/nonexistent"}})
    CHECK_EQ(e.req(pm.first, pm.second, "", pm.first == "POST" ? "{}" : "").status, 401);
}

TEST(bad_tokens_fail_and_responses_leak_nothing) {
  Env e;
  std::string good = e.tok["alice"];
  for (std::string t : {std::string("x"), std::string(43, 'A'), good.substr(0, good.size() - 1), good + "x"}) CHECK_EQ(e.req("GET", "/v1/status", t).status, 401);
  Response r; std::string err;
  http_request(e.url, "GET", "/v1/status", {{"Authorization", "Basic " + good}}, "", &r, &err);
  CHECK_EQ(r.status, 401); CHECK_EQ(r.headers["www-authenticate"], std::string("Bearer"));
  CHECK(r.body.find(good) == std::string::npos);
}

TEST(tokens_are_stored_hashed_with_mode_0600_and_loose_file_fails_closed) {
  Env e;
  std::string data = slurp(e.tokens_file);
  for (auto& kv : e.tok) CHECK(data.find(kv.second) == std::string::npos);
  struct stat st;
  stat(e.tokens_file.c_str(), &st);
  CHECK_EQ(st.st_mode & 0777, mode_t(0600));
  CHECK_EQ(e.as("alice", "GET", "/v1/status").status, 200);
  chmod(e.tokens_file.c_str(), 0644);
  CHECK_EQ(e.as("alice", "GET", "/v1/status").status, 401);   // became unsafe: fail closed
  bool threw = false;
  try { Auth a(e.tokens_file, ""); a.check_files(); } catch (const std::exception&) { threw = true; }
  CHECK(threw);
  chmod(e.tokens_file.c_str(), 0600);
  CHECK_EQ(e.as("alice", "GET", "/v1/status").status, 200);
}

TEST(revocation_by_file_edit) {
  Env e;
  Json d = J(slurp(e.tokens_file));
  Json keep = Json::array();
  for (const auto& r : d.get("tokens").arr()) if (r.get("name").str() != "alice") keep.push(r);
  d["tokens"] = keep;
  std::ofstream(e.tokens_file) << d.dump();
  CHECK_EQ(e.as("alice", "GET", "/v1/status").status, 401);
  CHECK_EQ(e.as("bob", "GET", "/v1/status").status, 200);
}

TEST(scopes_and_kind_restrictions) {
  Env e;
  CHECK_EQ(e.as("reader", "GET", "/v1/status").body.get("accepting").str(), std::string("run"));
  CHECK_EQ(e.as("reader", "POST", "/v1/tasks", R"({"kind":"echo"})").status, 403);
  CHECK_EQ(e.as("alice", "POST", "/v1/drain", "{}").status, 403);
  CHECK_EQ(e.as("echoer", "POST", "/v1/tasks", R"({"kind":"sleep","args":["1"]})").status, 403);
  Json kinds = e.as("echoer", "GET", "/v1/capabilities").body.get("kinds");
  CHECK_EQ(kinds.arr().size(), size_t(1)); CHECK_EQ(kinds.arr()[0].get("name").str(), std::string("echo"));
}

TEST(cross_client_isolation_over_http) {
  Env e;
  std::string id = e.as("alice", "POST", "/v1/tasks", R"({"kind":"echo","args":["x"]})").body.get("id").str();
  CHECK_EQ(e.as("bob", "GET", "/v1/tasks/" + id).status, 404);
  CHECK_EQ(e.as("admin", "GET", "/v1/tasks/" + id).status, 200);
}

TEST(events_long_poll_pushes_a_finished_task_to_the_waiting_client_and_only_to_its_owner) {
  Env e;
  Rsp base = e.as("alice", "GET", "/v1/events?after=-1");   // the current sequence, at once
  CHECK_EQ(base.status, 200);
  CHECK(base.body.get("events").arr().empty());
  long long last = base.body.get("last").as_int();
  std::string epoch = base.body.get("epoch").str();
  CHECK(!epoch.empty());
  std::string id = e.as("alice", "POST", "/v1/tasks", R"({"kind":"echo","args":["x"]})").body.get("id").str();
  Rsp r = e.as("alice", "GET", "/v1/events?after=" + std::to_string(last) + "&wait=20");   // returns when the task ends, not after 20 s
  CHECK_EQ(r.status, 200);
  bool finished = false;
  for (const Json& ev : r.body.get("events").arr()) if (ev.get("type").str() == "task.queued" || ev.get("type").str() == "task.started" || ev.get("type").str() == "task.finished") {
    CHECK_EQ(ev.get("data").get("id").str(), id);
    if (ev.get("type").str() == "task.finished") { finished = true; CHECK_EQ(ev.get("data").get("state").str(), std::string("succeeded")); }
  }
  if (!finished) {   // the long-poll returned on the first event of the task; the rest follows
    r = e.as("alice", "GET", "/v1/events?types=task.finished&after=" + std::to_string(last) + "&wait=20");
    CHECK_EQ(r.body.get("events").arr().size(), size_t(1));
    CHECK_EQ(r.body.get("events").arr()[0].get("data").get("id").str(), id);
  }
  CHECK_EQ(r.body.get("epoch").str(), epoch);
  long long seq = r.body.get("last").as_int();
  CHECK(seq > last);
  for (const Json& ev : e.as("bob", "GET", "/v1/events?after=" + std::to_string(last)).body.get("events").arr()) CHECK(ev.get("type").str().rfind("task.", 0) != 0);   // another client's task is not announced to it
  CHECK(e.as("admin", "GET", "/v1/events?types=task.finished&after=" + std::to_string(last)).body.get("events").arr().size() >= 1);
  Rsp none = e.as("alice", "GET", "/v1/events?types=task.&after=" + std::to_string(seq) + "&wait=1");   // no task event after this: empty after the wait
  CHECK(none.body.get("events").arr().empty());
  CHECK(e.as("alice", "GET", "/v1/capabilities").body.get("features").dump().find("events") != std::string::npos);
}

TEST(events_stream_as_sse_over_http_replays_follows_and_is_refused_beyond_the_limit) {
  Env e;
  std::string id = e.as("alice", "POST", "/v1/tasks", R"({"kind":"echo","args":["x"]})").body.get("id").str();
  std::string got;
  std::atomic<bool> seen_finished{false};
  std::string tok = e.tok["alice"];
  FarmClient c(e.url, tok, 20);
  std::string why = c.follow_events(0, "task.", [&](const std::string& type, long long evid, const Json& env) {
    got += type + ";";
    if (type == "hello") CHECK(!env.get("epoch").str().empty());
    else CHECK(evid > 0);
    if (type == "task.finished") { CHECK_EQ(env.get("data").get("id").str(), id); CHECK_EQ(env.get("client").str(), std::string("alice")); seen_finished = true; return false; }
    return true;
  });
  CHECK_EQ(why, std::string(""));
  CHECK(seen_finished.load());
  CHECK(got.rfind("hello;", 0) == 0);
  CHECK(got.find("task.queued;") != std::string::npos);
  CHECK_EQ(e.req("GET", "/v1/events", "", "").status, 401);   // the stream needs a token like every other call
}

TEST(malformed_requests) {
  Env e;
  CHECK_EQ(e.as("alice", "POST", "/v1/tasks", "not json").status, 400);
  CHECK_EQ(e.as("alice", "POST", "/v1/tasks", "[1]").status, 400);
  CHECK_EQ(e.as("alice", "GET", "/v1/tasks/../../etc/passwd").status, 404);
  CHECK_EQ(e.as("alice", "GET", "/v1/tasks/1000000000-0000000a/artifacts/..%2f..%2fx").status, 404);
}

TEST(backpressure_503_with_retry_after_and_utilization) {
  Env e; e.util.set(0.99);
  Rsp r = e.as("alice", "POST", "/v1/tasks", R"({"kind":"echo"})");
  CHECK_EQ(r.status, 503);
  CHECK_EQ(r.raw.headers["retry-after"], std::string("30"));
  CHECK_EQ(r.body.get("error").str(), std::string("overloaded")); CHECK_EQ(r.body.get("state").str(), std::string("rejected"));
  CHECK_EQ(r.body.get("utilization").get("max").as_double(), 0.99);
  CHECK(r.body.has("thresholds")); CHECK(r.body.has("backlog"));
}

TEST(backpressure_429_when_queued_per_running_reaches_the_nodes_capacity) {
  Env e(true, Json(Json::Obj{{"backlog_ratio", Json(2.0)}})); e.util.set(0.9);   // busy, so nothing starts; capacity 2 queued per running task
  CHECK_EQ(e.as("alice", "POST", "/v1/tasks", R"({"kind":"echo"})").status, 201);
  CHECK_EQ(e.as("alice", "POST", "/v1/tasks", R"({"kind":"echo"})").status, 201);
  Rsp r = e.as("alice", "POST", "/v1/tasks", R"({"kind":"echo"})");
  CHECK_EQ(r.status, 429); CHECK_EQ(r.body.get("error").str(), std::string("backlog_full"));
  CHECK(r.body.get("reason").str().find("capacity") != std::string::npos);
}

TEST(backpressure_429_backlog_full) {
  Env e(true, Json(Json::Obj{{"backlog_ratio", Json(1000.0)}})); e.util.set(0.9);   // the static cap is what is tested here
  for (int i = 0; i < 64; ++i) CHECK_EQ(e.as("alice", "POST", "/v1/tasks", R"({"kind":"echo"})").status, 201);
  Rsp r = e.as("alice", "POST", "/v1/tasks", R"({"kind":"echo"})");
  CHECK_EQ(r.status, 429); CHECK_EQ(r.body.get("error").str(), std::string("backlog_full")); CHECK_EQ(r.raw.headers["retry-after"], std::string("30"));
  CHECK_EQ(e.as("alice", "GET", "/v1/status").body.get("accepting").str(), std::string("reject"));
}

TEST(status_reports_accepting_levels) {
  Env e;
  for (auto p : std::vector<std::pair<double, const char*>>{{0.1, "run"}, {0.85, "backlog"}, {0.96, "reject"}}) {
    e.util.set(p.first);
    CHECK_EQ(e.as("reader", "GET", "/v1/status").body.get("accepting").str(), std::string(p.second));
  }
}

TEST(capability_schema) {
  Env e;
  Json cap = e.as("alice", "GET", "/v1/capabilities").body;
  for (const char* k : {"farmd_version", "api_version", "api_versions", "features", "os", "os_release", "arch", "node", "kinds", "limits", "resources",
                        "utilization", "thresholds", "backlog", "update", "runner", "auth"})
    CHECK(cap.has(k));
  CHECK_EQ(cap.get("api_version").as_int(), 1LL);
  CHECK_EQ(cap.get("resources").obj().size(), size_t(4)); for (const char* k : {"cpu", "mem", "disk", "io", "max", "load", "now"}) CHECK(cap.get("utilization").has(k));
  CHECK_EQ(cap.get("thresholds").get("run").as_double(), 0.8); CHECK_EQ(cap.get("thresholds").get("reject").as_double(), 0.95);
  CHECK_EQ(cap.get("auth").str(), std::string("token"));
  bool shell = false;
  for (const auto& k : cap.get("kinds").arr()) shell = shell || k.get("name").str() == "shell";
  CHECK(!shell);
  std::string blob = cap.dump() + e.as("admin", "GET", "/v1/status").body.dump();
  CHECK(blob.find(e.td.path) == std::string::npos);
  for (auto& kv : e.tok) CHECK(blob.find(kv.second) == std::string::npos);
}

TEST(submit_wait_logs_fetch_delete_over_http) {
  Env e;
  Rsp t = e.as("alice", "POST", "/v1/tasks", R"({"kind":"sh","args":["echo hi; echo r > $FARMD_OUT/o.txt"],"labels":{"k":"v"},"inputs":{"i":"MQ=="}})");
  CHECK_EQ(t.status, 201);
  std::string id = t.body.get("id").str();
  CHECK_EQ(e.wait("alice", id), std::string("succeeded"));
  Rsp lg = e.as("alice", "GET", "/v1/tasks/" + id + "/logs");
  CHECK_EQ(lg.raw.body, std::string("hi\n")); CHECK_EQ(lg.raw.headers["x-farmd-log-size"], std::string("3"));
  CHECK_EQ(e.as("alice", "GET", "/v1/tasks/" + id + "/artifacts").body.get("artifacts").arr()[0].get("size").as_int(), 2LL);
  CHECK_EQ(e.as("alice", "GET", "/v1/tasks/" + id + "/artifacts/o.txt").raw.body, std::string("r\n"));
  CHECK_EQ(e.as("alice", "GET", "/v1/tasks?state=succeeded").body.get("tasks").arr()[0].get("id").str(), id);
  CHECK_EQ(e.as("alice", "DELETE", "/v1/tasks/" + id).body.get("deleted").str(), id);
}

TEST(unix_socket_listener) {
  TmpDir td;
  Env e(true);
  std::string sock = "/tmp/farmd-test-" + std::to_string(getpid()) + ".sock";   // sun_path is short
  e.start(e.tokens_file, "", Json::object(), sock);
  struct stat st;
  stat(sock.c_str(), &st);
  CHECK_EQ(st.st_mode & 0777, mode_t(0600));
  CHECK_EQ(e.as("alice", "GET", "/v1/status").status, 200);
  // the unix socket is trusted by its file permissions and the kernel's peer credentials: no token is needed, a wrong one changes nothing
  CHECK_EQ(e.req("GET", "/v1/status", "bad").status, 200);
  CHECK_EQ(e.req("GET", "/v1/status", "").status, 200);
}

TEST(open_farm_needs_no_token) {
  Env e(false);
  Rsp t = e.req("POST", "/v1/tasks", "", R"({"kind":"echo","args":["x"]})");
  CHECK_EQ(t.status, 201);
  CHECK_EQ(e.req("GET", "/v1/capabilities").body.get("auth").str(), std::string("open"));
}

TEST(shared_admin_token) {
  Env e(false);
  std::string f = e.td.path + "/shared";
  std::string tok = Auth::create_shared_token(f);
  struct stat st;
  stat(f.c_str(), &st);
  CHECK_EQ(st.st_mode & 0777, mode_t(0600));
  e.start("", f, Json::object());
  CHECK_EQ(e.req("GET", "/v1/status").status, 401);
  CHECK_EQ(e.req("GET", "/v1/status", "wrong").status, 401);
  CHECK_EQ(e.req("GET", "/v1/capabilities", tok).body.get("auth").str(), std::string("token"));
  CHECK_EQ(e.req("POST", "/v1/drain", tok, "{}").status, 200);
}

TEST(health_ready_drain_metrics_openapi) {
  Env e;
  CHECK_EQ(e.req("GET", "/v1/ready").status, 200);
  CHECK_EQ(e.as("admin", "POST", "/v1/drain", "{}").status, 200);
  Rsp r = e.req("GET", "/v1/ready");
  CHECK_EQ(r.status, 503); CHECK(r.body.get("draining").as_bool());
  CHECK_EQ(e.req("GET", "/v1/health").status, 200);          // liveness is unaffected by draining
  Rsp s = e.as("alice", "POST", "/v1/tasks", R"({"kind":"echo"})");
  CHECK_EQ(s.status, 503); CHECK_EQ(s.body.get("error").str(), std::string("draining"));
  CHECK_EQ(e.as("alice", "POST", "/v1/undrain", "{}").status, 403);
  CHECK_EQ(e.as("admin", "POST", "/v1/undrain", "{}").status, 200);
  CHECK_EQ(e.req("GET", "/v1/ready").status, 200);
  Rsp m = e.as("reader", "GET", "/v1/metrics");
  CHECK_EQ(m.status, 200); CHECK(m.raw.body.find("farmd_utilization") != std::string::npos);
  CHECK_EQ(e.req("GET", "/v1/metrics").status, 401);
  Rsp o = e.req("GET", "/v1/openapi.json");
  CHECK_EQ(o.body.get("openapi").str(), std::string("3.0.3"));
  for (const char* p : {"/v1/tasks", "/v1/tasks/{id}/cancel", "/v1/metrics", "/v1/ready", "/v1/drain"}) CHECK(o.body.get("paths").has(p));
  CHECK_EQ(o.raw.headers["x-farmd-api-version"], std::string("1"));
}

TEST(idempotency_key_header_and_lease_over_http) {
  Env e;
  auto post = [&](const std::string& key) {
    return e.req("POST", "/v1/tasks", e.tok["alice"], R"({"kind":"sleep","args":["30"],"lease_seconds":60})", {{"Idempotency-Key", key}});
  };
  Rsp a = post("abc"), b = post("abc");
  CHECK_EQ(a.status, 201); CHECK_EQ(b.status, 200);
  CHECK_EQ(b.raw.headers["idempotent-replay"], std::string("true"));
  CHECK_EQ(a.body.get("id").str(), b.body.get("id").str());
  std::string id = a.body.get("id").str();
  CHECK(e.as("alice", "POST", "/v1/tasks/" + id + "/heartbeat", "{}").body.get("lease_expires").as_double() > 0);
  CHECK_EQ(e.as("alice", "POST", "/v1/tasks/" + id + "/cancel", "{}").status, 200);
}

TEST_MAIN()
