// SPDX-License-Identifier: BSD-2-Clause
// The mesh on real nodes over loopback: membership from one seed, failure detection with no coordinator, a job that survives its owner
// dying, an owner that stays owner while alive, an old owner that steps down after a partition heals, and recovery from a checkpoint
// directory when every node that held the job is gone.
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>

#include <chrono>
#include <fstream>
#include <future>
#include <memory>
#include <thread>

#include "api.hpp"
#include "auth.hpp"
#include "checkpoint.hpp"
#include "client.hpp"
#include "fake_s3.hpp"
#include "http.hpp"
#include "job_client.hpp"
#include "mdns.hpp"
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
  MeshOptions mo;
  std::string url;
  int port = 0;
  Node(const std::string& n, const std::vector<std::string>& seeds, const std::string& checkpoint = "", const std::string& state = "",
       std::shared_ptr<CheckpointSink> sink = nullptr, const MdnsOptions* mdns = nullptr, const std::string& src_dir = "", double forget_after = 21600, int probe_timeout = 1) : name(n) {
    farm.reset(new Farm(make_cfg((state.empty() ? td.path : state) + "/s")));
    farm->set_auth_open(true);
    farm->start_loop();
    serve();
    url = "http://127.0.0.1:" + std::to_string(port);
    mo.self = n; mo.endpoint = url; mo.state_dir = (state.empty() ? td.path : state) + "/s"; mo.checkpoint_dir = checkpoint; mo.sink = sink; mo.seeds = seeds; mo.src_dir = src_dir;
    if (mdns) { mo.mdns = true; mo.mdns_opt = *mdns; mo.mdns_interval = 0.3; }
    mo.interval = 0.1; mo.suspect_after = 0.4; mo.dead_after = 0.9; mo.replicas = 2; mo.forget_after = forget_after; mo.dead_probe = 0.2; mo.probe_timeout = probe_timeout;
    mesh.reset(new Mesh(mo));
    farm->set_mesh(mesh.get());
    mesh->start();
  }
  void serve() {
    srv.reset(new HttpServer([this](const Request& rq) { return handle_request(*farm, auth, rq); }));
    std::string err;
    srv->listen_tcp("127.0.0.1:" + std::to_string(port), &err);
    srv->start();
    port = srv->port();
  }
  void partition() { if (mesh) mesh->set_paused(true); if (srv) { srv->stop(); srv.reset(); } }   // cut both ways; the node itself keeps running
  void heal() { if (!srv) serve(); if (mesh) mesh->set_paused(false); }
  void die() { partition(); if (mesh) mesh->stop(); if (farm) farm->shutdown(); }   // the host is gone: tasks killed, no gossip
  ~Node() { partition(); if (mesh) mesh->stop(); if (farm) farm->shutdown(); }
  Json get(const std::string& path) { return FarmClient(url, "", 5).call("GET", path).body; }
  Json post(const std::string& path, const Json& body) { return FarmClient(url, "", 5).call("POST", path, body.dump()).body; }
  std::string state_of(const std::string& n) { return mesh->state_of(n); }
};
Json sh_job(const std::string& script, const std::string& key, int retries = 3) {
  Json spec = Json(Json::Obj{{"kind", Json("sh")}, {"args", Json(Json::Arr{Json(script)})}});
  return Json(Json::Obj{{"spec", spec}, {"key", Json(key)}, {"retries", Json(retries)}, {"unreachable_after", Json(1.0)}});
}
int count_lines(const std::string& path, const std::string& want) {
  std::ifstream f(path);
  std::string l;
  int n = 0;
  while (std::getline(f, l)) n += (l == want);
  return n;
}
std::string job_state(Node& n, const std::string& key) { return n.get("/v1/mesh/jobs/" + key).get("record").get("state").str(); }
}  // namespace

TEST(nodes_find_each_other_from_a_single_seed) {
  Node a("alpha", {});
  Node b("beta", {a.url});
  Node c("gamma", {a.url});
  CHECK(wait_for([&] { return a.state_of("beta") == "alive" && a.state_of("gamma") == "alive"; }));
  // b and c never named each other: they learned of each other through a, with no coordinator
  CHECK(wait_for([&] { return b.state_of("gamma") == "alive" && c.state_of("beta") == "alive"; }));
  CHECK_EQ(b.get("/v1/mesh/members").get("members").arr().size(), 3u);
}

