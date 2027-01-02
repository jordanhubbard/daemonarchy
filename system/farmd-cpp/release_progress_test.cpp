// SPDX-License-Identifier: BSD-2-Clause
// The driver-to-UI progress channel: the rate and ETA, the snapshot writer, reading a release.err, the feed (stale, finished, missing, damaged) and
// the fleet server's /api/progress.
#include <filesystem>
#include <fstream>
#include <ctime>
#include <unistd.h>

#include "fleet.hpp"
#include "release_progress.hpp"
#include "testutil.hpp"
#include "ui.hpp"

using namespace farmd;
using namespace farmd::drv::release;

namespace {
void put(const std::string& path, const std::string& text) { std::ofstream f(path, std::ios::binary); f << text; }
Json row(const std::string& name, const std::string& gate, const std::string& abi, long long targets, long long built, long long running, long long ready, long long waiting, long long failed = 0, long long blocked = 0) {
  Json m = Json::object();
  m["name"] = name; m["gate"] = gate; m["abi"] = abi; m["targets"] = targets; m["built"] = built; m["running"] = running; m["ready"] = ready;
  m["waiting"] = waiting; m["failed"] = failed; m["blocked"] = blocked;
  return m;
}
const char* kErr =
    "farm: /x/farm-release.json (--config)\n"
    "gc before: amd64-a: freed 7.7 GiB (disk 20% -> 19%), 5 output bases removed\n"
    "published 2172 shards of 87998af1b69e in 7 s\n"
    "workers up: 7 of 7\n"
    "graph: 6583 nodes, 16510 edges, from the cache or file\n"
    "base        blocking [amd64] ready 258, running 0, built 0/2541, failed 0, blocked 0, waiting 2283; workers up 7\n"
    "everything  advisory [amd64] ready 453, running 0, built 0/3304, failed 0, blocked 0, waiting 2851; workers up 7\n"
    "parallelism [amd64]: 11 chunks running (794 nodes), 787 ready nodes for 12 free slots (the ready set is the most that could start now), 4895 waiting on dependencies; cores busy 1 of 48\n"
    "base        blocking [amd64] ready 100, running 50, built 300/2541, failed 0, blocked 0, waiting 2091; workers up 6; excluded: w9 (slow)\n"
    "everything  advisory [amd64] ready 300, running 60, built 150/3304, failed 2, blocked 10, waiting 2782; workers up 6\n"
    "parallelism [amd64]: 7 chunks running (585 nodes), 659 ready nodes for 4 free slots (the ready set is the most that could start now), 2093 waiting on dependencies; cores busy 28 of 48\n";
}  // namespace

TEST(rate_needs_a_minute_and_follows_the_window) {
  RateTracker rt(600, 1800);
  rt.add("k", 0, 0);
  CHECK(rt.rate_per_min("k", 0) < 0);
  rt.add("k", 30, 10);
  CHECK(rt.rate_per_min("k", 30) < 0);   // spans less than a minute
  rt.add("k", 120, 120);
  CHECK(rt.rate_per_min("k", 120) > 59.9 && rt.rate_per_min("k", 120) < 60.1);
  // the speed drops: the window forgets the fast start
  rt.add("k", 1000, 120);
  rt.add("k", 1600, 180);
  double r = rt.rate_per_min("k", 1600);
  CHECK(r > 5.9 && r < 6.1);
  CHECK_EQ(eta_seconds(60, 6), 600.0);
  CHECK(eta_seconds(60, 0) < 0);
  CHECK_EQ(eta_seconds(0, 0), 0.0);
}

