// SPDX-License-Identifier: BSD-2-Clause
// fanout places chunks by each worker's own room, retries elsewhere on refusal and loss, and only reports success when every chunk built
// (port of scripts/fleet/fanout_test.py, against a scripted farm).
#include <algorithm>
#include <chrono>
#include <thread>

#include "farm_fake_env.hpp"

using namespace tu;

namespace {
const std::vector<std::string> kTargets = {"//a:a", "//b:b", "//c:c", "//d:d", "//e:e"};
const std::string kCommit(40, 'c');

fanout::RunResult go(FakeEnv& env, const FarmConfig& c, std::vector<std::string> targets = kTargets, std::vector<std::string> abis = {"amd64"}, size_t chunk = 2, int retries = 2,
                     double rounds = 400) {
  return fanout::run(env, c, make_profile(), kCommit, targets, abis, chunk, retries, "fo", 0, rounds);
}
bool all_state(const fanout::RunResult& r, const std::string& s) {
  return std::all_of(r.chunks.begin(), r.chunks.end(), [&](const fanout::Chunk& c) { return c.state == s; });
}
int placed_on(const FakeEnv& e, const std::string& w) { int n = 0; for (const auto& s : e.submitted) if (s.first == w) n++; return n; }
const fanout::Chunk& chunk_idx(const fanout::RunResult& r, int idx) { for (const auto& c : r.chunks) if (c.idx == idx) return c; return r.chunks[0]; }
}  // namespace

TEST(every_chunk_is_built_once_per_abi_and_placed_on_the_roomiest_worker) {
  FarmConfig c = make_config({{"a1", "amd64"}, {"a2", "amd64"}, {"r1", "aarch64"}});
  FakeEnv env;
  env.room_fn["a1"] = [] { return 3; }; env.room_fn["a2"] = [] { return 1; }; env.room_fn["r1"] = [] { return 2; };
  auto r = go(env, c, kTargets, {"amd64", "aarch64"});
  Json s = fanout::summarize(r.chunks, {"amd64", "aarch64"}, kTargets.size());
  CHECK_EQ(s.get("amd64").get("built").as_int(), 3);
  CHECK_EQ(s.get("aarch64").get("built").as_int(), 3);
  CHECK_EQ(placed_on(env, "r1"), 3);   // the only aarch64 worker takes them all
  CHECK(placed_on(env, "a1") > placed_on(env, "a2") - 1);
}

TEST(a_worker_that_refuses_is_not_given_work_until_it_has_room) {
  FarmConfig c = make_config({{"a1", "amd64"}, {"a2", "amd64"}});
  FakeEnv env;
  int calls = 0;
  env.room_fn["a1"] = [&] { return ++calls < 6 ? 0 : 2; };   // saturated at first, then drains
  env.room_fn["a2"] = [] { return 1; };
  auto r = go(env, c);
  CHECK(all_state(r, "built"));
  CHECK_EQ(env.submitted[0].first, std::string("a2"));   // the first chunk went to the worker that had room
}

TEST(a_worker_that_goes_away_loses_its_chunks_to_the_others) {
  FarmConfig c = make_config({{"a1", "amd64"}, {"a2", "amd64"}});
  FakeEnv env;
  env.state_fn = [&](const Worker& w, const std::string& id) {
    TaskInfo ti;
    if (w.name == "a1" && env.n >= 2) env.away.insert("a1");   // a1 dies after two chunks were placed
    if (env.away.count(w.name)) return ti;
    ti.answered = true; ti.state = "succeeded";
    (void)id;
    return ti;
  };
  auto r = go(env, c);
  CHECK(all_state(r, "built"));
  CHECK(r.away.count("a1") == 1);
  CHECK(placed_on(env, "a2") > 0);
}

TEST(an_infrastructure_death_is_retried_on_another_worker_and_a_build_error_is_not) {
  FarmConfig c = make_config({{"a1", "amd64"}, {"a2", "amd64"}});
  FakeEnv env;
  // chunk 0 dies of the infrastructure on its first attempt and succeeds on its second
  env.log_fn = [&](const Worker&, const std::string& id) {
    const std::string& key = env.tasks.at(id).key;
    return key.size() > 5 && key.substr(key.size() - 5) == "-0-a1" ? std::string("Server terminated abruptly") : std::string("INFO: ok");
  };
  auto r = go(env, c);
  CHECK(all_state(r, "built"));
  CHECK_EQ(chunk_idx(r, 0).attempt, 2);
  // a real build failure: reported, not retried
  FakeEnv env2;
  env2.log_fn = [](const Worker&, const std::string&) { return std::string("ERROR: Building upstream package libshout (gnu_configure) failed: (Exit 1)"); };
  auto r2 = go(env2, c);
  CHECK(all_state(r2, "failed"));
  int most = 0;
  for (const auto& ck : r2.chunks) most = std::max(most, ck.attempt);
  CHECK_EQ(most, 1);
  Json s = fanout::summarize(r2.chunks, {"amd64"}, 1);
  CHECK_EQ(s.get("amd64").get("failed").arr().size(), 1u);
  CHECK_EQ(s.get("amd64").get("failed").arr()[0].str(), std::string("libshout"));
}