TEST(a_dead_node_is_detected_by_every_survivor_and_a_returning_one_is_alive_again) {
  Node a("alpha", {});
  Node b("beta", {a.url});
  Node c("gamma", {a.url});
  CHECK(wait_for([&] { return a.state_of("gamma") == "alive" && b.state_of("gamma") == "alive"; }));
  c.partition();
  CHECK(wait_for([&] { return a.state_of("gamma") == "dead" && b.state_of("gamma") == "dead"; }));
  CHECK_EQ(a.state_of("beta"), std::string("alive"));
  c.heal();
  CHECK(wait_for([&] { return a.state_of("gamma") == "alive" && b.state_of("gamma") == "alive"; }));
}

TEST(a_job_survives_its_owner_dying_and_runs_exactly_once) {
  Node a("alpha", {});
  Node b("beta", {a.url});
  Node c("gamma", {a.url});
  CHECK(wait_for([&] { return a.state_of("beta") == "alive" && a.state_of("gamma") == "alive" && b.state_of("gamma") == "alive"; }));
  TmpDir shared;
  std::string marker = shared.path + "/m";
  Json rec = a.post("/v1/mesh/jobs", sh_job("echo start >> " + marker + "; sleep 3; echo end >> " + marker, "j1"));
  CHECK_EQ(rec.get("owner").str(), std::string("alpha"));
  CHECK_EQ(rec.get("replicas").arr().size(), 2u);
  CHECK(wait_for([&] { return count_lines(marker, "start") >= 1; }));
  a.die();                                       // the owner's whole host goes away
  // a survivor sees the owner dead, claims the job with a higher epoch, and finishes it
  CHECK(wait_for([&] { return job_state(b, "j1") == "succeeded" || job_state(c, "j1") == "succeeded"; }, 40));
  Node& winner = job_state(b, "j1") == "succeeded" ? b : c;
  Json r = winner.get("/v1/mesh/jobs/j1").get("record");
  CHECK(r.get("epoch").as_int() >= 2);
  CHECK(r.get("owner").str() != std::string("alpha"));
  CHECK_EQ(count_lines(marker, "end"), 1);       // completed once: the lost attempt died with its host, the takeover ran it again
}

TEST(an_owner_that_is_alive_keeps_its_job_and_nobody_takes_it_over) {
  Node a("alpha", {});
  Node b("beta", {a.url});
  Node c("gamma", {a.url});
  CHECK(wait_for([&] { return a.state_of("beta") == "alive" && a.state_of("gamma") == "alive" && b.state_of("gamma") == "alive"; }));
  a.post("/v1/mesh/jobs", sh_job("sleep 2; echo ok", "j2"));
  CHECK(wait_for([&] { return job_state(a, "j2") == "succeeded"; }, 20));
  Json r = a.get("/v1/mesh/jobs/j2").get("record");
  CHECK_EQ(r.get("epoch").as_int(), 1);
  CHECK_EQ(r.get("owner").str(), std::string("alpha"));
  CHECK_EQ(r.get("attempts").arr().size(), 1u);
}

TEST(an_old_owner_steps_down_when_a_partition_heals_and_the_job_still_runs_once) {
  Node a("alpha", {});
  Node b("beta", {a.url});
  Node c("gamma", {a.url});
  CHECK(wait_for([&] { return a.state_of("beta") == "alive" && a.state_of("gamma") == "alive" && b.state_of("gamma") == "alive"; }));
  TmpDir shared;
  std::string marker = shared.path + "/m";
  a.post("/v1/mesh/jobs", sh_job("echo start >> " + marker + "; sleep 3; echo end >> " + marker, "j3"));
  CHECK(wait_for([&] { return count_lines(marker, "start") >= 1; }));
  a.partition();                                  // alpha is alive but unreachable: the others cannot tell it from dead
  CHECK(wait_for([&] { return b.state_of("alpha") == "dead" && c.state_of("alpha") == "dead"; }));
  CHECK(wait_for([&] { return job_state(b, "j3") == "succeeded" || job_state(c, "j3") == "succeeded"; }, 40));
  a.heal();
  // alpha learns of the higher epoch and does not own the job any more
  CHECK(wait_for([&] { return a.get("/v1/mesh/jobs/j3").get("record").get("owner").str() != "alpha"; }, 20));
  CHECK_EQ(count_lines(marker, "end"), 1);
}

