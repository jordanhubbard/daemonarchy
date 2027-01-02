// SPDX-License-Identifier: BSD-2-Clause
// The farm driver partitions deterministically by ABI and CPU weight, parses Bazel logs, hands a lost worker's share on, and keeps hosts out of the
// repository (port of tests/farm.py, against a scripted farm).
#include <algorithm>
#include <thread>

#include "farm_fake_env.hpp"
#include "testutil.hpp"

using namespace tu;

namespace {
std::vector<Worker> workers() {
  Worker a, b, c;
  a.name = "a"; a.abi = "amd64"; a.cpus = 24; a.ssh = {"ssh", "x"};
  b.name = "b"; b.abi = "amd64"; b.cpus = 8; b.ssh = {"ssh", "y"};
  c.name = "c"; c.abi = "aarch64"; c.cpus = 8; c.ssh = {"ssh", "z"};
  return {a, b, c};
}
size_t count_of(const std::map<std::string, std::vector<std::string>>& m, const std::string& k) { auto it = m.find(k); return it == m.end() ? 0 : it->second.size(); }
}  // namespace

TEST(a_chunk_asks_for_24_gib_of_disk_or_the_most_the_worker_advertises) {
  Worker w;
  CHECK_EQ(chunk_disk_bytes(w, 32LL << 30), 24LL << 30);
  CHECK_EQ(chunk_disk_bytes(w, 8LL << 30), 8LL << 30);
  CHECK_EQ(chunk_disk_bytes(w, 4LL << 30), 0LL);   // nothing above the farmd default: leave it
  CHECK_EQ(chunk_disk_bytes(w, 0), 0LL);           // the worker did not say
}

TEST(partition_is_complete_disjoint_and_deterministic) {
  std::vector<std::string> targets;
  for (int i = 0; i < 200; i++) { char b[40]; snprintf(b, sizeof b, "//pkgs/t%03d:t", i); targets.push_back(b); }
  auto w = workers();
  std::vector<Worker> amd = {w[0], w[1]};
  auto one = partition(targets, amd);
  std::vector<std::string> rev(targets.rbegin(), targets.rend());
  std::vector<Worker> ramd = {w[1], w[0]};
  auto two = partition(rev, ramd);
  CHECK(one == two);
  std::vector<std::string> got;
  for (const auto& kv : one) got.insert(got.end(), kv.second.begin(), kv.second.end());
  std::sort(got.begin(), got.end());
  std::vector<std::string> sorted = targets;
  std::sort(sorted.begin(), sorted.end());
  CHECK(got == sorted);
  CHECK_EQ(std::set<std::string>(got.begin(), got.end()).size(), targets.size());
}

TEST(partition_weights_by_cpu) {
  std::vector<std::string> targets;
  for (int i = 0; i < 400; i++) targets.push_back("//x:t" + std::to_string(i));
  auto w = workers();
  auto one = partition(targets, {w[0], w[1]});
  CHECK_EQ(count_of(one, "a"), 300u);
  CHECK_EQ(count_of(one, "b"), 100u);
}

TEST(costly_targets_go_to_the_big_worker_and_stay_deterministic) {
  std::vector<std::string> targets;
  for (int i = 0; i < 2; i++) targets.push_back("//big:" + std::to_string(i));
  for (int i = 0; i < 60; i++) targets.push_back("//small:" + std::to_string(i));
  Costs costs = {{"//big:", 100}};
  auto w = workers();
  auto one = partition(targets, {w[0], w[1]}, costs);
  std::vector<std::string> rev(targets.rbegin(), targets.rend());
  CHECK(one == partition(rev, {w[0], w[1]}, costs));
  size_t total = 0, big = 0;
  for (const auto& kv : one) total += kv.second.size();
  for (const auto& t : one["a"]) if (t.rfind("//big", 0) == 0) big++;
  CHECK_EQ(total, targets.size());
  CHECK_EQ(big, 2u);
}

TEST(abi_grouping) {
  auto w = workers();
  auto g = group_by_abi(w);
  CHECK_EQ(g["amd64"].size(), 2u);
  CHECK_EQ(g["amd64"][0]->name, std::string("a"));
  CHECK_EQ(g["amd64"][1]->name, std::string("b"));
  CHECK_EQ(g["aarch64"].size(), 1u);
  CHECK_EQ(g["aarch64"][0]->name, std::string("c"));
}

TEST(bazel_logs_are_parsed_for_actions_cache_hits_and_tests) {
  std::string log = "INFO: Elapsed time: 12.5s, Critical Path: 3.00s\n"
                    "INFO: 40 processes: 30 remote cache hit, 10 local.\n"
                    "Executed 2 out of 5 tests: 5 tests pass.\n//tests:x_py   (cached) PASSED in 0.1s\n"
                    "//tests:y_sh   FAILED in 0.2s\n";
  Json r = parse_log(log);
  CHECK_EQ(r.get("actions").as_int(), 40);
  CHECK_EQ(r.get("remote_cache_hit").as_int(), 30);
  CHECK_EQ(r.get("local_actions").as_int(), 10);
  CHECK_EQ(r.get("hit_rate").as_double(), 0.75);
  CHECK_EQ(r.get("bazel_elapsed_s").as_double(), 12.5);
  CHECK_EQ(r.get("tests_executed").as_int(), 2);
  CHECK_EQ(r.get("tests_total").as_int(), 5);
  CHECK_EQ(r.get("tests_pass").as_int(), 5);
  CHECK_EQ(r.get("tests_cached_hits").as_int(), 1);
  CHECK_EQ(r.get("failed").arr().size(), 1u);
  CHECK_EQ(r.get("failed").arr()[0].str(), std::string("//tests:y_sh"));
  CHECK(r.get("skipped_uploads").arr().empty());
  Json wrote = parse_log("WARNING: /src/pkgs/devel/libevent/BUILD.bazel:1:15: Skipping uploading outputs because of concurrent modifications with "
                         "--guard_against_concurrent_changes enabled: pkgs/devel/libevent/src/configure was modified during execution\n");
  CHECK_EQ(wrote.get("skipped_uploads").arr().size(), 1u);
  Json empty = parse_log("nothing here\n");
  CHECK(empty.get("hit_rate").is_null());
  CHECK(empty.get("bazel_elapsed_s").is_null());
  CHECK(!empty.has("tests_executed"));
}

