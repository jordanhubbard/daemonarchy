// SPDX-License-Identifier: BSD-2-Clause
// The monitoring pages: the node page is served, the fleet aggregation survives an unreachable worker, controls are opt-in.
#include "api.hpp"
#include "fleet.hpp"
#include "testutil.hpp"

using namespace tu;

namespace {
Client admin() { return Client{}; }

struct Node {
  TmpDir td;
  UtilVar util;
  std::unique_ptr<Farm> farm;
  std::unique_ptr<Auth> auth;
  std::unique_ptr<HttpServer> srv;
  std::string url;
  explicit Node(const std::string& name) {
    Json o = Json::object(); o["node"] = name; o["max_running"] = 1;
    farm.reset(new Farm(make_cfg(td.path + "/state", o), util.fn()));
    auth.reset(new Auth("", ""));
    farm->set_auth_open(true);
    srv.reset(new HttpServer([this](const Request& rq) { return handle_request(*farm, *auth, rq); }));
    std::string err;
    if (!srv->listen_tcp("127.0.0.1:0", &err)) throw std::runtime_error(err);
    url = "http://127.0.0.1:" + std::to_string(srv->port());
    srv->start();
  }
  ~Node() { srv->stop(); farm->shutdown(); }
};

Request get(const std::string& path) { Request r; r.method = "GET"; r.path = path; return r; }
Request post(const std::string& path, const std::string& body) { Request r; r.method = "POST"; r.path = path; r.body = body; return r; }
}  // namespace

TEST(node_ui_is_served_and_self_contained) {
  Node n("ui-node");
  Response r; std::string e;
  CHECK(http_request(n.url, "GET", "/ui", {}, "", &r, &e, 5));
  CHECK_EQ(r.status, 200);
  CHECK(r.headers["content-type"].find("text/html") == 0);
  CHECK(r.body.find("<title>farmd</title>") != std::string::npos);
  CHECK(r.body.find("/v1/status") != std::string::npos);
  CHECK(r.body.find("/v1/tasks?state=running") != std::string::npos);
  // no external resources: every absolute URL would be a CDN or tracker
  CHECK(r.body.find("http://") == std::string::npos);
  CHECK(r.body.find("https://") == std::string::npos);
  CHECK(r.body.find("src=\"//") == std::string::npos);
  // the page is static, so it is served without a token even where the API needs one
  Json cfg = Json::object();
  TmpDir td;
  std::string tf = td.path + "/t.json";
  std::string admin_tok = Auth::create_token(tf, "admin", {"admin"}, {"*"});
  Farm f(make_cfg(td.path + "/s"), UtilVar().fn());
  Auth a(tf, "");
  Request rq = get("/ui");
  CHECK_EQ(handle_request(f, a, rq).status, 200);
  CHECK_EQ(handle_request(f, a, get("/v1/status")).status, 401);
}

TEST(fleet_snapshot_with_unreachable_worker_and_page) {
  Node a("alpha");
  std::string id = a.farm->submit(admin(), J(R"({"kind":"sleep","args":["30"],"labels":{"owner":"t"}})")).get("id").str();
  CHECK(wait_for([&] { return a.farm->get(admin(), id).get("state").str() == "running"; }));
  Fleet fl;
  fl.add({"alpha", a.url, ""});
  fl.add({"ghost", "http://127.0.0.1:1", ""});
  Json s = fl.snapshot(2);
  CHECK_EQ(s.get("workers").arr().size(), size_t(2));
  const Json& wa = s.get("workers").arr()[0];
  const Json& wg = s.get("workers").arr()[1];
  CHECK(wa.get("reachable").as_bool());
  CHECK_EQ(wa.get("status").get("running").as_int(), 1LL);
  CHECK_EQ(wa.get("status").get("max_running").as_int(), 1LL);
  CHECK_EQ(wa.get("tasks").arr().size(), size_t(1));
  CHECK_EQ(wa.get("tasks").arr()[0].get("id").str(), id);
  CHECK(!wg.get("reachable").as_bool());
  CHECK(!wg.get("error").str().empty());
  // served over HTTP as the fleet handler does
  Response page = fl.handle(get("/"));
  CHECK_EQ(page.status, 200);
  CHECK(page.body.find("farm fleet") != std::string::npos);
  CHECK(page.body.find("http://") == std::string::npos);
  Response api = fl.handle(get("/api/fleet"));
  CHECK_EQ(api.status, 200);
  CHECK_EQ(J(api.body).get("workers").arr().size(), size_t(2));
  a.farm->cancel(admin(), id);
}

TEST(fleet_controls_are_off_by_default) {
  Node a("alpha");
  std::string id = a.farm->submit(admin(), J(R"({"kind":"sleep","args":["30"]})")).get("id").str();
  CHECK(wait_for([&] { return a.farm->get(admin(), id).get("state").str() == "running"; }));
  Fleet fl;
  fl.add({"alpha", a.url, ""});
  std::string body = R"({"worker":"alpha","op":"cancel","id":")" + id + R"("})";
  CHECK_EQ(fl.handle(post("/api/fleet/action", body)).status, 403);
  CHECK_EQ(a.farm->get(admin(), id).get("state").str(), std::string("running"));
  fl.controls = true;
  Response r = fl.handle(post("/api/fleet/action", body));
  CHECK_EQ(r.status, 200);
  CHECK(J(r.body).get("ok").as_bool());
  CHECK(wait_for([&] { return a.farm->get(admin(), id).get("state").str() == "cancelled"; }));
  CHECK(J(fl.handle(post("/api/fleet/action", R"({"worker":"alpha","op":"drain"})")).body).get("ok").as_bool());
  CHECK(a.farm->status().get("draining").as_bool());
  CHECK(!J(fl.handle(post("/api/fleet/action", R"({"worker":"nope","op":"drain"})")).body).get("ok").as_bool());
}

TEST(fleet_registry_loads_json_and_lua) {
  TmpDir td;
  std::ofstream(td.path + "/r.json") << R"({"workers":[{"name":"a","endpoint":"http://127.0.0.1:1"}]})";
  std::ofstream(td.path + "/r.lua") << R"(local ws = {}
for _, n in ipairs({"x", "y"}) do ws[#ws + 1] = { name = n, endpoint = "unix:/tmp/" .. n .. ".sock" } end
return { workers = ws })";
  Fleet a, b, c;
  std::string e;
  CHECK(a.load(td.path + "/r.json", &e));
  CHECK_EQ(a.workers().size(), size_t(1));
  CHECK(b.load(td.path + "/r.lua", &e));
  CHECK_EQ(b.workers().size(), size_t(2));
  CHECK_EQ(b.workers()[1].endpoint, std::string("unix:/tmp/y.sock"));
  std::ofstream(td.path + "/bad.json") << R"({"workers":[{"name":"a"}]})";
  CHECK(!c.load(td.path + "/bad.json", &e));
}

TEST_MAIN()
