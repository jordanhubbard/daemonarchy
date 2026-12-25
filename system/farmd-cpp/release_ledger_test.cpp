// SPDX-License-Identifier: BSD-2-Clause
// The release ledger: append, replay, a torn last line, a restart that appends to the same file, and seeding the scheduler from what was built.
#include <algorithm>
#include <fstream>
#include <thread>

#include "release_ledger.hpp"
#include "sched.hpp"
#include "testutil.hpp"

using namespace farmd;
using namespace farmd::drv::release;

namespace {
Json node(const std::string& commit, const std::string& abi, const std::string& label) {
  Json j = Json::object();
  j["commit"] = commit; j["abi"] = abi; j["label"] = label; j["worker"] = "w1"; j["task"] = "t1";
  Json m = Json::array(); m.push("base"); j["manifests"] = m;
  return j;
}
Json start(const std::string& commit) {
  Json j = Json::object();
  j["command"] = "release"; j["commit"] = commit;
  Json ms = Json::array();
  Json a = Json::object(); a["name"] = "base"; a["gate"] = "blocking"; a["background"] = false; ms.push(a);
  Json b = Json::object(); b["name"] = "everything"; b["gate"] = "advisory"; b["background"] = true; ms.push(b);
  j["manifests"] = ms;
  return j;
}
std::string slurp(const std::string& p) { std::ifstream f(p, std::ios::binary); return std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>()); }
}  // namespace

TEST(events_are_appended_one_line_each_and_replayed) {
  std::string dir = tu::mkdtemp_dir(), path = dir + "/sub/release.ledger.jsonl", err;
  Ledger l;
  CHECK(l.open(path, &err));
  CHECK(l.append("run_start", start("c1")));
  CHECK(l.append("node_built", node("c1", "amd64", "//a:a")));
  CHECK(l.append("node_built", node("c1", "amd64", "//b:b")));
  CHECK(l.append("node_built", node("c1", "aarch64", "//a:a")));
  CHECK(l.append("node_failed", node("c1", "amd64", "//c:c")));
  // flushed per event: readable before the ledger is closed
  std::string text = slurp(path);
  size_t lines = 0;
  for (char c : text) if (c == '\n') lines++;
  CHECK_EQ(lines, size_t(5));
  LedgerState st;
  CHECK(replay_ledger(path, &st, &err));
  CHECK_EQ(st.commit, std::string("c1"));
  CHECK_EQ(st.command, std::string("release"));
  CHECK_EQ(st.runs, size_t(1));
  CHECK(!st.ended);
  CHECK_EQ(st.manifests.size(), size_t(2));
  CHECK(st.manifests[1].background && st.manifests[1].gate == "advisory");
  CHECK((st.built_for("c1", "amd64") == std::set<std::string>{"//a:a", "//b:b"}));
  CHECK((st.built_for("c1", "aarch64") == std::set<std::string>{"//a:a"}));
  CHECK(st.built_for("c2", "amd64").empty());
  CHECK(l.append("run_end", Json::object()));
  LedgerState st2;
  CHECK(replay_ledger(path, &st2, &err));
  CHECK(st2.ended);
}

TEST(a_torn_last_line_is_tolerated_and_the_restart_appends_on_a_line_of_its_own) {
  std::string dir = tu::mkdtemp_dir(), path = dir + "/release.ledger.jsonl", err;
  {
    Ledger l;
    CHECK(l.open(path, &err));
    l.append("run_start", start("c1"));
    l.append("node_built", node("c1", "amd64", "//a:a"));
  }
  { std::ofstream f(path, std::ios::app | std::ios::binary); f << "{\"ev\":\"node_built\",\"commit\":\"c1\",\"abi\":\"amd64\",\"lab"; }   // SIGKILL mid-write
  LedgerState st;
  CHECK(replay_ledger(path, &st, &err));
  CHECK_EQ(st.torn, size_t(1));
  CHECK((st.built_for("c1", "amd64") == std::set<std::string>{"//a:a"}));
  {   // the restart: appends to the same file
    Ledger l;
    CHECK(l.open(path, &err));
    l.append("run_start", start("c1"));
    l.append("node_built", node("c1", "amd64", "//b:b"));
  }
  LedgerState st2;
  CHECK(replay_ledger(path, &st2, &err));
  CHECK_EQ(st2.runs, size_t(2));
  CHECK_EQ(st2.torn, size_t(1));   // the torn fragment is one damaged line; nothing after it was lost
  CHECK((st2.built_for("c1", "amd64") == std::set<std::string>{"//a:a", "//b:b"}));
}