TEST(a_lost_workers_share_goes_to_a_healthy_worker_of_the_same_abi_at_once) {
  auto w = workers();
  std::mutex mu;
  std::vector<std::pair<std::string, std::string>> calls;
  std::map<std::string, std::vector<std::string>> shares = {{"a", {"//a:t"}}, {"b", {"//b:t"}}, {"c", {"//c:t"}}};
  Failover fo(w, "r1", shares, [&](const Worker& wk, const std::string& run_id, const std::vector<std::string>&) {
    { std::lock_guard<std::mutex> l(mu); calls.push_back({wk.name, run_id}); }
    if (run_id == "r1" && (wk.name == "b" || wk.name == "c")) throw WorkerLost("lost: " + wk.name);
    Json r = Json::object(); r["name"] = wk.name; r["passed"] = true;
    return r;
  });
  std::map<std::string, Json> res;
  std::map<std::string, std::string> err;
  parallel(w, [&](const Worker& wk) { return fo.run(wk); }, &res, &err);
  CHECK_EQ(fo.moved().size(), 1u);                       // c is the only aarch64 worker: nobody can take its share
  CHECK_EQ(fo.moved()["b"], std::string("a"));
  CHECK(std::find(calls.begin(), calls.end(), std::make_pair(std::string("a"), std::string("r1-b"))) != calls.end());
  CHECK_EQ(err.size(), 1u);
  CHECK(err.count("c") == 1);
  CHECK_EQ(res["b"].get("name").str(), std::string("a (for b)"));
}

TEST(run_one_raises_worker_lost_after_the_grace_period) {
  FarmConfig c = make_config({{"a", "amd64"}});
  c.lost_after = 300;
  c.cache_url = "http://c";
  c.workers[0].farmd = "";
  c.workers[0].jobs = 1;
  FakeEnv env;
  env.tick = 200;   // the clock moves 200 s per look
  env.rsh_fn = [](const Worker&, const std::string& script, const std::string*) { ExecResult r; r.rc = script.find("test -f") == 0 ? 255 : 0; return r; };
  bool lost = false;
  try { run_one(env, c, make_profile(), c.workers[0], std::string(40, 'c'), "r", {"//x:t"}, "topup", 1); } catch (const WorkerLost&) { lost = true; }
  CHECK(lost);
}

TEST(a_share_killed_by_farmd_is_reported_not_waited_for) {
  FarmConfig c = make_config({{"a", "amd64"}});
  c.workers[0].jobs = 1;
  FakeEnv env;
  env.rsh_fn = [](const Worker&, const std::string& script, const std::string*) { ExecResult r; r.rc = script.find("test -f") == 0 ? 1 : 0; return r; };   // "done" never appears
  env.state_fn = [](const Worker&, const std::string&) { TaskInfo t; t.answered = true; t.state = "failed"; t.error = "wall time limit exceeded"; return t; };
  Json r = run_one(env, c, make_profile(), c.workers[0], std::string(40, 'c'), "r", {"//x:t"}, "topup", 1);
  CHECK(!r.get("passed").as_bool());
  CHECK(r.get("killed").str().find("wall time limit exceeded") != std::string::npos);
  CHECK_EQ(env.submitted.size(), 1u);   // the share went through farmd, not over ssh
  CHECK_EQ(env.submitted[0].second, std::string("farm-r-a"));
}

TEST(a_worker_whose_farmd_is_unreachable_falls_back_to_ssh_unless_farmd_only) {
  FarmConfig c = make_config({{"a", "amd64"}});
  FakeEnv env;
  env.away.insert("a");
  env.rsh_fn = [](const Worker&, const std::string& script, const std::string*) {
    ExecResult r; r.rc = 0;
    if (script.find("cat ") == 0 && script.find("/exit") != std::string::npos) r.out = "0\n";
    return r;
  };
  Json r = run_one(env, c, make_profile(), c.workers[0], std::string(40, 'c'), "r", {"//x:t"}, "topup", 1);
  CHECK(r.get("passed").as_bool());
  bool nohup = false;
  for (const auto& call : env.rsh_calls) nohup = nohup || call.second.find("nohup sh run.sh") != std::string::npos;
  CHECK(nohup);
  c.farmd_only = true;
  bool refused = false;
  try { run_one(env, c, make_profile(), c.workers[0], std::string(40, 'c'), "r", {"//x:t"}, "topup", 1); } catch (const std::runtime_error&) { refused = true; }
  CHECK(refused);
}

TEST(each_worker_builds_for_its_own_cpu_so_the_shared_cache_keeps_them_apart) {
  FarmConfig c;
  c.cache_url = "http://c";
  auto w = workers();
  w[0].workdir = "~/bz/farm"; w[0].out_root = "~/bz/farm-out"; w[2].workdir = "~/bz/farm"; w[2].out_root = "~/bz/farm-out";
  auto s0 = run_script(c, w[0], make_profile(), std::string(40, 'c'), "r", "topup");
  auto s2 = run_script(c, w[2], make_profile(), std::string(40, 'c'), "r", "topup");
  CHECK(s0.second.find("--config=freebsd-amd64") != std::string::npos);
  CHECK(s2.second.find("--config=freebsd-aarch64") != std::string::npos);
  CHECK(s0.second.find("--remote_upload_local_results --remote_accept_cached") != std::string::npos);
  auto fill = run_script(c, w[0], make_profile(), std::string(40, 'c'), "r", "fill");
  CHECK(fill.second.find("--noremote_accept_cached") != std::string::npos);
  auto proof = run_script(c, w[0], make_profile(), std::string(40, 'c'), "r", "proof");
  CHECK(proof.second.find("--noremote_upload_local_results") != std::string::npos);
  CHECK_EQ(s0.first, std::string("$HOME/bz/farm-out/r"));
}