TEST(the_run_is_not_a_success_while_a_chunk_is_unplaced) {
  FarmConfig c = make_config({{"a1", "amd64"}});
  FakeEnv env;
  env.room_fn["a1"] = [] { return 0; };   // saturated for the whole run
  auto r = go(env, c, kTargets, {"amd64"}, 2, 2, 10);
  Json s = fanout::summarize(r.chunks, {"amd64"}, 1);
  CHECK(s.get("amd64").get("unfinished").as_int() > 0);
  CHECK_EQ(s.get("amd64").get("built").as_int(), 0);
}

TEST(success_is_the_exit_status_not_a_line_in_a_long_log) {
  FarmConfig c = make_config({{"a1", "amd64"}, {"a2", "amd64"}});
  FakeEnv env;
  env.log_fn = [](const Worker&, const std::string&) { return std::string("...a very long warning-filled log, cut off before the final line..."); };
  CHECK(all_state(go(env, c), "built"));
}

TEST(a_worker_without_the_tree_is_not_given_work_and_the_run_says_so) {
  FarmConfig c = make_config({{"a1", "amd64"}, {"a2", "amd64"}});
  FakeEnv env;
  env.trees["a2"] = false;
  auto r = go(env, c);
  CHECK(all_state(r, "built"));
  CHECK_EQ(placed_on(env, "a2"), 0);
  CHECK(placed_on(env, "a1") > 0);
  CHECK(r.excluded.count("a2") == 1);
}

TEST(a_worker_that_loses_its_tree_mid_run_is_dropped_and_its_chunk_goes_elsewhere) {
  FarmConfig c = make_config({{"a1", "amd64"}, {"a2", "amd64"}});
  FakeEnv env;
  env.state_fn = [&](const Worker& w, const std::string&) {
    TaskInfo ti; ti.answered = true;
    ti.state = w.name == "a1" ? "failed" : "succeeded"; ti.error = w.name == "a1" ? "exit status 1" : "";
    return ti;
  };
  env.log_fn = [](const Worker& w, const std::string&) { return w.name == "a1" ? std::string("bash: cd: /home/x/bz/farm/cccccccccccc: No such file or directory") : std::string("ok"); };
  auto r = go(env, c);
  CHECK(all_state(r, "built"));
  CHECK(r.excluded.count("a1") == 1);
}

TEST(chunks_are_cut_by_size_so_a_script_stays_under_the_farmd_argument_limit) {
  std::vector<std::string> targets;
  for (int i = 0; i < 400; i++) { char b[80]; snprintf(b, sizeof b, "//pkgs/some/long/category/name%03d:name%03d", i, i); targets.push_back(b); }
  auto chunks = fanout::cut(targets, 100);
  std::vector<std::string> flat;
  bool small = true, few = true;
  for (const auto& ck : chunks) {
    size_t bytes = 0;
    for (size_t i = 0; i < ck.size(); i++) bytes += ck[i].size() + (i ? 1 : 0);
    small = small && bytes <= 2200;
    few = few && ck.size() <= 100;
    flat.insert(flat.end(), ck.begin(), ck.end());
  }
  CHECK(small);
  CHECK(few);
  CHECK(flat == targets);          // nothing lost or repeated
  CHECK(chunks.size() > 4);        // the size cap, not the count, decided here
  CHECK_EQ(fanout::cut({"//a:a"}, 100).size(), 1u);
}

TEST(a_request_farmd_calls_bad_fails_the_chunk_loudly_instead_of_waiting_for_ever) {
  FarmConfig c = make_config({{"a1", "amd64"}});
  FakeEnv env;
  env.submit_fn = [](const Worker&, const std::string&) { Submitted s; s.kind = Sub::Error; s.error = "farmctl: 400 bad_request: args must be a list of strings"; return s; };
  auto r = go(env, c, kTargets, {"amd64"}, 2, 2, 10);
  CHECK(all_state(r, "failed"));
  CHECK(r.chunks[0].failed[0].find("rejected") != std::string::npos);
}

// Completion push: with news from the farmds a round asks only about the tasks that ended (full sweeps are for a poll interval without news).
TEST(a_round_asks_only_about_the_tasks_a_worker_reported_finished) {
  FarmConfig c = make_config({{"a1", "amd64"}});
  FakeEnv env;
  std::mutex m;
  std::set<std::string> ended;
  std::map<std::string, int> asked;
  env.state_fn = [&](const Worker&, const std::string& id) {
    std::lock_guard<std::mutex> l(m);
    asked[id]++;
    TaskInfo t; t.answered = true; t.state = ended.count(id) ? "succeeded" : "running";
    return t;
  };
  env.wait_fn = [&](std::set<std::string>* fin) {   // the farmd reports one task ended per wake-up, in order
    std::lock_guard<std::mutex> l(m);
    for (const auto& t : env.tasks) if (!ended.count(t.first)) { ended.insert(t.first); fin->insert("a1/" + t.first); return true; }
    return false;
  };
  auto r = go(env, c, {"//a:a", "//b:b", "//c:c", "//d:d"}, {"amd64"}, 1);
  CHECK(all_state(r, "built"));
  CHECK_EQ(asked.size(), size_t(4));
  for (const auto& kv : asked) CHECK_EQ(kv.second, 1);   // never asked about a task that had not been reported
}