TEST(a_later_failure_takes_a_node_out_and_a_missing_file_is_an_error) {
  std::string dir = tu::mkdtemp_dir(), path = dir + "/l.jsonl", err;
  Ledger l;
  CHECK(l.open(path, &err));
  l.append("node_built", node("c1", "amd64", "//a:a"));
  l.append("node_built", node("c1", "amd64", "//b:b"));
  l.append("node_failed", node("c1", "amd64", "//a:a"));
  LedgerState st;
  CHECK(replay_ledger(path, &st, &err));
  CHECK((st.built_for("c1", "amd64") == std::set<std::string>{"//b:b"}));
  LedgerState none;
  CHECK(!replay_ledger(dir + "/nope.jsonl", &none, &err));
}

TEST(concurrent_appends_keep_every_line_whole) {
  std::string dir = tu::mkdtemp_dir(), path = dir + "/l.jsonl", err;
  Ledger l;
  CHECK(l.open(path, &err));
  std::vector<std::thread> ts;
  for (int t = 0; t < 4; t++) ts.emplace_back([&, t] { for (int i = 0; i < 100; i++) l.append("node_built", node("c1", "amd64", "//p" + std::to_string(t) + ":n" + std::to_string(i))); });
  for (auto& t : ts) t.join();
  LedgerState st;
  CHECK(replay_ledger(path, &st, &err));
  CHECK_EQ(st.torn, size_t(0));
  CHECK_EQ(st.built_for("c1", "amd64").size(), size_t(400));
}

TEST(the_paths_of_a_report_a_ledger_and_a_directory_belong_together) {
  std::string dir = tu::mkdtemp_dir();
  CHECK_EQ(ledger_path_for(dir), dir + "/release.ledger.jsonl");
  CHECK_EQ(ledger_path_for(dir + "/"), dir + "/release.ledger.jsonl");
  CHECK_EQ(report_path_for(dir), dir + "/release.json");
  CHECK_EQ(ledger_path_for("/x/build-release-abc.json"), std::string("/x/build-release-abc.ledger.jsonl"));
  CHECK_EQ(ledger_path_for("/x/build-release-abc.ledger.jsonl"), std::string("/x/build-release-abc.ledger.jsonl"));
  CHECK_EQ(report_path_for("/x/build-release-abc.ledger.jsonl"), std::string("/x/build-release-abc.json"));
  CHECK_EQ(report_path_for("/x/r.json"), std::string("/x/r.json"));
}

TEST(a_scheduler_seeded_from_the_ledger_skips_what_is_built_and_releases_its_dependents) {
  using Deps = std::map<std::string, std::set<std::string>>;
  Deps d = {{"top", {"mid"}}, {"mid", {"leaf1", "leaf2"}}, {"leaf1", {}}, {"leaf2", {}}, {"other", {}}};
  drv::sched::Scheduler s(d, {"top", "mid", "leaf1", "leaf2", "other"});
  CHECK_EQ(s.seed_built({"leaf1", "leaf2", "nonesuch"}), size_t(2));
  CHECK_EQ(s.stats().built, size_t(2));
  CHECK(s.state("mid") == drv::sched::State::Ready);   // both its dependencies are built
  CHECK(s.state("top") == drv::sched::State::Pending);
  std::vector<std::string> built;
  while (!s.finished()) {
    auto chunks = s.take(2, 10);
    if (chunks.empty()) break;
    for (const auto& c : chunks) { built.insert(built.end(), c.begin(), c.end()); s.built(c); }
  }
  std::sort(built.begin(), built.end());
  CHECK((built == std::vector<std::string>{"mid", "other", "top"}));   // the seeded leaves are not scheduled again
  CHECK_EQ(s.seed_built({"mid"}), size_t(0));                          // already built: nothing to take
  CHECK_EQ(s.stats().built, size_t(5));
}

TEST_MAIN()