TEST(incremental_sync_picks_the_closest_tree_the_worker_has) {
  std::map<std::string, std::string> known = {{"aaaaaaaaaaaa", std::string(40, 'a')}, {"bbbbbbbbbbbb", std::string(40, 'b')}, {"cccccccccccc", std::string(40, 'c')}};
  std::map<std::string, long long> sizes = {{std::string(40, 'a'), 900}, {std::string(40, 'b'), 3}, {std::string(40, 'c'), 50}};
  auto local = [&](const std::string& r) { auto it = known.find(r); return it == known.end() ? std::string() : it->second; };
  auto changed = [&](const std::string& a, const std::string&) { return sizes.at(a); };
  std::string n(40, 'n');
  CHECK_EQ(pick_base({"aaaaaaaaaaaa", "bbbbbbbbbbbb", "cccccccccccc", "dddddddddddd"}, n, local, changed), std::string(40, 'b'));
  CHECK_EQ(pick_base({"dddddddddddd"}, n, local, changed), std::string());   // a tree this checkout does not know cannot be diffed
  CHECK_EQ(pick_base({}, n, local, changed), std::string());
}

TEST(bazel_jobs_are_capped_by_memory) {
  Profile prof = make_profile(8);
  Worker w;
  w.jobs = 20; w.mem_gib = 31;
  CHECK_EQ(bazel_jobs(w, prof), 15);   // 20 compile jobs on 31 GiB got the Bazel server killed
  w.jobs = 6; w.mem_gib = 11;
  CHECK_EQ(bazel_jobs(w, prof), 5);
  w.jobs = 6; w.mem_gib = 64;
  CHECK_EQ(bazel_jobs(w, prof), 6);    // plenty of memory: the CPU count rules
  CHECK_EQ(bazel_jobs(Worker(), prof), 8);   // nothing known: the profile default
  Worker tiny; tiny.mem_gib = 1;
  CHECK_EQ(bazel_jobs(tiny, prof), 1);
}

TEST(the_bazel_flags_the_driver_passes_exist_in_bazel_9) {
  FarmConfig c; c.cache_url = "http://c";
  Worker w = workers()[0];
  w.mem_gib = 31; w.workdir = "~/bz/farm"; w.out_root = "~/bz/farm-out";
  auto s = run_script(c, w, make_profile(), std::string(40, 'c'), "r", "topup");
  CHECK(s.second.find("--local_resources=memory=HOST_RAM*.7") != std::string::npos);   // --local_ram_resources was removed: Bazel exits 2 before building anything
  CHECK(s.second.find("local_ram_resources") == std::string::npos);
}

TEST(dirs_expand_home) {
  FarmConfig c;
  Worker w; w.name = "a"; w.workdir = "~/bz/farm"; w.out_root = "~/bz/farm-out";
  auto d = dirs(c, w, "0123456789abcdef");
  CHECK_EQ(d.first, std::string("$HOME/bz/farm/0123456789ab"));
  CHECK_EQ(d.second, std::string("$HOME/bz/farm-out"));
  w.workdir = "/srv/farm";
  CHECK_EQ(dirs(c, w, "0123456789abcdef").first, std::string("/srv/farm/0123456789ab"));
}

TEST(example_config_is_placeholders) {
  // The tracked example names no host, address or key: bazel gives the test its data files beside the binary's runfiles.
  const char* paths[] = {"fleet/farm.example.json", "../_main/fleet/farm.example.json"};
  std::string text;
  for (const char* p : paths) { text = slurp(p); if (!text.empty()) break; }
  CHECK(!text.empty());
  Json j;
  std::string err;
  CHECK(Json::parse(text, &j, &err));
  FarmConfig c;
  CHECK(parse_config(j, &c, &err));
  CHECK(!c.workers.empty());
  for (const char* bad : {".local", "10.", "192.168.", "id_ed25519", "BEGIN"}) CHECK_MSG(text.find(bad) == std::string::npos, bad);
}

TEST(a_malformed_farm_config_is_refused_with_the_reason) {
  FarmConfig c;
  std::string err;
  CHECK(!parse_config(J("{\"workers\":[{\"name\":\"a\",\"abi\":\"amd64\"}]}"), &c, &err));
  CHECK(err.find("lacks 'ssh'") != std::string::npos);
  FarmConfig c2;
  CHECK(!parse_config(J("{\"workers\":[{\"name\":\"a\",\"abi\":\"sparc\",\"ssh\":[\"ssh\",\"x\"]}]}"), &c2, &err));
  CHECK(err.find("unknown abi") != std::string::npos);
  FarmConfig c3;
  CHECK(!parse_config(J("{\"workers\":[{\"name\":\"a\",\"abi\":\"amd64\",\"ssh\":[\"s\"]},{\"name\":\"a\",\"abi\":\"amd64\",\"ssh\":[\"s\"]}]}"), &c3, &err));
  CHECK(err.find("duplicate") != std::string::npos);
  FarmConfig c4;
  CHECK(parse_config(J("{\"cache_url\":\"http://c\",\"workers\":[{\"name\":\"a\",\"abi\":\"aarch64\",\"ssh\":[\"s\"],\"mem_gib\":11,\"cache_url\":\"http://r\"},"
                       "{\"name\":\"b\",\"abi\":\"amd64\",\"ssh\":[\"s\"]}]}"), &c4, &err));
  CHECK_EQ(c4.workers[0].cache_url, std::string("http://r"));
  CHECK_EQ(c4.workers[1].cache_url, std::string("http://c"));
  CHECK_EQ(c4.workers[0].mem_gib, 11.0);
  CHECK_EQ(c4.workers[1].workdir, std::string("~/bz/farm"));
}

