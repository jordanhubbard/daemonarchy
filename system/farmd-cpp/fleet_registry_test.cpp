// SPDX-License-Identifier: BSD-2-Clause
// The fleet registry is seeds and overrides, not the truth (docs/roadmap/farm-registry-rcca-20261228.md): membership is the union of the
// reachable seeds' mesh views, a worker is reached at whichever endpoint answers, a worker that rebooted onto another address is found again, a
// worker that gossip calls dead but answers HTTP is used, and the registry file is watched.
#include <fstream>
#include <memory>
#include <thread>

#include "api.hpp"
#include "auth.hpp"
#include "client.hpp"
#include "fleet.hpp"
#include "http.hpp"
#include "mesh.hpp"
#include "testutil.hpp"

using namespace tu;

namespace {
struct Node {
  std::string name;
  TmpDir td;
  Auth auth{"", ""};
  std::unique_ptr<Farm> farm;
  std::unique_ptr<HttpServer> srv;
  std::unique_ptr<Mesh> mesh;
  std::string url;
  int port = 0;
  Node(const std::string& n, const std::vector<std::string>& seeds, int fixed_port = 0, bool use_mesh = true) : name(n) {
    farm.reset(new Farm(make_cfg(td.path + "/s")));
    farm->set_auth_open(true);
    farm->start_loop();
    srv.reset(new HttpServer([this](const Request& rq) { return handle_request(*farm, auth, rq); }));
    std::string err;
    srv->listen_tcp("127.0.0.1:" + std::to_string(fixed_port), &err);
    srv->start();
    port = srv->port();
    url = "http://127.0.0.1:" + std::to_string(port);
    if (!use_mesh) return;
    MeshOptions mo;
    mo.self = n; mo.endpoint = url; mo.state_dir = td.path + "/s"; mo.seeds = seeds;
    mo.interval = 0.1; mo.suspect_after = 0.4; mo.dead_after = 0.9; mo.dead_probe = 0.2;
    mesh.reset(new Mesh(mo));
    farm->set_mesh(mesh.get());
    mesh->start();
  }
  void stop() { if (mesh) mesh->set_paused(true); if (srv) srv->stop(); srv.reset(); if (mesh) mesh->stop(); mesh.reset(); if (farm) farm->shutdown(); farm.reset(); }
  ~Node() { stop(); }
};

Fleet make_fleet(const std::vector<std::pair<std::string, std::string>>& ws) {
  Fleet f;
  f.discovery.ttl = 0; f.discovery.min_retry = 0; f.discovery.probe_timeout = 1;
  for (const auto& w : ws) { WorkerEntry e; e.name = w.first; e.endpoint = w.second; f.add(e); }
  return f;
}
std::vector<std::string> names(const Fleet& f) { std::vector<std::string> v; for (const auto& w : f.workers()) v.push_back(w.name); return v; }
std::string endpoint_of(const Fleet& f, const std::string& n) { WorkerEntry w; return f.find(n, &w) ? w.endpoint : ""; }
bool has(const std::vector<std::string>& v, const std::string& n) { for (const auto& x : v) if (x == n) return true; return false; }
bool reachable(const Fleet& f, const std::string& n) {
  Json s = f.snapshot(1);
  for (const auto& w : s.get("workers").arr()) if (w.get("name").str() == n) return w.get("reachable").as_bool();
  return false;
}
}  // namespace

TEST(the_members_of_the_mesh_join_the_fleet_from_a_single_seed) {
  Node a("alpha", {});
  Node b("beta", {a.url});
  Node c("gamma", {a.url});
  CHECK(wait_for([&] { return a.mesh->state_of("beta") == "alive" && a.mesh->state_of("gamma") == "alive"; }));
  Fleet f = make_fleet({{"alpha", a.url}});
  auto n = names(f);
  CHECK_EQ(n.size(), 3u);
  CHECK(has(n, "beta") && has(n, "gamma"));
  CHECK_EQ(endpoint_of(f, "beta"), b.url);
  CHECK(reachable(f, "gamma"));
}

TEST(a_worker_that_moved_is_found_at_its_new_endpoint_and_a_dead_registry_endpoint_does_not_hide_it) {
  Node a("alpha", {});
  std::unique_ptr<Node> b(new Node("beta", {a.url}));
  CHECK(wait_for([&] { return a.mesh->state_of("beta") == "alive"; }));
  std::string old_url = b->url;
  Fleet f = make_fleet({{"alpha", a.url}, {"beta", old_url}});
  CHECK(reachable(f, "beta"));
  b.reset();                                        // the worker reboots...
  b.reset(new Node("beta", {a.url}));               // ...and comes back on another port (another address, in life)
  CHECK(b->url != old_url);
  CHECK(wait_for([&] { Json m = FarmClient(a.url, "", 2).call("GET", "/v1/mesh/members").body; for (const auto& e : m.get("members").arr()) if (e.get("name").str() == "beta" && e.get("endpoint").str() == b->url && e.get("state").str() == "alive") return true; return false; }, 10));
  CHECK(reachable(f, "beta"));                      // the registry still says old_url; the snapshot re-resolved it on the failure
  CHECK_EQ(endpoint_of(f, "beta"), b->url);
}