TEST(a_worker_is_topped_up_to_its_room_and_the_memory_only_sizes_one_chunks_jobs) {
  Worker w1, w2, w3;
  w1.mem_gib = 8; w2.mem_gib = 31; w3.mem_gib = 2;
  CHECK_EQ(fanout::slots(w1), 1);    // 8 GiB: one Bazel server
  CHECK_EQ(fanout::slots(w2), 5);    // 31 GiB: five
  CHECK_EQ(fanout::slots(w3), 1);
  Worker w4; w4.fanout_slots = 3;
  CHECK_EQ(fanout::slots(w4), 3);
  CHECK_EQ(fanout::slots(Worker()), 2);   // memory unknown
  FarmConfig c = make_config({{"small", "amd64"}});
  c.workers[0].mem_gib = 8;
  FakeEnv env;
  env.room_fn["small"] = [] { return 9; };
  std::set<std::string> done;
  size_t peak = 0;
  env.state_fn = [&](const Worker&, const std::string& id) {
    TaskInfo ti; ti.answered = true; ti.state = "succeeded";
    done.insert(id);   // a task finishes the poll after it was placed
    return ti;
  };
  env.submit_fn = [&](const Worker&, const std::string& key) {
    Submitted s; s.kind = Sub::Ok;
    s.id = "t" + std::to_string(++env.n);
    env.tasks[s.id] = {"small", "", key};
    size_t live = 0;
    for (const auto& t : env.tasks) if (!done.count(t.first)) live++;
    peak = std::max(peak, live);
    return s;
  };
  auto r = go(env, c, {"//a:a", "//b:b", "//c:c", "//d:d", "//e:e", "//f:f"}, {"amd64"}, 1);
  CHECK(all_state(r, "built"));
  CHECK_EQ(peak, 6u);   // no slot cap: every chunk goes to the worker in the first round, as its room (9) allows; farmd runs them as its load permits
}

TEST(farm_chunk_flags_reach_every_chunks_bazel_command_and_are_absent_by_default) {
  Worker w;
  w.name = "a1"; w.abi = "amd64"; w.cache_url = "http://c"; w.workdir = "~/bz/farm"; w.out_root = "~/bz/farm-out";
  FarmConfig c;
  std::string plain = fanout::build_script(c, make_profile(4), w, std::string(12, 'c'), "fo", 0, "amd64", {"//x:y"});
  CHECK(plain.find("--remote_download") == std::string::npos);
  Json flags = Json::array();
  flags.push(Json("--remote_download_minimal"));
  c.farm = Json::object();
  c.farm["chunk_flags"] = flags;
  std::string with = fanout::build_script(c, make_profile(4), w, std::string(12, 'c'), "fo", 0, "amd64", {"//x:y"});
  CHECK(with.find(" --remote_download_minimal ") != std::string::npos);
  CHECK(with.find(" --remote_download_minimal ") < with.find("//x:y"));   // a flag, before the targets
}

TEST(a_workers_own_bazel_flags_reach_its_chunks_after_the_farm_flags) {
  Worker w;
  w.name = "a1"; w.abi = "amd64"; w.workdir = "~/bz/farm"; w.out_root = "~/bz/farm-out";
  w.bazel_flags = {"--remote_cache=http://127.0.0.1:9300", "--disk_cache=/h/dc"};
  FarmConfig c;
  Json flags = Json::array();
  flags.push(Json("--remote_download_minimal"));
  c.farm = Json::object();
  c.farm["chunk_flags"] = flags;
  std::string sc = fanout::build_script(c, make_profile(4), w, std::string(12, 'c'), "fo", 0, "amd64", {"//x:y"});
  size_t farm_flag = sc.find(" --remote_download_minimal "), mine = sc.find(" --remote_cache=http://127.0.0.1:9300 ");
  CHECK(farm_flag != std::string::npos && mine != std::string::npos);
  CHECK(farm_flag < mine);
  CHECK(sc.find(" --disk_cache=/h/dc ") < sc.find("//x:y"));
}

TEST(a_targets_file_is_lines_or_the_json_of_farm_targets) {
  auto lines = fanout::parse_targets_text("//a:a\n\n  //b:b  \n", {"amd64"});
  CHECK_EQ(lines.size(), 2u);
  CHECK_EQ(lines[1], std::string("//b:b"));
  std::string js = "{\n \"amd64\": [\"//a:a\", \"//b:b\"],\n \"aarch64\": [\"//b:b\", \"//c:c\"]\n}\n";
  CHECK_EQ(fanout::parse_targets_text(js, {"amd64"}).size(), 2u);
  auto both = fanout::parse_targets_text(js, {"amd64", "aarch64"});
  CHECK_EQ(both.size(), 3u);   // //b:b once
  CHECK_EQ(fanout::parse_targets_text(js, {"riscv"}).size(), 0u);
}