TEST(a_checkpoint_directory_recovers_a_job_when_every_node_that_held_it_is_gone) {
  TmpDir shared, ckpt;
  std::string marker = shared.path + "/m";
  {
    Node a("alpha", {}, ckpt.path);
    a.post("/v1/mesh/jobs", sh_job("echo start >> " + marker + "; sleep 4; echo end >> " + marker, "j4"));
    CHECK(wait_for([&] { return count_lines(marker, "start") >= 1; }));
    a.die();
  }
  // a new node with a fresh state directory and the same checkpoint directory: the only memory of the job is the checkpoint
  Node d("delta", {}, ckpt.path);
  CHECK(wait_for([&] { return job_state(d, "j4") == "succeeded"; }, 40));
  Json r = d.get("/v1/mesh/jobs/j4").get("record");
  CHECK_EQ(r.get("owner").str(), std::string("delta"));
  CHECK(r.get("epoch").as_int() >= 2);
  CHECK_EQ(count_lines(marker, "end"), 1);
}

// The real farmctl binary against a live mesh, when its path is given in FARMCTL (Bazel sets it; run by hand otherwise).
std::string run_cmd(const std::string& cmd) {
  std::string out;
  FILE* f = popen((cmd + " 2>&1").c_str(), "r");
  if (!f) return out;
  char b[4096];
  size_t n;
  while ((n = fread(b, 1, sizeof b, f)) > 0) out.append(b, n);
  pclose(f);
  return out;
}

TEST(farmctl_shows_the_mesh_and_submits_a_job_to_it) {
  const char* bin = getenv("FARMCTL");
  if (!bin) return;
  Node a("alpha", {});
  Node b("beta", {a.url});
  CHECK(wait_for([&] { return a.state_of("beta") == "alive"; }));
  bool has_mesh = false;
  for (const auto& f : a.get("/v1/capabilities").get("features").arr()) has_mesh = has_mesh || f.str() == "mesh";
  CHECK(has_mesh);                               // the fleet page shows a mesh column for nodes that say so
  std::string ctl = std::string(bin) + " --endpoint " + a.url;
  std::string members = run_cmd(ctl + " mesh members");
  CHECK(members.find("self alpha") != std::string::npos);
  CHECK(members.find("beta") != std::string::npos && members.find("alive") != std::string::npos);
  TmpDir shared;
  std::string marker = shared.path + "/m";
  std::string sub = run_cmd(ctl + " mesh submit --key jc1 --retries 1 sh 'echo ran >> " + marker + "'");
  CHECK(sub.find("jc1 owner alpha epoch 1") != std::string::npos);
  CHECK(wait_for([&] { return job_state(a, "jc1") == "succeeded"; }, 20));
  std::string jobs = run_cmd(ctl + " mesh jobs");
  CHECK(jobs.find("jc1") != std::string::npos && jobs.find("succeeded") != std::string::npos);
  CHECK(run_cmd(ctl + " --json mesh job jc1").find("\"key\":\"jc1\"") != std::string::npos);
  CHECK(run_cmd(ctl + " mesh jobs --local").find("jc1") != std::string::npos);
  CHECK_EQ(count_lines(marker, "ran"), 1);
}

TEST(a_node_with_no_seeds_joins_the_mesh_through_mdns) {
  MdnsOptions mo;
  mo.group = "127.0.0.1";                       // unicast on loopback: what the mDNS tests use instead of the multicast group
  mo.port = 36000 + (getpid() % 2000);
  Node a("alpha", {});
  MdnsAnnouncer ann;
  MdnsService svc;
  svc.instance = "alpha"; svc.host = "alpha.local"; svc.port = a.port; svc.addresses = {"127.0.0.1"};
  std::string err;
  CHECK(ann.start(mo, svc, &err));
  Node b("beta", {}, "", "", nullptr, &mo);      // no seeds: only the mDNS browse can lead it to alpha
  CHECK(wait_for([&] { return b.state_of("alpha") == "alive"; }, 20));
  CHECK(wait_for([&] { return a.state_of("beta") == "alive"; }, 20));   // alpha learned of beta from beta's gossip
  CHECK(b.farm->metrics().find("farmd_mesh_discovered_total 1") != std::string::npos);
  // a job submitted on beta is replicated to alpha: the mDNS-found peer is a full member, not just a name
  Json rec = b.post("/v1/mesh/jobs", sh_job("true", "jm1"));
  CHECK_EQ(rec.get("owner").str(), std::string("beta"));
  CHECK(wait_for([&] { return a.get("/v1/mesh/jobs/jm1").get("record").get("key").str() == "jm1"; }, 20));
  ann.stop();
}