TEST(rows_get_rates_eta_and_gates_sum) {
  RateTracker rt;
  Json run = Json::object();
  run["stage"] = "building";
  for (int i = 0; i < 3; i++) {
    Json ms = Json::array();
    ms.push(row("base", "blocking", "amd64", 1000, 100 * i, 10, 5, 900 - 100 * i));
    ms.push(row("everything", "advisory", "amd64", 2000, 0, 0, 0, 2000));
    annotate_rates(&ms, &rt, 60.0 * i);
    run["manifests"] = ms;
  }
  const Json& b = run.get("manifests").arr()[0];
  CHECK(b.get("rate_per_min").as_double() > 99 && b.get("rate_per_min").as_double() < 101);
  CHECK(b.get("eta_s").is_number());
  CHECK_EQ(b.get("eta_s").as_int(), 429);   // 5 ready + 10 running + 700 waiting = 715 at 100 a minute
  CHECK(run.get("manifests").arr()[1].get("eta_s").is_null());   // nothing built yet: no ETA, not a division by zero
  summarize(&run);
  CHECK_EQ(run.get("gates").get("blocking").get("built").as_int(), 200);
  CHECK_EQ(run.get("gates").get("blocking").get("targets").as_int(), 1000);
  CHECK_EQ(run.get("gates").get("blocking").get("eta_s").as_int(), 429);
  CHECK(run.get("gates").get("advisory").get("eta_s").is_null());
  CHECK_EQ(run.get("phase").str(), "blockers");
  // the blockers are built: only the advisory manifest is left
  Json ms = Json::array();
  ms.push(row("base", "blocking", "amd64", 1000, 1000, 0, 0, 0));
  ms.push(row("everything", "advisory", "amd64", 2000, 1100, 10, 0, 890));
  run["manifests"] = ms;
  summarize(&run);
  CHECK_EQ(run.get("phase").str(), "advisory");
  CHECK(run.get("gates").get("blocking").get("done").as_bool());
  run["stage"] = "finished";
  summarize(&run);
  CHECK(!run.has("phase"));
}

TEST(writer_records_stages_and_replaces_the_file_whole) {
  tu::TmpDir td;
  std::string p1 = td.path + "/progress/run1.json", p2 = td.path + "/rel/release.progress.json";
  Progress pr;
  CHECK(!pr.enabled());
  pr.stage("gc");   // disabled: nothing happens
  Json base = Json::object();
  base["run_id"] = "run1"; base["command"] = "release";
  pr.open({p1, p2}, base);
  auto read = [&](const std::string& p) { Json j; std::string e; std::ifstream f(p); std::string t((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>()); CHECK(Json::parse(t, &j, &e)); return j; };
  CHECK_EQ(read(p1).get("stage").str(), "starting");
  pr.stage("gc", "cleaning");
  pr.stage("gc", "cleaning more");
  pr.stage("sync");
  Json f = Json::object();
  Json ms = Json::array();
  ms.push(row("base", "blocking", "amd64", 10, 2, 1, 3, 4));
  f["manifests"] = ms;
  pr.merge(f);
  pr.stage("building");
  Json j = read(p2);
  CHECK_EQ(j.get("schema").str(), "daemonarchy-progress/1");
  CHECK_EQ(j.get("run_id").str(), "run1");
  CHECK_EQ(j.get("stage").str(), "building");
  CHECK_EQ(j.get("stages").arr().size(), static_cast<size_t>(3));   // gc once, sync, building
  CHECK_EQ(j.get("phase").str(), "blockers");
  CHECK_EQ(j.get("gates").get("blocking").get("targets").as_int(), 10);
  CHECK_EQ(read(p1).dump(), j.dump());
  // no temporary file is left behind
  int n = 0;
  for (auto& e : std::filesystem::directory_iterator(td.path + "/progress")) { (void)e; n++; }
  CHECK_EQ(n, 1);
}

TEST(release_err_gives_the_stage_rows_parallelism_and_a_rate) {
  Json r = parse_release_err(kErr, "", 15, 10000, "rel");
  CHECK_EQ(r.get("stage").str(), "building");
  CHECK_EQ(r.get("phase").str(), "blockers");
  CHECK_EQ(r.get("manifests").arr().size(), static_cast<size_t>(2));
  const Json& base = r.get("manifests").arr()[0];
  CHECK_EQ(base.get("name").str(), "base");
  CHECK_EQ(base.get("gate").str(), "blocking");
  CHECK_EQ(base.get("built").as_int(), 300);   // the latest line of each manifest wins
  CHECK_EQ(base.get("targets").as_int(), 2541);
  CHECK_EQ(base.get("waiting").as_int(), 2091);
  CHECK(base.get("rate_per_min").is_null());   // two progress lines are 15 s apart: not a minute yet
  CHECK_EQ(r.get("workers").get("up").as_int(), 6);
  CHECK_EQ(r.get("workers").get("total").as_int(), 7);
  CHECK_EQ(r.get("workers").get("excluded_text").str(), "w9 (slow)");
  CHECK_EQ(r.get("parallelism").get("amd64").get("cores_busy").as_int(), 28);
  CHECK_EQ(r.get("parallelism").get("amd64").get("ready_width").as_int(), 659);
  CHECK_EQ(r.get("parallelism").get("amd64").get("cores_total").as_int(), 48);
  // the stage before the first manifest line
  std::string head = kErr;
  head = head.substr(0, head.find("graph:"));
  CHECK_EQ(parse_release_err(head, "", 15, 10000, "rel").get("stage").str(), "sync");
  CHECK_EQ(parse_release_err("gc before: a: freed 1 GiB\n", "", 15, 10000, "rel").get("stage").str(), "gc");
  CHECK_EQ(parse_release_err(head + "graph: reading the dependency graph\n", "", 15, 10000, "rel").get("stage").str(), "graph");
  // many progress blocks: the rate is from the trailing window, blocks 15 s apart
  std::string many;
  for (int i = 0; i < 41; i++)
    many += "base        blocking [amd64] ready 5, running 5, built " + std::to_string(i * 10) + "/1000, failed 0, blocked 0, waiting " + std::to_string(990 - i * 10) + "; workers up 3\n";
  Json m = parse_release_err(many, "", 15, 10000, "rel");
  const Json& b = m.get("manifests").arr()[0];
  CHECK(b.get("rate_per_min").as_double() > 39.9 && b.get("rate_per_min").as_double() < 40.1);   // 10 every 15 s
  CHECK(b.get("eta_s").as_int() > 0);
}

TEST(release_err_takes_failed_roots_and_the_end_from_the_report) {
  const char* rep = R"({"command":"release","commit":"abc","complete":true,"exit_status":1,"interrupted":false,
    "manifests":[{"name":"base","abis":{"amd64":{"failed":[{"label":"//x:y","worker":"w1","task":"t1","blocks":42,"blocked_examples":["//a:b","//c:d"]}]}}},
                 {"name":"desktop","abis":{"amd64":{"failed":[{"label":"//x:y","worker":"w1","task":"t1","blocks":42}]}}}]})";
  Json r = parse_release_err(kErr, rep, 15, 10000, "rel");
  CHECK_EQ(r.get("stage").str(), "failed");
  CHECK_EQ(r.get("exit_status").as_int(), 1);
  CHECK_EQ(r.get("failed_roots").arr().size(), static_cast<size_t>(1));   // the same root in two manifests once
  CHECK_EQ(r.get("failed_roots").arr()[0].get("blocks").as_int(), 42);
  CHECK_EQ(r.get("failed_roots").arr()[0].get("examples").arr().size(), static_cast<size_t>(2));
  Json r3 = parse_release_err(kErr, R"({"complete":true,"exit_status":3,"manifests":[]})", 15, 10000, "rel");
  CHECK_EQ(r3.get("stage").str(), "finished");   // only advisory failures
  Json rc = parse_release_err(kErr, R"({"complete":true,"exit_status":130,"interrupted":true,"manifests":[]})", 15, 10000, "rel");
  CHECK_EQ(rc.get("stage").str(), "interrupted");
  CHECK_EQ(parse_release_err(kErr, "this is not json", 15, 10000, "rel").get("stage").str(), "building");   // a damaged report changes nothing
}