TEST(farm_run_end_to_end_partitions_per_abi_places_shares_and_writes_the_report) {
  TmpDir td;
  mkdir((td.path + "/fleet").c_str(), 0755);
  { std::ofstream f(td.path + "/fleet/config.json"); f << "{\"bazel\":{\"config\":\"freebsd\",\"jobs\":4,\"excluded_tests\":[\"//t:skip\"]}}"; }
  { std::ofstream f(td.path + "/farm.json");
    f << "{\"cache_url\":\"http://c\",\"workers\":["
         "{\"name\":\"a\",\"abi\":\"amd64\",\"cpus\":3,\"ssh\":[\"ssh\",\"a\"]},{\"name\":\"b\",\"abi\":\"amd64\",\"cpus\":1,\"ssh\":[\"ssh\",\"b\"]},"
         "{\"name\":\"c\",\"abi\":\"aarch64\",\"ssh\":[\"ssh\",\"c\"]}]}"; }
  FakeEnv env;
  env.repo = td.path;
  env.git_fn = [](const std::vector<std::string>& a) { ExecResult r; r.rc = 0; r.out = a[0] == "rev-parse" ? std::string(40, 'c') + "\n" : ""; return r; };
  env.rsh_fn = [](const Worker&, const std::string& script, const std::string*) {
    ExecResult r; r.rc = 0;
    if (script.find(" query ") != std::string::npos) r.out = "//x:a\n//x:b\n//x:c\n//x:d\n//t:skip\nINFO: noise\n";
    else if (script.rfind("test -f ", 0) == 0 && script.find("/.synced") != std::string::npos) r.rc = 0;   // the tree is there
    else if (script.rfind("cat ", 0) == 0 && script.find("/exit") != std::string::npos) r.out = "0\n";
    else if (script.rfind("cat ", 0) == 0 && script.find("/seconds") != std::string::npos) r.out = "7\n";
    else if (script.rfind("cat ", 0) == 0 && script.find("bazel.log") != std::string::npos) r.out = "INFO: 4 processes: 4 remote cache hit.\n";
    return r;
  };
  std::string report = td.path + "/report.json";
  int rc = farm_command(env, {td.path + "/farm.json", "run", "HEAD", "--mode", "topup", "--report", report, "--poll", "0", "--repo", td.path});
  CHECK_EQ(rc, 0);
  Json rep = J(slurp(report));
  CHECK(rep.get("all_passed").as_bool());
  CHECK_EQ(rep.get("workers").arr().size(), 3u);
  long long amd = 0, arm = 0;
  for (const auto& w : rep.get("workers").arr()) (w.get("abi").str() == "amd64" ? amd : arm) += w.get("targets").as_int();
  CHECK_EQ(amd, 4);    // the skipped test is not built, and every target is built on its own ABI exactly once
  CHECK_EQ(arm, 4);
  CHECK_EQ(rep.get("workers").arr()[0].get("hit_rate").as_double(), 1.0);
  int rc2 = farm_command(env, {"plan", "--config", td.path + "/farm.json", "HEAD", "--repo", td.path});
  CHECK_EQ(rc2, 0);
  CHECK_EQ(farm_command(env, {td.path + "/farm.json", "run", "HEAD", "--mode", "proof", "--repo", td.path}), 1);   // proof needs exactly one worker
  CHECK_EQ(farm_command(env, {"bogus"}), 2);
}

TEST(a_worker_with_a_git_url_fetches_the_commit_itself_and_falls_back_to_the_archive) {
  FarmConfig c = make_config({{"a", "amd64"}});
  c.workers[0].workdir = "~/bz/farm"; c.workers[0].out_root = "~/bz/farm-out";
  c.workers[0].git_url = "https://example.org/repo.git";
  std::string commit(40, 'n');
  auto missing = [](const Worker&, const std::string& script, const std::string*) { ExecResult r; r.rc = script.find("test -f") == 0 ? 1 : 0; return r; };
  { FakeEnv env;
    std::string clone;
    env.rsh_fn = [&](const Worker& w, const std::string& script, const std::string* in) {
      if (script.find("git fetch") != std::string::npos) clone = script;
      return missing(w, script, in); };
    Json r = sync_one(env, c, c.workers[0], commit);
    CHECK_EQ(r.str(), std::string("cloned"));
    CHECK(env.archives.empty());                     // nothing went over ssh
    CHECK(clone.find("git fetch -q --depth 1 'https://example.org/repo.git' " + commit) != std::string::npos);   // the exact commit
    CHECK(clone.find("rm -rf .git") != std::string::npos);                                                        // the pack is not kept
    CHECK(clone.find("touch $HOME/bz/farm/nnnnnnnnnnnn/.synced") != std::string::npos); }
  // the fetch fails: the archive still puts the tree there
  { FakeEnv env;
    env.rsh_fn = [&](const Worker& w, const std::string& script, const std::string* in) {
      ExecResult r = missing(w, script, in);
      if (script.find("git fetch") != std::string::npos) { r.rc = 128; r.err = "could not resolve host"; }
      return r; };
    Json r = sync_one(env, c, c.workers[0], commit);
    CHECK_EQ(r.str(), std::string("synced"));
    CHECK_EQ(env.archives.size(), 1u); }
  // no git_url: as before
  { FarmConfig d = make_config({{"b", "amd64"}}); d.workers[0].workdir = "~/bz/farm"; d.workers[0].out_root = "~/bz/farm-out";
    FakeEnv env; env.rsh_fn = missing;
    CHECK_EQ(sync_one(env, d, d.workers[0], commit).str(), std::string("synced"));
    CHECK_EQ(env.archives.size(), 1u); }
  Json cfg = Json(Json::Obj{{"workers", Json(Json::Arr{Json(Json::Obj{{"name", Json("w")}, {"abi", Json("amd64")}, {"ssh", Json(Json::Arr{Json("ssh"), Json("h")})}, {"git_url", Json("https://example.org/r.git")}})})}});
  FarmConfig parsed; std::string err;
  CHECK(parse_config(cfg, &parsed, &err));
  CHECK_EQ(parsed.workers[0].git_url, std::string("https://example.org/r.git"));
}