TEST(a_replica_that_missed_the_final_state_catches_up_at_the_same_epoch) {
  Node a("alpha", {});
  Node b("beta", {a.url});
  CHECK(wait_for([&] { return a.state_of("beta") == "alive" && b.state_of("alpha") == "alive"; }));
  a.post("/v1/mesh/jobs", sh_job("sleep 2", "jr1"));
  CHECK(wait_for([&] { return b.get("/v1/mesh/jobs/jr1").get("record").get("key").str() == "jr1"; }));
  b.partition();                                  // beta stops hearing anything while the job finishes on alpha
  CHECK(wait_for([&] { return job_state(a, "jr1") == "succeeded"; }, 20));
  CHECK(job_state(b, "jr1") != "succeeded");
  b.heal();
  // same owner, same epoch: only the later update time tells beta its record is stale
  CHECK(wait_for([&] { return job_state(b, "jr1") == "succeeded"; }, 20));
  CHECK_EQ(b.get("/v1/mesh/jobs/jr1").get("record").get("epoch").as_int(), 1LL);
}

TEST(mesh_metrics_show_membership_a_dead_peer_and_the_takeover) {
  Node a("alpha", {});
  Node b("beta", {a.url});
  Node c("gamma", {a.url});
  CHECK(wait_for([&] { return b.state_of("alpha") == "alive" && b.state_of("gamma") == "alive" && c.state_of("beta") == "alive"; }));
  auto metrics = [](Node& n) { return n.farm->metrics(); };
  CHECK(wait_for([&] { return metrics(b).find("farmd_mesh_members{state=\"alive\"} 2") != std::string::npos; }));
  CHECK(metrics(b).find("farmd_mesh_gossip_rounds_total") != std::string::npos);
  TmpDir shared;
  std::string marker = shared.path + "/m";
  a.post("/v1/mesh/jobs", sh_job("echo start >> " + marker + "; sleep 3; echo end >> " + marker, "j7"));
  CHECK(wait_for([&] { return count_lines(marker, "start") >= 1; }));
  CHECK(metrics(a).find("farmd_mesh_jobs_owned 1") != std::string::npos);
  CHECK(wait_for([&] { return metrics(b).find("farmd_mesh_jobs_replicated 1") != std::string::npos || metrics(c).find("farmd_mesh_jobs_replicated 1") != std::string::npos; }));
  a.die();
  CHECK(wait_for([&] { return job_state(b, "j7") == "succeeded" || job_state(c, "j7") == "succeeded"; }, 40));
  // the finished state reaches both survivors, so look for the takeover on either one
  std::string mb = metrics(b), mc = metrics(c);
  CHECK(mb.find("farmd_mesh_takeovers_total 1") != std::string::npos || mc.find("farmd_mesh_takeovers_total 1") != std::string::npos);
  CHECK(mb.find("farmd_mesh_members{state=\"dead\"} 1") != std::string::npos && mc.find("farmd_mesh_members{state=\"dead\"} 1") != std::string::npos);
  CHECK(mb.find("farmd_mesh_epoch_max 2") != std::string::npos || mb.find("farmd_mesh_epoch_max 3") != std::string::npos);
  std::string m = mb;
  CHECK(m.find("farmd_mesh_gossip_failures_total 0") == std::string::npos);   // it did try the dead peer
}

TEST(an_s3_checkpoint_recovers_a_job_when_every_node_that_held_it_is_gone) {
  TmpDir shared;
  tu::FakeS3 s3;
  std::string marker = shared.path + "/m";
  {
    Node a("alpha", {}, "", "", std::make_shared<S3Sink>(s3.options()));
    a.post("/v1/mesh/jobs", sh_job("echo start >> " + marker + "; sleep 4; echo end >> " + marker, "j5"));
    CHECK(wait_for([&] { return count_lines(marker, "start") >= 1; }));
    CHECK(a.mesh->flush_checkpoints(5));
    a.die();
  }
  CHECK(s3.puts >= 1);
  // a node with a fresh state directory and no other copy: the object store is the only memory of the job
  Node d("delta", {}, "", "", std::make_shared<S3Sink>(s3.options()));
  CHECK(wait_for([&] { return job_state(d, "j5") == "succeeded"; }, 40));
  Json r = d.get("/v1/mesh/jobs/j5").get("record");
  CHECK_EQ(r.get("owner").str(), std::string("delta"));
  CHECK(r.get("epoch").as_int() >= 2);
  CHECK_EQ(count_lines(marker, "end"), 1);
  CHECK(d.mesh->flush_checkpoints(5));
  // the takeover's record is the one stored now: highest epoch, finished
  std::string err;
  std::vector<std::string> bodies;
  CHECK(S3Sink(s3.options()).load(&bodies, &err));
  CHECK_EQ(bodies.size(), 1u);
  Json stored;
  CHECK(Json::parse(bodies[0], &stored, &err));
  CHECK_EQ(stored.get("state").str(), std::string("succeeded"));
}