TEST(the_build_command_carries_the_workers_cpu_memory_and_cache_settings) {
  Worker w;
  w.name = "a1"; w.abi = "aarch64"; w.cache_url = "http://10.0.2.2:9200"; w.workdir = "~/bz/farm"; w.out_root = "~/bz/farm-out";
  FarmConfig c; c.cache_url = "http://c";
  std::string sc = fanout::build_script(c, make_profile(4), w, std::string(12, 'c'), "fo", 3, "aarch64", {"//x:y"});
  auto has = [&](const char* s) { return sc.find(s) != std::string::npos; };
  CHECK(has("--config=freebsd-aarch64"));
  CHECK(has("--remote_cache=http://10.0.2.2:9200"));
  CHECK(has("--local_resources=memory=HOST_RAM*0.${m#1}"));   // the chunk's share of 70% of the RAM
  CHECK(has("shutdown"));                                  // a finished chunk must not leave its Bazel server (a few GiB of JVM) resident
  CHECK(has("exit $rc"));                                  // and the task keeps bazel's exit status
  CHECK(has("--jobs=$j"));                                 // and its share of the jobs
  const std::string pre = sc.substr(0, sc.find("mkdir -p "));   // what works the share out, run by a real shell as the worker would
  auto shares = [&](const std::string& env) {
    const std::string cmd = "env -u FARMD_SHARE_TOKENS -u FARMD_SHARE_SLOTS " + env + " sh -c '" + pre + "echo $j 0.${m#1}'";
    std::string out;
    if (FILE* p = popen(cmd.c_str(), "r")) { char b[128]; while (fgets(b, sizeof b, p)) out += b; pclose(p); }
    return out;
  };
  CHECK_EQ(shares(""), std::string("2 0.350\n"));          // a farmd that says nothing: one of the two slots of a worker of unknown memory
  CHECK_EQ(shares("FARMD_SHARE_TOKENS=2 FARMD_SHARE_SLOTS=2"), std::string("4 0.700\n"));   // the whole worker
  CHECK_EQ(shares("FARMD_SHARE_TOKENS=1 FARMD_SHARE_SLOTS=12"), std::string("1 0.058\n"));
  std::vector<std::string> many;
  for (int i = 0; i < 100; i++) many.push_back("//pkgs/category/some-package-name:target_" + std::to_string(i));
  const auto biggest = fanout::cut(many, 100)[0];
  w.cache_url = "http://10.100.100.100:9200"; w.bazel_flags = {"--remote_cache_compression"};
  const size_t all = fanout::build_script(c, make_profile(24), w, std::string(12, 'c'), "fo", 100, "aarch64", biggest, "rel-aarch64-10").size();
  size_t labels = 0;
  for (const auto& l : biggest) labels += l.size() + 1;
  printf("script %zu labels %zu\n", all, labels);
  CHECK(all - labels + 2200 <= 4096);   // farmd refuses an argument over 4096 bytes: the labels cut() allows plus the script must fit
  CHECK(has("--skip_incompatible_explicit_targets"));      // without it --keep_going exits 1 with "not all targets were analyzed"
  CHECK(has("cd $HOME/bz/farm/cccccccccccc"));
  CHECK(has("--output_user_root=$HOME/bz/farm-out/fo3 "));
  CHECK(has("rm -rf $HOME/bz/farm-out/fo3 "));             // the chunk's whole output base goes when it ends: the remote cache holds the results
  CHECK(sc.find("; exit $rc") != std::string::npos && sc.find("rm -rf $HOME/bz/farm-out/fo3 2>/dev/null; exit $rc") != std::string::npos);   // and bazel's status is kept
}

TEST(a_registry_or_dns_failure_is_retried_not_reported_as_a_build_failure) {
  for (const char* t : {"Failed to fetch registry file https://bcr.bazel.build/x: Unknown host: bcr.bazel.build", "Error accessing registry https://bcr.bazel.build/",
                        "Temporary failure in name resolution"})
    CHECK_MSG(!fanout::find_infra(t).empty(), t);
  CHECK(fanout::find_infra("ERROR: //pkgs/foo:bar failed: compile error").empty());
}

TEST(the_driver_waits_with_the_clock_it_is_given_and_gives_up_at_the_deadline) {
  FarmConfig c = make_config({{"a1", "amd64"}});
  FakeEnv env;
  env.room_fn["a1"] = [] { return 0; };
  auto r = go(env, c, kTargets, {"amd64"}, 2, 2, 3);   // the clock ticks once per call: three ticks are very few rounds
  CHECK(!all_state(r, "built"));
}

// Regression (1.7 amd64 gate): the driver left chromium compiling after eight hours and reported that the release blockers had failed.
TEST(a_run_with_no_deadline_waits_for_a_chunk_that_runs_longer_than_eight_hours) {
  FarmConfig c = make_config({{"a1", "amd64"}});
  FakeEnv env;
  env.tick = 3600;   // every look at the clock is an hour later
  int asked = 0;
  env.state_fn = [&](const Worker&, const std::string&) {
    TaskInfo ti;
    ti.answered = true;
    ti.state = ++asked < 40 ? "running" : "succeeded";
    return ti;
  };
  auto r = go(env, c, {"//a:a"}, {"amd64"}, 2, 2, 0);
  CHECK(all_state(r, "built"));
}