TEST(the_shards_the_sysroot_and_systree_repository_rules_read_are_in_every_baseline) {
  // the shards of a commit: the loose ones, the kernel's (x86 is a shard of its own), a toolchain one, a package, the extras' package, the licences
  srcsync::ShardMap map(std::set<std::string>{".", "pkgs/.", "build", "pkgs/kernel/core", "pkgs/kernel/core/x86", "pkgs/kernel/core/amd64", "pkgs/kernel/linuxabi", "pkgs/kernel/linuxdrv",
                                              "pkgs/drivers", "pkgs/drivers/em", "pkgs/toolchain/llvm-project/libunwind", "pkgs/lang/flex", "pkgs/textproc/expat",
                                              "pkgs/other", "pkgs/other/big", "licenses/freebsd", "pkgs/core/share"});
  const std::string manifest =
      "F\tFlexLexer.h\tpkgs/lang/flex/src/FlexLexer.h\n"
      "F\t__libunwind_config.h\tpkgs/toolchain/llvm-project/libunwind/include/__libunwind_config.h\n"
      "A\tamd64\tx86/_types.h\tpkgs/kernel/core/x86/include/_types.h\n"
      "L\tstdint.h\tsys/stdint.h\n";
  const std::string module =
      "freebsd_sysroot(\n    name = \"freebsd_sysroot\",\n    extras = [\n        \"pkgs/textproc/expat/lib/expat.h\",\n        \"pkgs/textproc/expat/lib/expat_external.h\",\n    ],\n)\n";
  std::set<std::string> got = workspace_repo_shards(map, manifest, module);
  CHECK(got.count("pkgs/lang/flex"));                                  // a file of the manifest
  CHECK(got.count("pkgs/toolchain/llvm-project/libunwind"));
  CHECK(got.count("pkgs/kernel/core/x86"));                            // the headers msibsd and macdaemon lacked: x86/_types.h is sys/x86/include
  CHECK(got.count("pkgs/textproc/expat"));                             // the extras, read from MODULE.bazel
  CHECK(got.count("licenses/freebsd"));                                // read by name
  CHECK(got.count("pkgs/kernel/core") && got.count("pkgs/kernel/core/amd64"));   // @systree: all of the kernel tree
  CHECK(got.count("pkgs/kernel/linuxabi") && got.count("pkgs/kernel/linuxdrv") && got.count("pkgs/drivers") && got.count("pkgs/drivers/em"));
  CHECK(!got.count("pkgs/other") && !got.count("pkgs/other/big"));      // nothing else
  // no MODULE.bazel text, an empty manifest: the by-name reads and the @systree directories remain
  std::set<std::string> least = workspace_repo_shards(map, "", "");
  CHECK(least.count("pkgs/kernel/core/x86") && !least.count("pkgs/lang/flex"));
  // the baseline of a worker has them
  FarmConfig c = make_config({{"a", "amd64"}});
  std::set<std::string> plain = LazyTrees::baseline_shards(c);
  CHECK(!plain.count("pkgs/kernel/core/x86"));
  c.lazy_extra_base = got;
  CHECK(LazyTrees::baseline_shards(c).count("pkgs/kernel/core/x86"));
}

TEST(sync_puts_a_tree_on_a_worker_by_diff_when_it_has_a_near_one_and_by_archive_when_it_has_none) {
  FarmConfig c = make_config({{"a", "amd64"}});
  c.workers[0].workdir = "~/bz/farm"; c.workers[0].out_root = "~/bz/farm-out";
  std::string commit(40, 'n'), old_commit(40, 'o');
  // the tree is already there
  { FakeEnv env; Json r = sync_one(env, c, c.workers[0], commit); CHECK_EQ(r.str(), std::string("present")); CHECK(env.archives.empty()); }
  auto missing = [](const Worker&, const std::string& script, const std::string*) { ExecResult r; r.rc = script.find("test -f") == 0 ? 1 : 0; return r; };
  // no tree at all: the whole commit is archived to the worker
  { FakeEnv env; env.rsh_fn = missing;
    Json r = sync_one(env, c, c.workers[0], commit);
    CHECK_EQ(r.str(), std::string("synced"));
    CHECK_EQ(env.archives.size(), 1u);
    CHECK(env.archives[0].find("tar -x -C $HOME/bz/farm/nnnnnnnnnnnn && touch $HOME/bz/farm/nnnnnnnnnnnn/.synced") != std::string::npos); }
  // a near tree: its copy plus the diff, sent on standard input
  { FakeEnv env;
    std::string stdin_seen;
    env.rsh_fn = [&](const Worker& w, const std::string& script, const std::string* in) {
      ExecResult r = missing(w, script, in);
      if (script.find("ls -1t") != std::string::npos) r.out = "oooooooooooo\n";
      if (script.find("git apply") != std::string::npos && in) stdin_seen = *in;
      return r; };
    env.git_fn = [&](const std::vector<std::string>& a) { ExecResult r; r.rc = 0;
      if (a[0] == "rev-parse") r.out = a.back() == "oooooooooooo^{commit}" ? old_commit + "\n" : "";
      else if (a[0] == "diff" && a[1] == "--name-only") r.out = "a\nb\n";
      else if (a[0] == "diff") r.out = "DIFF-BYTES";
      return r; };
    Json r = sync_one(env, c, c.workers[0], commit);
    CHECK(r.str().find("incremental from oooooooooooo (10 bytes of diff)") == 0);
    CHECK_EQ(stdin_seen, std::string("DIFF-BYTES"));
    CHECK(env.archives.empty());
    // the diff does not apply: the whole tree is sent
    FakeEnv env2; env2.git_fn = env.git_fn;
    env2.rsh_fn = [&](const Worker& w, const std::string& script, const std::string* in) { ExecResult r = env.rsh_fn(w, script, in); if (script.find("git apply") != std::string::npos) { r.rc = 1; r.err = "patch failed"; } return r; };
    Json r2 = sync_one(env2, c, c.workers[0], commit);
    CHECK_EQ(r2.str(), std::string("synced"));
    CHECK_EQ(env2.archives.size(), 1u); }
  // a failed archive is an error naming the worker
  { FakeEnv env; env.rsh_fn = missing; env.archive_rc = 1;
    std::string what;
    try { sync_one(env, c, c.workers[0], commit); } catch (const std::exception& e) { what = e.what(); }
    CHECK(what.find("a: sync failed") == 0); }
}