TEST(an_object_store_outage_does_not_stop_jobs_and_the_ledger_catches_up) {
  TmpDir shared;
  tu::FakeS3 s3;
  s3.down = true;
  std::string marker = shared.path + "/m";
  Node a("alpha", {}, "", "", std::make_shared<S3Sink>(s3.options()));
  a.post("/v1/mesh/jobs", sh_job("echo ran >> " + marker, "j6"));
  CHECK(wait_for([&] { return job_state(a, "j6") == "succeeded"; }, 20));   // the job path never waited for the store
  CHECK_EQ(count_lines(marker, "ran"), 1);
  CHECK(!a.mesh->flush_checkpoints(0.3));     // still queued
  CHECK(a.farm->metrics().find("farmd_mesh_checkpoint_pending 1") != std::string::npos);
  CHECK(a.farm->metrics().find("farmd_mesh_checkpoint_failures_total 0") == std::string::npos);
  CHECK(a.farm->metrics().find("farmd_mesh_checkpoint_last_success_age_seconds -1") != std::string::npos);   // never succeeded yet
  s3.down = false;
  CHECK(a.mesh->flush_checkpoints(10));       // retried until the store came back
  CHECK(a.farm->metrics().find("farmd_mesh_checkpoint_pending 0") != std::string::npos);
  CHECK(a.farm->metrics().find("farmd_mesh_checkpoint_last_success_age_seconds -1") == std::string::npos);
  std::string err;
  std::vector<std::string> bodies;
  CHECK(S3Sink(s3.options()).load(&bodies, &err));
  CHECK_EQ(bodies.size(), 1u);
  Json stored;
  CHECK(Json::parse(bodies[0], &stored, &err));
  CHECK_EQ(stored.get("state").str(), std::string("succeeded"));   // the final state, not an intermediate one
}

// ---- registry staleness (docs/roadmap/farm-registry-rcca-20261228.md)

namespace {
// A TCP port that accepts connections (the kernel queues them) and never answers: an advertised address that is up but wedged, or a firewall
// that swallows the reply. Calls to it end only by their own timeout.
struct SilentPort {
  int fd = -1, port = 0;
  SilentPort() {
    fd = socket(AF_INET, SOCK_STREAM, 0);
    struct sockaddr_in a;
    memset(&a, 0, sizeof a);
    a.sin_family = AF_INET; a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    bind(fd, reinterpret_cast<struct sockaddr*>(&a), sizeof a);
    listen(fd, 128);
    socklen_t l = sizeof a;
    getsockname(fd, reinterpret_cast<struct sockaddr*>(&a), &l);
    port = ntohs(a.sin_port);
  }
  ~SilentPort() { if (fd >= 0) close(fd); }
  std::string url() const { return "http://127.0.0.1:" + std::to_string(port); }
};
long long self_of(Node& n, const char* field) { Json ms = n.get("/v1/mesh/members"); for (const auto& m : ms.get("members").arr()) if (m.get("name").str() == n.name) return m.get(field).as_int(); return -1; }
long long self_hb(Node& n) { return self_of(n, "hb"); }
}  // namespace

TEST(a_peer_that_never_answers_does_not_stall_the_heartbeat) {
  // Before: a gossip round waited for its slowest call, so one wedged peer stretched the heartbeat from 1 s to the call's timeout and every
  // other node, with dead_after 15 s, saw this one flap between alive and dead (the 2026-12-28 fleet: ~90 s per tick against an unreachable
  // address, 1 heartbeat per 90 s).
  SilentPort silent;
  Node a("alpha", {silent.url()}, "", "", nullptr, nullptr, "", 21600, 2);    // each call to the silent peer takes 2 s
  Node b("beta", {a.url});
  CHECK(wait_for([&] { return a.state_of("beta") == "alive"; }));
  long long h0 = self_hb(a);
  std::this_thread::sleep_for(std::chrono::milliseconds(1500));
  CHECK(self_hb(a) - h0 >= 8);                                              // ~0.1 s per heartbeat, whatever the silent peer does
  CHECK_EQ(b.state_of("alpha"), std::string("alive"));
}