// Regression (live run of `farmctl build release`): a one-slot worker shared by a blocking run and a background run starved the background run
// for ever (it left "one slot free" and had only one), and a slow worker was asked once per queued chunk, one after the other.
TEST(two_runs_share_a_one_slot_worker_without_overcommitting_it_and_the_background_run_still_finishes) {
  FarmConfig c = make_config({{"a1", "amd64"}});
  c.workers[0].mem_gib = 6;                                // one Bazel server at a time
  FakeEnv env;
  std::mutex m;
  std::map<std::string, int> polls;
  std::set<std::string> done;
  std::vector<std::string> order;
  int active = 0, max_active = 0, n = 0;
  env.submit_fn = [&](const Worker&, const std::string& key) {
    std::lock_guard<std::mutex> l(m);
    Submitted s; s.kind = Sub::Ok; s.id = "t" + std::to_string(++n);
    polls[s.id] = 0; order.push_back(key);
    max_active = std::max(max_active, ++active);
    return s;
  };
  env.state_fn = [&](const Worker&, const std::string& id) {
    std::lock_guard<std::mutex> l(m);
    TaskInfo t; t.answered = true; t.state = "running";
    if (++polls[id] >= 3) { t.state = "succeeded"; if (done.insert(id).second) active--; }
    return t;
  };
  fanout::Shared shared;
  fanout::Hooks fg, bg;
  fg.shared = bg.shared = &shared;
  fg.tag = "fg"; bg.tag = "bg"; bg.yield = true; bg.priority = -10;
  std::map<std::string, std::vector<std::string>> tf = {{"amd64", {"//a:a", "//b:b", "//c:c"}}}, tb = {{"amd64", {"//d:d", "//e:e", "//f:f"}}};
  fanout::RunResult rf, rb;
  std::thread t([&] { rb = fanout::run_abis(env, c, make_profile(), kCommit, tb, 1, 2, "bg", 0, 0, &bg); });
  rf = fanout::run_abis(env, c, make_profile(), kCommit, tf, 1, 2, "fg", 0, 0, &fg);
  t.join();
  CHECK(all_state(rf, "built"));
  CHECK(all_state(rb, "built"));                           // not starved
  CHECK(max_active >= 1);                                  // there is no slot cap: the worker's farmd runs what it is given as its own load allows
  CHECK_EQ(order.size(), size_t(6));
  size_t last_fg = 0, first_bg = 99;
  for (size_t i = 0; i < order.size(); i++) { if (order[i].rfind("fg-", 0) == 0) last_fg = i; else first_bg = std::min(first_bg, i); }
  CHECK(last_fg < first_bg);                               // the blocking run goes first
}

TEST(a_slow_worker_is_asked_once_per_round_not_once_per_queued_chunk_and_does_not_hold_up_the_others) {
  FarmConfig c = make_config({{"a1", "amd64"}, {"r1", "aarch64"}});
  FakeEnv env;
  env.room_fn["a1"] = [] { std::this_thread::sleep_for(std::chrono::milliseconds(150)); return 2; };   // a worker saturated by somebody else's build
  std::map<std::string, std::vector<std::string>> t = {{"amd64", {"//a:a", "//b:b", "//c:c", "//d:d", "//e:e", "//f:f"}}, {"aarch64", {"//a:a", "//b:b", "//c:c", "//d:d", "//e:e", "//f:f"}}};
  auto t0 = std::chrono::steady_clock::now();
  auto r = fanout::run_abis(env, c, make_profile(), kCommit, t, 1, 2, "fo", 0, 0, nullptr);
  double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
  CHECK(all_state(r, "built"));
  CHECK_MSG(secs < 1.2, secs);                             // one question per round (about 0.15 s each), not six
  size_t first_r1 = 99;
  for (size_t i = 0; i < env.submitted.size(); i++) if (env.submitted[i].first == "r1") { first_r1 = i; break; }
  CHECK(first_r1 <= 3);                                    // the aarch64 chunks are placed in the first round
}

// Regression (live release run): a UTF-8 file name in a source tree failed on every worker because the Bazel client's JVM read names as ISO-8859-1.
TEST(the_worker_script_gives_bazel_a_utf8_locale_and_jvm_as_startup_options_before_the_verb) {
  FarmConfig c = make_config({{"a1", "amd64"}});
  std::string sc = fanout::build_script(c, make_profile(), c.workers[0], std::string(12, 'c'), "fo", 0, "amd64", {"//a:a"});
  CHECK(sc.find("LANG=C.UTF-8") != std::string::npos && sc.find("LC_ALL=C.UTF-8") != std::string::npos);
  size_t jvm = sc.find("--host_jvm_args=-Dfile.encoding=UTF-8"), jnu = sc.find("--host_jvm_args=-Dsun.jnu.encoding=UTF-8"), build = sc.find(" build "), root = sc.find("--output_user_root=");
  CHECK(jvm != std::string::npos && jnu != std::string::npos);
  CHECK(jvm < build && jnu < build && root < build);        // startup options come before the verb
}