TEST(feed_is_tolerant_of_stale_missing_damaged_and_old) {
  tu::TmpDir td;
  auto snap = [&](const std::string& id, const std::string& stage, long long updated) {
    Json j = Json::object();
    j["schema"] = kProgressSchema; j["run_id"] = id; j["stage"] = stage; j["updated"] = updated; j["command"] = "release";
    Json ms = Json::array();
    ms.push(row("base", "blocking", "amd64", 10, 5, 1, 1, 3));
    j["manifests"] = ms;
    put(td.path + "/" + id + ".json", j.dump());
  };
  FeedOptions o;
  o.dirs = {td.path + "/nope", td.path};   // a directory that is not there is not an error
  CHECK_EQ(load_progress(o, 1000).get("runs").arr().size(), static_cast<size_t>(0));
  snap("live", "building", 990);
  snap("silent", "building", 700);
  snap("done", "finished", 500);
  snap("ancient", "finished", 1);
  snap("lost", "building", 1);
  put(td.path + "/damaged.json", "{\"schema\": \"daemonarchy-progress/1\", \"run_");
  put(td.path + "/other.json", R"({"schema":"something-else"})");
  put(td.path + "/live.json.tmp123", "garbage");
  o.keep_finished = 600; o.keep_stale = 900;
  Json f = load_progress(o, 1000);
  CHECK_EQ(f.get("schema").str(), "daemonarchy-progress-feed/1");
  const auto& runs = f.get("runs").arr();
  CHECK_EQ(runs.size(), static_cast<size_t>(3));   // live, silent, done; ancient and lost are dropped
  CHECK_EQ(runs[0].get("run_id").str(), "live");   // newest first
  CHECK(runs[0].get("live").as_bool());
  CHECK(!runs[0].get("stale").as_bool());
  CHECK_EQ(runs[1].get("run_id").str(), "silent");
  CHECK(runs[1].get("stale").as_bool());
  CHECK(!runs[1].get("live").as_bool());
  CHECK_EQ(runs[1].get("age_s").as_int(), 300);
  CHECK_EQ(runs[1].get("manifests").arr()[0].get("built").as_int(), 5);   // the last numbers are kept
  CHECK_EQ(runs[2].get("run_id").str(), "done");
  CHECK(runs[2].get("terminal").as_bool());
  CHECK(!runs[2].get("stale").as_bool());
}