namespace {
// A published commit of two shards in a directory store, and a worker whose farmd runs the srcsync jobs the test scripts.
struct ShardFarm {
  TmpDir td;
  std::shared_ptr<srcsync::Store> store{srcsync::make_dir_store(td.path + "/store").release()};
  FarmConfig c = make_config({{"a", "amd64"}});
  std::string commit = std::string(40, 'n');
  std::vector<std::string> bodies;               // request bodies of the POSTs the worker's farmd received
  std::string assemble_fail;                     // non-empty: the assemble job fails with this
  int assemble_status = 202;                     // 404: a farmd without the endpoint
  ShardFarm() {
    c.workers[0].workdir = "~/bz/farm"; c.workers[0].out_root = "~/bz/farm-out";
    c.workers[0].peer_url = "http://a:7391/v1/src"; c.workers[0].mesh = "http://a:7391";
    c.workers[0].store_endpoint = "http://10.0.2.2:9100";
    store->put("shards/" + std::string(64, '1'), "one");
    store->put("shards/" + std::string(64, '2'), "two");
    c.manifest = J("{\"version\":1,\"commit\":\"" + commit + "\",\"shards\":[{\"path\":\"pkgs/a\",\"sha256\":\"" + std::string(64, '1') + "\",\"size\":3},"
                   "{\"path\":\".\",\"sha256\":\"" + std::string(64, '2') + "\",\"size\":3}]}");
    c.shards = true;
    c.store = store;
    c.srcsync_peers = {"http://a:7391/v1/src", "http://b:7391/v1/src"};
    c.srcsync_mesh = {"http://m:7391"};
  }
  void script(FakeEnv& env, const std::string& listing = "") {
    env.rsh_fn = [this, listing](const Worker&, const std::string& s, const std::string*) {
      ExecResult r;
      r.rc = 0;
      if (s.rfind("test -f ", 0) == 0) r.rc = 1;
      else if (s.find("printf '%s\\n' \"$HOME\"") != std::string::npos) r.out = "/home/u\n/home/u/bz/farm\n";
      else if (s.find("ls -1t") != std::string::npos) r.out = listing;
      return r;
    };
    env.farmd_fn = [this](const Worker&, const std::string& m, const std::string& path, const std::string& body) {
      FarmdReply r;
      r.answered = true;
      if (m == "POST") bodies.push_back(path + " " + body);
      if (m == "POST" && path == "/v1/srcsync/gc") { r.status = 202; r.body = "{\"id\":\"s1\",\"state\":\"running\"}"; }
      else if (m == "POST" && path == "/v1/srcsync/assemble") {
        r.status = assemble_status;
        r.body = assemble_status == 404 ? "{\"error\":\"not_found\"}" : "{\"id\":\"s2\",\"state\":\"running\"}";
      } else if (m == "GET" && path == "/v1/srcsync/jobs/s1") { r.status = 200; r.body = "{\"id\":\"s1\",\"state\":\"done\",\"result\":{\"trees_removed\":0}}"; }
      else if (m == "GET" && path == "/v1/srcsync/jobs/s2") {
        r.status = 200;
        r.body = assemble_fail.empty() ? "{\"id\":\"s2\",\"state\":\"done\",\"result\":{\"cached\":0,\"fetched\":2,\"peer\":1,\"store\":1,\"reused\":5,\"mesh\":1,\"seconds\":1.5}}"
                                       : "{\"id\":\"s2\",\"state\":\"failed\",\"error\":\"" + assemble_fail + "\",\"log\":[\"started\",\"12 shards fetched\"]}";
      } else r.status = 404;
      return r;
    };
  }
};
}  // namespace

TEST(sync_has_the_workers_farmd_assemble_the_tree_from_the_published_shards) {
  ShardFarm f;
  FakeEnv env;
  f.script(env, "oooooooooooo\n");
  std::string old_commit(40, 'o');
  env.git_fn = [&](const std::vector<std::string>& a) { ExecResult r; r.rc = 0;
    if (a[0] == "rev-parse") r.out = a.back() == "oooooooooooo^{commit}" ? old_commit + "\n" : "";
    else if (a[0] == "diff" && a[1] == "--name-only") r.out = "a\n";
    return r; };
  Json r = sync_one(env, f.c, f.c.workers[0], f.commit);
  CHECK_EQ(r.str(), std::string("shards (cached 0, fetched 2, peer 1, store 1, reused 5, mesh 1)"));
  CHECK(env.archives.empty());
  // the old trees are dropped first, then the tree is assembled
  CHECK_EQ(f.bodies.size(), 2u);
  Json gc = J(f.bodies[0].substr(f.bodies[0].find(' ') + 1));
  CHECK(f.bodies[0].rfind("/v1/srcsync/gc ", 0) == 0);
  CHECK_EQ(gc.get("farm_dir").str(), std::string("/home/u/bz/farm"));
  CHECK_EQ(gc.get("cache").str(), std::string("/home/u/bz/shards"));
  CHECK_EQ(gc.get("keep").as_int(), 2);
  CHECK(f.bodies[1].rfind("/v1/srcsync/assemble ", 0) == 0);
  Json req = J(f.bodies[1].substr(f.bodies[1].find(' ') + 1));
  CHECK_EQ(req.get("tree").str(), std::string("/home/u/bz/farm/nnnnnnnnnnnn"));
  CHECK_EQ(req.get("base").str(), std::string("/home/u/bz/farm/oooooooooooo"));
  CHECK_EQ(req.get("cache").str(), std::string("/home/u/bz/shards"));
  // the worker's own farmd first, then the farm's
  CHECK_EQ(req.get("mesh").dump(), std::string("[\"http://a:7391\",\"http://m:7391\"]"));
  // per shard: the other peers (not the worker itself), then the store as the worker sees it
  const Json& first = req.get("manifest").get("shards").arr()[0];
  CHECK_EQ(first.get("urls").arr().size(), 2u);
  CHECK_EQ(first.get("urls").arr()[0].str(), "http://b:7391/v1/src/" + std::string(64, '1'));
  CHECK(first.get("urls").arr()[1].str().find("/store/shards/" + std::string(64, '1')) != std::string::npos);
  // nothing is polled before the jobs exist, and nothing over ssh needs python
  for (const auto& call : env.rsh_calls) CHECK(call.second.find("python") == std::string::npos && call.second.find("srcsync.py") == std::string::npos);
}