TEST(a_peer_that_looks_dead_is_probed_and_alive_the_moment_it_answers) {
  Node a("alpha", {});
  Node b("beta", {a.url});
  CHECK(wait_for([&] { return a.state_of("beta") == "alive"; }));
  b.partition();
  CHECK(wait_for([&] { return a.state_of("beta") == "dead"; }));
  std::this_thread::sleep_for(std::chrono::milliseconds(1500));             // dead for a good while: dead is not terminal
  b.heal();
  CHECK(wait_for([&] { return a.state_of("beta") == "alive"; }, 5));
}

TEST(a_node_whose_peers_hold_a_newer_incarnation_of_it_outbids_it) {
  // The node restarted with its clock behind its last run: peers hold inc N for it and would ignore its inc < N forever.
  Node a("alpha", {});
  long long mine = self_of(a, "inc");
  Json peer = Json(Json::Obj{{"name", Json("alpha")}, {"endpoint", Json(a.url)}, {"inc", Json(mine + 5000000)}, {"hb", Json(3)}});
  Json body = Json(Json::Obj{{"from", Json(Json::Obj{{"name", Json("zeta")}, {"endpoint", Json("http://127.0.0.1:9")}, {"inc", Json(1)}, {"hb", Json(1)}})},
                             {"members", Json(Json::Arr{peer})}, {"jobs", Json::array()}});
  a.post("/v1/mesh/gossip", body);
  long long after = self_of(a, "inc");
  CHECK(after > mine + 5000000);
  CHECK(a.farm->metrics().find("farmd_mesh_refuted_total 1") != std::string::npos);
}

TEST(the_incarnation_never_goes_back_across_a_restart_even_when_the_clock_does) {
  TmpDir td;
  std::string state = td.path + "/st";
  mkdir(state.c_str(), 0755);
  mkdir((state + "/s").c_str(), 0755);
  mkdir((state + "/s/mesh").c_str(), 0755);
  long long future = static_cast<long long>(std::chrono::duration<double>(std::chrono::system_clock::now().time_since_epoch()).count() * 1000) + 3600000LL * 24;
  { std::ofstream f(state + "/s/mesh/incarnation"); f << future; }          // the previous run, by a clock that is now behind
  Node a("alpha", {}, "", state);
  long long inc = self_of(a, "inc");
  CHECK(inc > future);
}

TEST(a_long_dead_peer_is_forgotten_and_a_new_incarnation_of_it_is_taken_back) {
  Node a("alpha", {});
  std::unique_ptr<Node> b(new Node("beta", {a.url}));
  CHECK(wait_for([&] { return a.state_of("beta") == "alive"; }));
  std::string old_url = b->url;
  b->die();
  b.reset();
  CHECK(wait_for([&] { return a.state_of("beta") == "dead"; }));
  // alpha forgets after 21600 s by default; here the node is built with a short forget_after
  Node c("gamma", {a.url});
  Node f("forgetful", {c.url}, "", "", nullptr, nullptr, "", 1.0);
  CHECK(wait_for([&] { return f.state_of("beta") == "dead" || f.state_of("beta") == "unknown"; }));
  CHECK(wait_for([&] { return f.state_of("beta") == "unknown"; }, 8));      // dropped from the table...
  for (int i = 0; i < 30; ++i) {                                             // ...and the old word about it, still gossiped by others, never makes it alive again
    CHECK(f.state_of("beta") != "alive");
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
  }
  Node b2("beta", {a.url});                                                 // it returns: new process, new incarnation, new endpoint
  CHECK(wait_for([&] { return f.state_of("beta") == "alive"; }, 8));
  CHECK(f.farm->metrics().find("farmd_mesh_forgotten_total 0") == std::string::npos);
}

namespace {
struct DownSink : CheckpointSink {
  bool put(const std::string&, long long, const std::string&, std::string* err) override { *err = "store down"; return false; }
  bool load(std::vector<std::string>*, std::string*) override { return true; }
};
}  // namespace