TEST(a_worker_that_gossip_calls_dead_but_that_answers_http_is_in_the_fleet) {
  Node b("beta", {}, 0, false);
  // a seed whose mesh view says beta is dead (a rumour: its own gossip calls to beta fail) at an endpoint that does answer
  Auth auth{"", ""};
  Farm seedfarm(make_cfg(TmpDir().path + "/seed"));
  std::string rumour = "{\"self\":\"seed\",\"members\":[{\"name\":\"seed\",\"endpoint\":\"\",\"inc\":1,\"hb\":9,\"state\":\"alive\"},{\"name\":\"beta\",\"endpoint\":\"" + b.url + "\",\"inc\":5,\"hb\":3,\"state\":\"dead\"}]}";
  HttpServer seed([&](const Request& rq) {
    Response r;
    r.ctype = "application/json";
    r.body = rq.path == "/v1/mesh/members" ? rumour : "{}";
    return r;
  });
  std::string err;
  CHECK(seed.listen_tcp("127.0.0.1:0", &err));
  seed.start();
  Fleet f = make_fleet({{"seed", "http://127.0.0.1:" + std::to_string(seed.port())}});
  CHECK(has(names(f), "beta"));                     // listed although the mesh says dead: dead is a rumour, answering is a fact
  CHECK(reachable(f, "beta"));
  CHECK_EQ(endpoint_of(f, "beta"), b.url);
  seed.stop();
}

TEST(a_mesh_ghost_that_never_answers_is_not_listed_and_one_that_stops_answering_is_dropped_after_forget_after) {
  Node a("alpha", {});
  std::unique_ptr<Node> b(new Node("beta", {a.url}));
  CHECK(wait_for([&] { return a.mesh->state_of("beta") == "alive"; }));
  Fleet f = make_fleet({{"alpha", a.url}});
  f.discovery.forget_after = 1.0;
  CHECK(has(names(f), "beta"));
  b.reset();                                        // gone: its port refuses
  CHECK(wait_for([&] { return a.mesh->state_of("beta") == "dead"; }));
  CHECK(has(names(f), "beta"));                     // not yet: it may be rebooting (listed, unreachable)
  CHECK(!reachable(f, "beta"));
  std::this_thread::sleep_for(std::chrono::milliseconds(1300));
  CHECK(wait_for([&] { return !has(names(f), "beta"); }, 5));
  CHECK(has(names(f), "alpha"));                    // registry entries are never dropped
}

TEST(a_rebooted_worker_that_returns_is_in_the_fleet_again) {
  Node a("alpha", {});
  std::unique_ptr<Node> b(new Node("beta", {a.url}));
  CHECK(wait_for([&] { return a.mesh->state_of("beta") == "alive"; }));
  Fleet f = make_fleet({{"alpha", a.url}});
  f.discovery.forget_after = 3600;
  CHECK(has(names(f), "beta"));
  b.reset();
  CHECK(wait_for([&] { return a.mesh->state_of("beta") == "dead"; }));
  CHECK(has(names(f), "beta") && !reachable(f, "beta"));
  b.reset(new Node("beta", {a.url}));
  CHECK(wait_for([&] { return reachable(f, "beta"); }, 10));
  CHECK_EQ(endpoint_of(f, "beta"), b->url);
}

TEST(the_registry_file_is_watched_a_worker_added_or_removed_needs_no_restart) {
  Node a("alpha", {}, 0, false), b("beta", {}, 0, false);   // no mesh: only the file knows them
  TmpDir td;
  std::string path = td.path + "/fleet.json";
  auto write = [&](const std::string& body) { std::ofstream f(path, std::ios::trunc); f << body; };
  write("{\"workers\":[{\"name\":\"alpha\",\"endpoint\":\"" + a.url + "\"}]}");
  Fleet f;
  f.discovery.ttl = 0; f.discovery.min_retry = 0;
  std::string err;
  CHECK(f.load(path, &err));
  CHECK_EQ(names(f).size(), 1u);
  std::this_thread::sleep_for(std::chrono::milliseconds(20));
  write("{\"workers\":[{\"name\":\"alpha\",\"endpoint\":\"" + a.url + "\"},{\"name\":\"beta\",\"endpoint\":\"" + b.url + "\"}]}");
  CHECK(has(names(f), "beta"));                     // hot add
  CHECK(reachable(f, "beta"));
  std::this_thread::sleep_for(std::chrono::milliseconds(20));
  write("{\"workers\":[{\"name\":\"alpha\",\"endpoint\":\"" + a.url + "\"}]}");
  CHECK(!has(names(f), "beta"));                    // hot remove
}

TEST(discover_false_and_pinned_entries_use_the_registry_exactly) {
  Node a("alpha", {});
  Node b("beta", {a.url});
  CHECK(wait_for([&] { return a.mesh->state_of("beta") == "alive"; }));
  TmpDir td;
  std::string path = td.path + "/fleet.json";
  { std::ofstream f(path); f << "{\"discover\":false,\"workers\":[{\"name\":\"alpha\",\"endpoint\":\"" << a.url << "\"}]}"; }
  Fleet f;
  f.discovery.ttl = 0;
  std::string err;
  CHECK(f.load(path, &err));
  CHECK_EQ(names(f).size(), 1u);                    // beta is in the mesh and not in the file: discovery is off
  Fleet p = make_fleet({{"alpha", a.url}});
  WorkerEntry pinned; pinned.name = "beta"; pinned.endpoint = "http://127.0.0.1:9"; pinned.pin = true;
  p.add(pinned);
  CHECK_EQ(endpoint_of(p, "beta"), std::string("http://127.0.0.1:9"));   // pinned: the mesh does not move it
  CHECK(!reachable(p, "beta"));
}

TEST(the_registry_in_a_file_can_hold_a_default_token_file_and_discover_key) {
  TmpDir td;
  std::string path = td.path + "/fleet.json";
  { std::ofstream f(path); f << "{\"token_file\":\"/nonexistent/tok\",\"workers\":[{\"name\":\"x\",\"endpoint\":\"http://127.0.0.1:9\"}]}"; }
  Fleet f;
  std::string err;
  CHECK(f.load(path, &err));
  CHECK_EQ(f.discovery.token_file, std::string("/nonexistent/tok"));
  CHECK(f.discovery.enabled);
}

TEST_MAIN()