TEST(feed_reads_a_release_err_and_its_run_directory) {
  tu::TmpDir td;
  std::string run = td.path + "/release-1";
  put(td.path + "/x", "");
  std::filesystem::create_directories(run);
  put(run + "/release.err", kErr);
  FeedOptions o;
  o.files = {run + "/release.err"};
  Json f = load_progress(o, static_cast<double>(time(nullptr)) + 5);
  CHECK_EQ(f.get("runs").arr().size(), static_cast<size_t>(1));
  CHECK_EQ(f.get("runs").arr()[0].get("run_id").str(), "release-1");
  CHECK(f.get("runs").arr()[0].get("live").as_bool());
  o.files = {run};   // the directory of a run: no snapshot there, so its release.err
  CHECK_EQ(load_progress(o, static_cast<double>(time(nullptr))).get("runs").arr().size(), static_cast<size_t>(1));
  // a snapshot in the directory wins over the log
  Json j = Json::object();
  j["schema"] = kProgressSchema; j["run_id"] = "release-1"; j["stage"] = "building"; j["updated"] = static_cast<long long>(time(nullptr)); j["detail"] = "from the driver";
  put(run + "/release.progress.json", j.dump());
  CHECK_EQ(load_progress(o, static_cast<double>(time(nullptr))).get("runs").arr()[0].get("detail").str(), "from the driver");
  o.files = {run + "/missing.err"};
  CHECK_EQ(load_progress(o, 1).get("runs").arr().size(), static_cast<size_t>(0));
}

TEST(fleet_serves_the_feed_and_the_page_shows_it) {
  tu::TmpDir td;
  Json j = Json::object();
  j["schema"] = kProgressSchema; j["run_id"] = "r"; j["stage"] = "graph"; j["updated"] = static_cast<long long>(time(nullptr)); j["command"] = "ports";
  put(td.path + "/r.json", j.dump());
  Fleet fl;
  fl.progress_dirs = {td.path};
  Request rq;
  rq.method = "GET"; rq.path = "/api/progress";
  Response r = fl.handle(rq);
  CHECK_EQ(r.status, 200);
  Json out;
  std::string e;
  CHECK(Json::parse(r.body, &out, &e));
  CHECK_EQ(out.get("runs").arr().size(), static_cast<size_t>(1));
  CHECK_EQ(out.get("runs").arr()[0].get("command").str(), "ports");
  CHECK(out.get("runs").arr()[0].get("live").as_bool());
  std::string page = ui_fleet_page();
  CHECK(page.find("/api/progress") != std::string::npos);
  CHECK(page.find("limited by the dependency graph") != std::string::npos);
  CHECK(page.find("http://") == std::string::npos && page.find("https://") == std::string::npos && page.find("<script src") == std::string::npos);   // no external resources
}