TEST(stopping_the_mesh_returns_while_the_object_store_is_down) {
  // Regression guard for the SIGTERM wedge hunt (docs/roadmap/farm-registry-rcca-20261228.md): a dead store, with a record queued, must not hold
  // Mesh::stop() (the writer gives up on a failed record when it is stopping).
  TmpDir shared;
  Node a("alpha", {}, "", "", std::make_shared<DownSink>());
  a.post("/v1/mesh/jobs", sh_job("true", "stopjob"));
  CHECK(wait_for([&] { return job_state(a, "stopjob") == "succeeded"; }, 20));
  CHECK(!a.mesh->flush_checkpoints(0.2));
  auto fut = std::async(std::launch::async, [&] { a.mesh->stop(); });
  CHECK(fut.wait_for(std::chrono::seconds(15)) == std::future_status::ready);
}


TEST(job_keys_and_task_ids_are_told_apart_and_states_map_to_exits) {
  CHECK(looks_like_task_id("1798682062-746fb8bd"));
  CHECK(!looks_like_task_id("job-1798689596-d1185257"));
  CHECK(!looks_like_task_id("LINUX-linux64-amd64-r3"));
  CHECK(!looks_like_task_id("1798682062-"));
  CHECK(!looks_like_task_id("-746fb8bd"));
  CHECK(!looks_like_task_id("17986a-746f"));
  CHECK_EQ(job_exit("succeeded"), 0);
  CHECK_EQ(job_exit("cancelled"), 130);
  CHECK_EQ(job_exit("retries-exhausted"), 6);
  CHECK_EQ(job_exit("refused"), 6);
  CHECK(job_terminal("gave-up") && job_terminal("succeeded") && !job_terminal("running"));
}

TEST(a_client_submits_waits_and_reads_the_log_of_a_durable_job_by_its_key) {
  Node a("alpha", {});
  Node b("beta", {a.url});
  CHECK(wait_for([&] { return a.state_of("beta") == "alive" && b.state_of("alpha") == "alive"; }));
  DurableJobs dj{FarmClient(a.url, "", 5)};
  CHECK(dj.available());
  Json spec = Json(Json::Obj{{"kind", Json("sh")}, {"args", Json(Json::Arr{Json("echo from-the-job")})}});
  Reply r = dj.submit(spec, "dj1", 2, "");
  CHECK(r.ok());
  CHECK_EQ(dj.wait("dj1", "test", true, 0.2, 30), 0);
  Reply jr = dj.job("dj1");
  CHECK(jr.ok());
  CHECK_EQ(jr.body.get("record").get("state").str(), std::string("succeeded"));
  long long skipped = 0;
  Reply lg = dj.logs("dj1", false, &skipped);     // from whichever worker ran the attempt
  CHECK(lg.ok());
  CHECK(lg.raw.find("from-the-job") != std::string::npos);
  CHECK_EQ(dj.wait("no-such-job", "test", true, 0.2, 5), static_cast<int>(kJobNotFound));
  Json fail = Json(Json::Obj{{"kind", Json("sh")}, {"args", Json(Json::Arr{Json("exit 3")})}});
  CHECK(dj.submit(fail, "dj2", 2, "").ok());
  CHECK_EQ(dj.wait("dj2", "test", true, 0.2, 30), static_cast<int>(kJobFailed));   // a program that fails is a result, not retried
}

TEST(a_client_still_gets_the_end_of_a_job_after_the_node_it_submitted_through_dies) {
  Node a("alpha", {});
  Node b("beta", {a.url});
  Node c("gamma", {a.url});
  CHECK(wait_for([&] { return a.state_of("beta") == "alive" && a.state_of("gamma") == "alive" && b.state_of("gamma") == "alive"; }));
  TmpDir shared;
  std::string marker = shared.path + "/m";
  DurableJobs dj{FarmClient(a.url, "", 5)};
  CHECK(dj.available());                           // learns beta and gamma while alpha is up
  Json spec = Json(Json::Obj{{"kind", Json("sh")}, {"args", Json(Json::Arr{Json("echo start >> " + marker + "; sleep 3; echo end >> " + marker)})}});
  CHECK(dj.submit(spec, "dj3", 3, "").ok());
  CHECK(wait_for([&] { return count_lines(marker, "start") >= 1; }));
  a.die();                                         // the node the client talks to, and the job's owner, is gone
  CHECK_EQ(dj.wait("dj3", "test", true, 0.3, 60), 0);   // the client asks the other members; a survivor took the job over and finished it
  CHECK_EQ(count_lines(marker, "end"), 1);
}