TEST(a_worker_whose_farmd_cannot_assemble_gets_the_tree_by_archive) {
  ShardFarm f;
  FakeEnv env;
  f.assemble_status = 404;   // a farmd from before the endpoint
  f.script(env);
  Json r = sync_one(env, f.c, f.c.workers[0], f.commit);
  CHECK_EQ(r.str(), std::string("synced"));
  CHECK_EQ(env.archives.size(), 1u);
  bool said = false;
  for (const auto& m : env.messages) if (m.find("shard sync failed") != std::string::npos && m.find("lacks the srcsync endpoint") != std::string::npos) said = true;
  CHECK(said);
  // a failed job falls back as well, naming why; an unreachable farmd and a worker without a farmd endpoint too
  ShardFarm g;
  FakeEnv env2;
  g.assemble_fail = "cannot fetch shard 111111111111: digest mismatch";
  g.script(env2);
  CHECK_EQ(sync_one(env2, g.c, g.c.workers[0], g.commit).str(), std::string("synced"));
  bool why = false;
  for (const auto& m : env2.messages) if (m.find("digest mismatch") != std::string::npos && m.find("12 shards fetched") != std::string::npos) why = true;   // the error and where the job had got to
  CHECK(why);
  ShardFarm h;
  FakeEnv env3;
  h.script(env3);
  env3.farmd_fn = nullptr;   // nobody answers
  CHECK_EQ(sync_one(env3, h.c, h.c.workers[0], h.commit).str(), std::string("synced"));
  ShardFarm k;
  FakeEnv env4;
  k.script(env4);
  k.c.workers[0].farmd = "";
  CHECK_EQ(sync_one(env4, k.c, k.c.workers[0], k.commit).str(), std::string("synced"));
  CHECK(k.bodies.empty());
}

TEST(the_shard_path_is_off_without_the_shards_flag) {
  ShardFarm f;
  f.c.shards = false;
  FakeEnv env;
  f.script(env);
  CHECK_EQ(sync_one(env, f.c, f.c.workers[0], f.commit).str(), std::string("synced"));
  CHECK(f.bodies.empty());
  // and prepare_shards publishes nothing when srcsync is false
  FarmConfig c = make_config({{"a", "amd64"}});
  c.srcsync = Json(false);
  CHECK(!prepare_shards(env, c, f.commit));
  CHECK(!c.shards);
}


// ---- on-demand source (srcsync.lazy) -------------------------------------------------------------------------------------------------------------
namespace {
struct LazyFarm {
  TmpDir td;
  FarmConfig c = make_config({{"a1", "amd64"}, {"a2", "amd64"}});
  FakeEnv env;
  std::vector<std::vector<std::string>> asked;   // the `only` of every extend request, with the worker first
  std::string no_such_package_chunk;               // a label whose first build says a package is missing
  LazyFarm() {
    c.shards = true;
    c.lazy_shards = true;
    c.store = std::shared_ptr<srcsync::Store>(srcsync::make_dir_store(td.path + "/store").release());
    Json shards = Json::array();
    for (const char* p : {".", "pkgs/.", "build", "third_party", "tools", "pkgs/x/a", "pkgs/x/b", "pkgs/x/big"}) {
      Json e = Json::object();
      e["path"] = p; e["sha256"] = std::string(64, 'a') + std::to_string(shards.arr().size()); e["size"] = std::string(p) == "pkgs/x/big" ? 500000000LL : 1000LL;
      shards.push(e);
    }
    c.manifest = Json::object();
    c.manifest["shards"] = shards;
    env.rsh_fn = [](const Worker&, const std::string& script, const std::string*) {
      ExecResult r; r.rc = 0;
      if (script.rfind("printf", 0) == 0) r.out = "/home/u\n/home/u/bz/farm\n";
      return r;
    };
    env.farmd_fn = [this](const Worker& w, const std::string& m, const std::string& path, const std::string& body) {
      FarmdReply r; r.answered = true; r.status = 200;
      if (m == "POST" && path == "/v1/srcsync/assemble") {
        Json b; std::string err;
        Json::parse(body, &b, &err);
        std::vector<std::string> only = {w.name};
        for (const auto& p : b.get("only").arr()) only.push_back(p.str());
        std::lock_guard<std::mutex> l(env.mu);
        asked.push_back(only);
        r.status = 202;
        r.body = R"({"id":"j1","state":"done","result":{"fetched_bytes":1000}})";
      } else r.body = R"({"id":"j1","state":"done","result":{"fetched_bytes":1000}})";
      return r;
    };
    env.log_fn = [this](const Worker&, const std::string& id) {   // asked for the state and for the log: the answer is decided once per task
      std::lock_guard<std::mutex> l(mu_);
      auto it = missing_.find(id);
      if (it == missing_.end()) {
        bool bad = !no_such_package_chunk.empty() && !seen_missing && env.tasks.at(id).script.find(no_such_package_chunk) != std::string::npos;
        if (bad) seen_missing = true;
        it = missing_.emplace(id, bad).first;
      }
      return it->second ? std::string("ERROR: no such package 'pkgs/x/big': BUILD file not found in any of the following directories") : std::string("INFO: Build completed successfully");
    };
  }
  std::mutex mu_;
  std::map<std::string, bool> missing_;
  bool seen_missing = false;
  fanout::Hooks hooks() {
    fanout::Hooks h;
    h.closure_shards = [](const std::string&, const std::vector<std::string>& labels, std::set<std::string>* out) {
      for (const auto& l : labels) {
        if (l == "//x/a:a") out->insert("pkgs/x/a");
        else if (l == "//x/b:b") { out->insert("pkgs/x/b"); out->insert("pkgs/x/a"); }
        else return false;
      }
      return true;
    };
    return h;
  }
};
}  // namespace