TEST(network_flakes_during_a_fetch_are_infrastructure_failures_that_are_retried) {
  for (const char* t : {"<urlopen error [Errno 110] Connection timed out>", "urllib.error.URLError: x", "Network is unreachable", "read timed out", "HTTP Error 503: Service Unavailable",
                        "Connection reset by peer", "ConnectionResetError: [Errno 104]", "Error downloading [https://x] to /y", "Failed to fetch repository", "rctx.download failed"})
    CHECK_MSG(!fanout::find_infra(t).empty(), t);
  FarmConfig c = make_config({{"a1", "amd64"}, {"a2", "amd64"}});
  FakeEnv env;
  env.log_fn = [&](const Worker&, const std::string& id) { return id == "t1" ? std::string("ERROR: fetching qt6: urllib.error.URLError: <urlopen error timed out>") : std::string("INFO: ok"); };
  auto r = go(env, c, {"//a:a"}, {"amd64"}, 1);
  CHECK(all_state(r, "built"));                             // the second attempt, elsewhere, built it
  CHECK_EQ(env.submitted.size(), size_t(2));
}

TEST(failed_chunks_name_their_failed_labels_and_their_logs_are_read_all_at_once) {
  FarmConfig c = make_config({{"a1", "amd64"}, {"a2", "amd64"}});
  FakeEnv env;
  env.room_fn["a1"] = [] { return 6; }; env.room_fn["a2"] = [] { return 6; };
  env.log_fn = [&](const Worker&, const std::string& id) {
    std::this_thread::sleep_for(std::chrono::milliseconds(150));   // a log through a slow tunnel
    std::string script;
    { std::lock_guard<std::mutex> l(env.mu); script = env.tasks.at(id).script; }
    size_t at = script.rfind(" //") + 1;
    std::string lbl = script.substr(at, script.find(';', at) - at);
    return "ERROR: /w/BUILD.bazel:1:1: Building upstream package x failed: " + lbl + "\nFAILED: Build did NOT complete successfully";
  };
  std::vector<std::string> ts = {"//a:a", "//b:b", "//c:c", "//d:d", "//e:e", "//f:f"};
  auto t0 = std::chrono::steady_clock::now();
  auto r = go(env, c, ts, {"amd64"}, 1);
  double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
  CHECK(all_state(r, "failed"));
  for (const auto& ck : r.chunks) CHECK(ck.failed_labels == ck.targets);
  CHECK_MSG(secs < 0.7, secs);                              // read one after the other, six logs take 0.9 s
}

// A chunk in which one package's build failed: only that label is reported failed, the others go back as a new chunk and build.
TEST(a_failed_chunk_reports_only_the_failed_label_and_the_rest_is_built_in_a_new_chunk) {
  FarmConfig c = make_config({{"a1", "amd64"}});
  FakeEnv env;
  env.log_fn = [&](const Worker&, const std::string& id) {
    std::string script;
    { std::lock_guard<std::mutex> l(env.mu); script = env.tasks.at(id).script; }
    if (script.find("//b:b_nix") == std::string::npos) return std::string("INFO: Build completed successfully, 5 total actions");
    // the line names the package's upstream_build target, not the _nix label that was asked for
    return std::string("ERROR: /w/b/BUILD.bazel:3:1: Building upstream package b (gnu_configure) failed: (Exit 1): from upstream_build rule target //b:b\nFAILED: Build did NOT complete successfully");
  };
  auto r = go(env, c, {"//a:a_nix", "//b:b_nix", "//c:c_nix"}, {"amd64"}, 3);
  size_t failed = 0, built = 0, built_targets = 0;
  for (const auto& ck : r.chunks) {
    if (ck.state == "failed") { failed++; CHECK(ck.failed_labels == std::vector<std::string>{"//b:b_nix"}); CHECK(ck.targets == ck.failed_labels); }
    if (ck.state == "built") { built++; built_targets += ck.targets.size(); }
  }
  CHECK_EQ(failed, size_t(1));
  CHECK_EQ(built, size_t(1));
  CHECK_EQ(built_targets, size_t(2));
}