TEST_MAIN()

TEST(a_node_announces_the_source_shards_it_holds_and_peers_find_and_fetch_them) {
  TmpDir cache;
  const std::string s1(64, 'a'), s2(64, 'b'), s3(64, 'c');
  auto put = [&](const std::string& sha, const std::string& body) { std::ofstream(cache.path + "/" + sha, std::ios::binary) << body; };
  put(s1, "shard one"); put(s2, "shard two");
  std::ofstream(cache.path + "/not-a-digest") << "ignored";
  Node a("alpha", {}, "", "", nullptr, nullptr, cache.path);
  Node b("beta", {a.url});
  auto holders = [&](Node& n, const std::string& sha) {
    Json body = Json(Json::Obj{{"sha", Json(Json::Arr{Json(sha)})}});
    return n.post("/v1/mesh/src", body).get("holders").get(sha).arr().size();
  };
  CHECK(wait_for([&] { return holders(b, s1) == 1 && holders(b, s2) == 1; }));
  CHECK_EQ(holders(b, s3), 0u);
  CHECK_EQ(holders(a, s1), 0u);                                    // a node does not list itself: its own cache is read directly
  // the shard is served as plain bytes, and an unknown one is a 404
  CHECK_EQ(FarmClient(a.url, "", 5).call("GET", "/v1/src/" + s1).raw, std::string("shard one"));
  CHECK_EQ(FarmClient(a.url, "", 5).call("GET", "/v1/src/" + s3).status, 404);
  CHECK_EQ(FarmClient(a.url, "", 5).call("GET", "/v1/src/../../etc/passwd").status, 404);
  // a shard that arrives later is announced through a new generation
  put(s3, "shard three");
  CHECK(wait_for([&] { return holders(b, s3) == 1; }));
  CHECK(b.farm->metrics().find("farmd_src_peer_shards 3") != std::string::npos || b.farm->metrics().find("farmd_src_peer_shards") == std::string::npos);
  CHECK(a.farm->metrics().find("farmd_src_shards 3") != std::string::npos);
  // after the first full list, a change travels as a delta (the add and del of the generations in between), and the result is the same set
  CHECK(wait_for([&] { return b.farm->metrics().find("farmd_src_index_deltas_total 0\n") == std::string::npos; }));
  unlink((cache.path + "/" + s1).c_str());
  CHECK(wait_for([&] { return holders(b, s1) == 0 && holders(b, s2) == 1 && holders(b, s3) == 1; }));
  Json full = FarmClient(a.url, "", 5).call("GET", "/v1/src/index").body;
  std::string inst = full.get("inst").str();
  CHECK(!inst.empty() && full.get("shards").arr().size() == 2u);
  Json same = FarmClient(a.url, "", 5).call("GET", "/v1/src/index?since=" + std::to_string(full.get("gen").as_int()) + "&inst=" + inst).body;
  CHECK(same.get("delta").as_bool() && same.get("add").arr().empty() && same.get("del").arr().empty());
  Json other = FarmClient(a.url, "", 5).call("GET", "/v1/src/index?since=0&inst=somebody-else").body;   // another incarnation: the whole list, never a delta
  CHECK(!other.get("delta").as_bool(false) && other.get("shards").arr().size() == 2u);
  Json packed = FarmClient(a.url, "", 5).call("GET", "/v1/src/index?packed=1").body;   // the full list as one string of digests: what the pullers ask for
  CHECK(!packed.has("shards") && packed.get("packed").str().size() == 2u * 64u);
  CHECK(packed.get("packed").str().find(s2) != std::string::npos && packed.get("packed").str().find(s3) != std::string::npos);
  // a bigger shard is served in full from its file, not from memory (the holder reads 64 KiB at a time): 3 MiB, byte for byte
  std::string big(3 << 20, 'q');
  for (size_t i = 0; i < big.size(); i += 4099) big[i] = static_cast<char>(i % 251);
  const std::string sb(64, 'd');
  put(sb, big);
  CHECK_EQ(FarmClient(a.url, "", 30).call("GET", "/v1/src/" + sb).raw == big, true);
  // a dead holder is not offered
  a.partition();
  CHECK(wait_for([&] { return holders(b, s2) == 0; }));
}