TEST(a_chunk_is_given_only_the_shards_of_its_packages_and_nothing_is_sent_twice) {
  LazyFarm f;
  fanout::Hooks h = f.hooks();
  auto r = fanout::run_abis(f.env, f.c, make_profile(), std::string(40, 'c'), {{"amd64", {"//x/a:a", "//x/b:b"}}}, 1, 2, "fo", 0, 400, &h);
  for (const auto& ck : r.chunks) CHECK_EQ(ck.state, std::string("built"));
  std::set<std::string> sent;
  for (const auto& a : f.asked) for (size_t i = 1; i < a.size(); i++) { CHECK(a[i] != "pkgs/x/big"); CHECK(a[i] != "build"); CHECK(a[i] != "."); sent.insert(a[0] + ":" + a[i]); }
  CHECK(sent.count("a1:pkgs/x/a") + sent.count("a2:pkgs/x/a") >= 1);   // never the 500 MB shard no chunk needs, never the baseline again
  CHECK(sent.count("a1:pkgs/x/b") + sent.count("a2:pkgs/x/b") >= 1);
  std::map<std::string, int> per;   // a worker is sent a shard at most once
  for (const auto& a : f.asked) for (size_t i = 1; i < a.size(); i++) CHECK_EQ(++per[a[0] + ":" + a[i]], 1);
}

TEST(a_chunk_that_finds_a_package_missing_is_given_the_whole_tree_and_built_again) {
  LazyFarm f;
  f.no_such_package_chunk = "//x/a:a";
  fanout::Hooks h = f.hooks();
  auto r = fanout::run_abis(f.env, f.c, make_profile(), std::string(40, 'c'), {{"amd64", {"//x/a:a"}}}, 1, 2, "fo", 0, 400, &h);
  CHECK_EQ(r.chunks.size(), 1u);
  CHECK_EQ(r.chunks[0].state, std::string("built"));
  CHECK(r.chunks[0].full_tree);
  bool whole = false;
  for (const auto& a : f.asked) for (const auto& p : a) if (p == "pkgs/x/big") whole = true;
  CHECK(whole);
}

TEST(a_label_the_graph_does_not_know_gets_the_whole_tree_and_without_the_hook_nothing_is_on_demand) {
  LazyFarm f;
  fanout::Hooks h = f.hooks();
  auto r = fanout::run_abis(f.env, f.c, make_profile(), std::string(40, 'c'), {{"amd64", {"//x/unknown:u"}}}, 1, 2, "fo", 0, 400, &h);
  CHECK_EQ(r.chunks[0].state, std::string("built"));
  bool whole = false;
  for (const auto& a : f.asked) for (const auto& p : a) if (p == "pkgs/x/big") whole = true;
  CHECK(whole);
  LazyFarm g;
  fanout::Hooks none;
  auto r2 = fanout::run_abis(g.env, g.c, make_profile(), std::string(40, 'c'), {{"amd64", {"//x/a:a"}}}, 1, 2, "fo", 0, 400, &none);
  CHECK_EQ(r2.chunks[0].state, std::string("built"));
  CHECK(g.asked.empty());
}

TEST(prefetch_takes_queued_chunks_in_order_within_the_budget_and_stops_at_the_first_that_does_not_fit) {
  LazyFarm f;
  LazyTrees lazy(f.env, f.c, std::string(40, 'c'));
  const std::set<std::string> a = {"pkgs/x/a"}, b = {"pkgs/x/b"}, big = {"pkgs/x/big"}, ab = {"pkgs/x/a", "pkgs/x/b"};
  lazy.prefetch(f.c.workers[0], {&a, &big, &b});   // the 500 MB one does not fit the budget: b, behind it, is left for later
  CHECK_EQ(f.asked.size(), 1u);
  CHECK(f.asked[0] == (std::vector<std::string>{"a1", "pkgs/x/a"}));
  CHECK_EQ(lazy.prefetch_calls, 1);
  lazy.prefetch(f.c.workers[0], {&a, &b, &ab});   // a is held (the first job is done: the fake answers "done"); b is taken, once
  CHECK_EQ(f.asked.size(), 2u);
  CHECK(f.asked[1] == (std::vector<std::string>{"a1", "pkgs/x/b"}));
  lazy.prefetch(f.c.workers[0], {&a, &b});   // nothing missing: no job
  CHECK_EQ(f.asked.size(), 2u);
  LazyFarm g;
  LazyTrees capped(g.env, g.c, std::string(40, 'c'));
  capped.inflight_cap = 0;   // prefetches in flight over the farm are at the cap: none starts
  capped.prefetch(g.c.workers[0], {&a});
  CHECK(g.asked.empty());
}

TEST(manifest_version_2_is_published_only_when_every_worker_that_answers_can_read_it) {
  FakeEnv env;
  FarmConfig c = make_config({{"new", "amd64"}, {"old", "amd64"}, {"away", "amd64"}});
  env.farmd_fn = [](const Worker& w, const std::string& m, const std::string& path, const std::string&) {
    FarmdReply r;
    if (m != "GET" || path != "/v1/capabilities" || w.name == "away") return r;   // unanswered
    r.answered = true; r.status = 200;
    r.body = w.name == "new" ? R"({"features":["tasks","srcsync","srcsync-v2"]})" : R"({"features":["tasks","srcsync"]})";
    return r;
  };
  CHECK_EQ(workers_lacking_v2(env, c), std::string("old"));
  c.workers.erase(c.workers.begin() + 1);
  CHECK_EQ(workers_lacking_v2(env, c), std::string(""));   // the unreachable one is left out of the run anyway
}

TEST_MAIN()