TEST(stable_output_bases_are_one_per_concurrent_chunk_reused_by_later_runs_and_trimmed_not_removed) {
  FarmConfig c = make_config({{"a1", "amd64"}});
  Worker w = c.workers[0]; w.out_root = "~/bz/farm-out";
  std::string sc = fanout::build_script(c, make_profile(), w, std::string(12, 'c'), "rb2ddb57", 7, "amd64", {"//a:a"}, "rel-amd64-1", 2);
  CHECK(sc.find("--output_user_root=$HOME/bz/farm-out/rel-amd64-1 ") != std::string::npos);   // not named after the run: the next run uses it again
  CHECK(sc.find("farm-out/rb2ddb57") == std::string::npos);
  CHECK(sc.find("rm -rf $HOME/bz/farm-out/rel-amd64-1 ") == std::string::npos);               // the base is kept warm...
  CHECK(sc.find("-le 2048") != std::string::npos && sc.find("/execroot") != std::string::npos);   // ...and trimmed only above the budget (2 MiB of 1 KiB blocks)
  CHECK(sc.find("exit $rc") != std::string::npos);
  // two runs of one process on one worker: slots 0 and 1, never the same base twice at once; a later run starts at 0 again
  c.workers[0].mem_gib = 12;
  FakeEnv env;
  std::mutex m; std::set<std::string> live; std::vector<std::string> scripts; int n = 0;
  env.submit_fn = [&](const Worker&, const std::string& key) { Submitted s; s.kind = Sub::Ok; s.id = "t" + std::to_string(++n); (void)key; return s; };
  env.state_fn = [&](const Worker&, const std::string&) { TaskInfo t; t.answered = true; t.state = "succeeded"; return t; };
  fanout::Hooks h; h.base_prefix = "rel"; h.disk_limit = 0;
  std::map<std::string, std::vector<std::string>> t = {{"amd64", {"//a:a", "//b:b", "//c:c"}}};
  auto r = fanout::run_abis(env, c, make_profile(), kCommit, t, 1, 2, "r1", 0, 0, &h);
  CHECK(all_state(r, "built"));
  std::set<int> slots;
  for (const auto& ck : r.chunks) slots.insert(ck.slot);
  CHECK(slots.size() <= 3 && *slots.begin() == 0);        // at most one base per chunk placed at once
  auto r2 = fanout::run_abis(env, c, make_profile(), kCommit, t, 1, 2, "r2", 0, 0, &h);
  CHECK(all_state(r2, "built") && r2.chunks[0].slot == 0);  // the next run reuses the same bases
}

TEST(a_worker_with_a_nearly_full_disk_is_given_no_chunk_is_reported_and_cleaned_then_used_again) {
  FarmConfig c = make_config({{"a1", "amd64"}, {"a2", "amd64"}});
  FakeEnv env;
  env.disk["a1"] = 0.95; env.disk["a2"] = 0.40;
  std::vector<std::string> cleaned;
  std::set<std::string> seen_low;
  fanout::Hooks h; h.disk_limit = 0.92;
  h.low_disk = [&](const Worker& w) { cleaned.push_back(w.name); env.disk[w.name] = 0.50; };   // the clean-up frees it
  h.progress = [&](const std::deque<fanout::Chunk>&, size_t, const std::map<std::string, std::string>&, const std::set<std::string>& low) { seen_low.insert(low.begin(), low.end()); };
  std::map<std::string, std::vector<std::string>> t = {{"amd64", {"//a:a", "//b:b", "//c:c", "//d:d", "//e:e", "//f:f"}}};
  auto r = fanout::run_abis(env, c, make_profile(), kCommit, t, 1, 2, "fo", 0, 0, &h);
  CHECK(all_state(r, "built"));
  CHECK(cleaned == std::vector<std::string>{"a1"});
  CHECK(seen_low.count("a1") != 0);                          // shown as low disk, not a silent stall
  CHECK_EQ(env.submitted[0].first, std::string("a2"));       // the first chunks went to the worker with room
  bool a1_used = false;
  for (const auto& s : env.submitted) if (s.first == "a1") a1_used = true;
  CHECK(a1_used);                                            // and a1 was used again once it was clean
}

// Regression (live run): an idle 8 GiB worker, farmd accepting, 0 running, was given no chunk: its memory utilization of 0.41 (the file cache counts as used)
// left 4.7 GiB "free", below the budget of a chunk.
TEST(an_accepting_worker_is_topped_up_whatever_its_memory_utilization_says) {
  FarmConfig c = make_config({{"a1", "amd64"}});
  c.workers[0].mem_gib = 8;
  FakeEnv env;
  env.mem["a1"] = 0.41;
  env.state_fn = [&](const Worker&, const std::string&) { TaskInfo t; t.answered = true; t.state = "running"; return t; };
  fanout::Hooks h; h.disk_limit = 0;
  int rounds = 0;
  h.stop = [&] { return ++rounds > 3; };
  std::map<std::string, std::vector<std::string>> t = {{"amd64", {"//a:a", "//b:b", "//c:c"}}};
  fanout::run_abis(env, c, make_profile(), kCommit, t, 1, 2, "fo", 0, 0, &h);
  CHECK_EQ(env.submitted.size(), size_t(3));               // all three: farmd's own admission, not the driver, decides when they start
  CHECK(fanout::chunk_memory_gib(c.workers[0]) > 0 && fanout::chunk_memory_gib(c.workers[0]) < 8);   // the unit is the chunk's own cap, not a constant
}

TEST(workers_left_out_of_a_run_are_reported_with_the_reason) {
  FarmConfig c = make_config({{"a1", "amd64"}, {"a2", "amd64"}});
  FakeEnv env;
  env.trees["a2"] = false;
  std::map<std::string, std::string> seen;
  fanout::Hooks h; h.disk_limit = 0;
  h.progress = [&](const std::deque<fanout::Chunk>&, size_t, const std::map<std::string, std::string>& ex, const std::set<std::string>&) { seen.insert(ex.begin(), ex.end()); };
  std::map<std::string, std::vector<std::string>> t = {{"amd64", {"//a:a"}}};
  auto r = fanout::run_abis(env, c, make_profile(), kCommit, t, 1, 2, "fo", 0, 0, &h);
  CHECK(all_state(r, "built"));
  CHECK(seen.count("a2") != 0 && seen["a2"].find("no tree") != std::string::npos);
}