TEST(fleet_body_sums_the_manifest_rows_per_abi) {
  Json snap = Json::object();
  snap["stage"] = "building"; snap["command"] = "ports"; snap["commit"] = "0123456789abcdef"; snap["started"] = 1000;
  Json rows = Json::array();
  rows.push(row("base", "blocking", "amd64", 100, 40, 5, 10, 45, 2));
  rows.push(row("desktop", "advisory", "amd64", 50, 10, 1, 5, 34));
  rows.push(row("base", "blocking", "aarch64", 80, 8, 2, 4, 66));
  snap["manifests"] = rows;
  snap["failed_roots"] = Json(Json::Arr{Json(Json::Obj{{"abi", Json("amd64")}, {"label", Json("//pkgs/x:y")}})});
  Json b = fleet_body(snap);
  CHECK_EQ(b.get("state").str(), "running");
  CHECK_EQ(b.get("title").str(), "ports 0123456789ab");
  CHECK_EQ(b.get("abis").get("amd64").get("total").as_int(), 150);
  CHECK_EQ(b.get("abis").get("amd64").get("done").as_int(), 50);
  CHECK_EQ(b.get("abis").get("amd64").get("failed_count").as_int(), 2);
  CHECK_EQ(b.get("abis").get("aarch64").get("running").as_int(), 2);
  CHECK_EQ(b.get("failed").arr()[0].str(), "amd64: //pkgs/x:y");
  snap["stage"] = "finished"; snap["exit_status"] = 0;
  CHECK_EQ(fleet_body(snap).get("state").str(), "done");
  snap["exit_status"] = 1;
  CHECK_EQ(fleet_body(snap).get("state").str(), "failed");
  snap["stage"] = "interrupted";
  CHECK_EQ(fleet_body(snap).get("state").str(), "cancelled");
}

TEST(progress_publishes_to_the_fleet_service) {
  std::mutex mu;
  std::vector<std::pair<std::string, std::string>> got;   // path, body
  HttpServer srv([&](const Request& rq) {
    std::lock_guard<std::mutex> g(mu);
    got.push_back({rq.path + " " + rq.header("authorization"), rq.body});
    return Response();
  });
  std::string err;
  CHECK(srv.listen_tcp("127.0.0.1:0", &err));
  srv.start();
  tu::TmpDir td;
  put(td.path + "/tok", "sekret\n");
  Progress p;
  p.open(std::vector<std::string>{td.path + "/run-1.json"}, Json(Json::Obj{{"run_id", Json("run-1")}, {"command", Json("ports")}, {"commit", Json("abcdef0123456789")}}));
  p.set_fleet("http://127.0.0.1:" + std::to_string(srv.port()), td.path + "/tok");
  p.stage("building", "chunks running");
  CHECK(tu::wait_for([&] { std::lock_guard<std::mutex> g(mu); return !got.empty(); }, 5));
  {
    std::lock_guard<std::mutex> g(mu);
    CHECK_EQ(got[0].first, std::string("/v1/builds/run-1 Bearer sekret"));
    CHECK(got[0].second.find("\"state\":\"running\"") != std::string::npos);
  }
  p.stage("finished");   // the end goes at once, whatever the throttle says
  CHECK(tu::wait_for([&] { std::lock_guard<std::mutex> g(mu); return got.size() >= 2; }, 5));
  srv.stop();
  // an unreachable service never fails or blocks the run
  Progress q;
  q.open(std::vector<std::string>{td.path + "/run-2.json"}, Json(Json::Obj{{"run_id", Json("run-2")}}));
  q.set_fleet("http://127.0.0.1:1", "");
  q.stage("building");
  CHECK(std::ifstream(td.path + "/run-2.json").good());
}

TEST(a_component_build_says_what_it_builds_and_is_not_a_release) {
  Json c = fleet_body(Json(Json::Obj{{"command", Json("release")}, {"commit", Json(std::string(40, 'a'))}, {"component", Json("//pkgs/core/cat:cat +1")}}));
  CHECK_EQ(c.get("title").str(), std::string("build: //pkgs/core/cat:cat +1"));
  CHECK_EQ(c.get("kind").str(), std::string("component"));
  Json r = fleet_body(Json(Json::Obj{{"command", Json("release")}, {"commit", Json(std::string(40, 'a'))}}));
  CHECK_EQ(r.get("title").str(), std::string("release aaaaaaaaaaaa"));
  CHECK_EQ(r.get("kind").str(), std::string("release"));
}

TEST(a_heartbeat_rewrites_the_snapshot_while_the_driver_reports_nothing) {
  tu::TmpDir td;
  Progress p;
  const std::string path = td.path + "/hb.json";
  p.open(std::vector<std::string>{path}, Json(Json::Obj{{"run_id", Json("hb")}}));
  Heartbeat beat(p, 0.05);
  std::remove(path.c_str());
  CHECK(tu::wait_for([&] { return std::ifstream(path).good(); }, 5));
}

TEST_MAIN()