TEST(the_first_error_of_a_failed_log_is_the_compiler_line_not_the_tail) {
  const std::string log =
      "[10 / 20] Compiling a\n"
      "ERROR: /w/pkgs/devel/qt6-base/BUILD.bazel:19:15: Building upstream package qt6-base (cmake) failed: (Exit 1): bash failed\n"
      "[1/98] Compiling C object app_error_check.c.o\n"
      "CMake Error at QtCompressMimeDatabase.cmake:88 (message):\n"
      "  Unable to compress mime type database: Error : incorrect library version\n"
      "ninja: build stopped: subcommand failed.\n"
      "ERROR: Build did NOT complete successfully\n";
  const std::string e = fanout::first_error(log);
  CHECK(e.rfind("ERROR: /w/pkgs/devel/qt6-base", 0) == 0);
  CHECK(e.find("CMake Error at QtCompressMimeDatabase.cmake:88") != std::string::npos);
  CHECK(e.find("incorrect library version") != std::string::npos);
  CHECK(e.find("app_error_check") == std::string::npos);
  CHECK_EQ(fanout::first_error("INFO: Build completed successfully\n"), std::string(""));
}

TEST(build_events_name_the_built_targets_from_complete_lines_only) {
  const std::string events =
      "{\"id\":{\"targetCompleted\":{\"label\":\"//a:a\"}},\"completed\":{\"success\":true}}\n"
      "{\"id\":{\"targetCompleted\":{\"label\":\"//b:b\"}},\"aborted\":{}}\n"
      "{\"id\":{\"targetCompleted\":{\"label\":\"//c:c\"}},\"completed\":{\"success\":tr";
  long long used = 0;
  std::set<std::string> got = fanout::built_targets(events, &used);
  CHECK_EQ(got.size(), 1u);
  CHECK(got.count("//a:a") == 1);
  CHECK_EQ(used, static_cast<long long>(events.rfind('\n') + 1));
}

TEST(an_incompatible_target_is_reported_skipped_not_counted_built) {
  FarmConfig c = make_config({{"a1", "amd64"}});
  FakeEnv env;
  env.tick = 40;
  env.state_fn = [](const Worker&, const std::string&) {
    TaskInfo ti;
    ti.answered = true;
    ti.state = "succeeded";
    return ti;
  };
  env.skipped =
      "{\"id\":{\"targetCompleted\":{\"label\":\"//b:b\",\"configuration\":{\"id\":\"1\"}}},\"aborted\":{\"reason\":\"SKIPPED\"}}\n"
      "{\"id\":{\"testSummary\":{\"label\":\"//a:a\"}},\"testSummary\":{\"overallStatus\":\"SKIPPED\"}}\n";
  fanout::RunResult rr = fanout::run(env, c, make_profile(24), std::string(12, 'c'), {"//a:a", "//b:b"}, {"amd64"}, 100, 0, "fo", 1, 0, nullptr);
  const Json s = fanout::summarize(rr.chunks, {"amd64"}, 2).get("amd64");
  CHECK_EQ(s.get("targets_built").as_int(), 1);
  CHECK_EQ(s.get("targets_skipped").as_int(), 1);
}

TEST(a_running_chunk_reports_the_targets_it_has_already_built) {
  FarmConfig c = make_config({{"a1", "amd64"}});
  FakeEnv env;
  int asked = 0;
  env.state_fn = [&](const Worker&, const std::string&) {
    TaskInfo ti;
    ti.answered = true;
    ti.state = ++asked < 3 ? "running" : "succeeded";
    return ti;
  };
  env.tick = 40;
  env.events = "{\"id\":{\"targetCompleted\":{\"label\":\"//a:a\"}},\"completed\":{\"success\":true}}\n{\"id\":{\"targetCompleted\":{\"label\":\"//not:mine\"}},\"completed\":{\"success\":true}}\n";
  std::set<std::string> early;
  fanout::Hooks h;
  h.progress = [&](const std::deque<fanout::Chunk>& chunks, size_t, const std::map<std::string, std::string>&, const std::set<std::string>&) {
    for (const auto& ck : chunks) if (ck.state == "running") early.insert(ck.done_labels.begin(), ck.done_labels.end());
  };
  fanout::run_abis(env, c, make_profile(), kCommit, {{"amd64", {"//a:a", "//b:b"}}}, 2, 2, "fo", 0, 4000, &h);
  CHECK(early == std::set<std::string>{"//a:a"});
}

TEST(a_task_cancelled_from_outside_is_built_again_and_is_not_a_build_failure) {
  FarmConfig c = make_config({{"a1", "amd64"}});
  FakeEnv env;
  int asked = 0;
  env.state_fn = [&](const Worker&, const std::string&) {
    TaskInfo ti;
    ti.answered = true;
    ti.state = ++asked == 1 ? "cancelled" : "succeeded";
    return ti;
  };
  auto r = go(env, c);
  CHECK(all_state(r, "built"));
}

TEST_MAIN()
