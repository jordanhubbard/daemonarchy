// SPDX-License-Identifier: BSD-2-Clause
// The dependency-graph scheduler on synthetic graphs: diamond, long chain, a failed leaf under a wide fan-in, a cycle, two manifests that share nodes.
#include <algorithm>

#include "sched.hpp"
#include "testing.hpp"

using namespace farmd::drv::sched;
using Deps = std::map<std::string, std::set<std::string>>;

namespace {
std::vector<std::string> flat(const std::vector<std::vector<std::string>>& c) { std::vector<std::string> o; for (const auto& x : c) o.insert(o.end(), x.begin(), x.end()); return o; }
// Runs the whole graph on `slots` parallel chunks; returns the labels in the order they were built.
std::vector<std::string> run_all(Scheduler& s, size_t slots, size_t max_size = 100) {
  std::vector<std::string> order;
  while (!s.finished()) {
    auto chunks = s.take(slots, max_size);
    if (chunks.empty()) break;
    for (const auto& c : chunks) { order.insert(order.end(), c.begin(), c.end()); s.built(c); }
  }
  return order;
}
size_t pos(const std::vector<std::string>& v, const std::string& x) { return static_cast<size_t>(std::find(v.begin(), v.end(), x) - v.begin()); }
}  // namespace

TEST(a_diamond_is_built_leaf_first_each_node_once) {
  Deps d = {{"top", {"left", "right"}}, {"left", {"leaf"}}, {"right", {"leaf"}}, {"leaf", {}}};
  Scheduler s(d, {"top", "left", "right", "leaf"});
  CHECK(s.cycle().empty());
  CHECK_EQ(s.ready(), size_t(1));                                   // only the leaf is ready
  auto order = run_all(s, 4);
  CHECK_EQ(order.size(), size_t(4));                                // once each
  CHECK(pos(order, "leaf") < pos(order, "left") && pos(order, "leaf") < pos(order, "right") && pos(order, "left") < pos(order, "top") && pos(order, "right") < pos(order, "top"));
  CHECK_EQ(s.height("leaf"), size_t(2));
  CHECK_EQ(s.stats().built, size_t(4));
}

TEST(a_long_chain_is_a_wavefront_and_a_wide_level_is_spread_over_the_free_slots) {
  Deps d;
  for (int i = 0; i < 20; i++) d["n" + std::to_string(i)] = i ? std::set<std::string>{"n" + std::to_string(i - 1)} : std::set<std::string>{};
  Scheduler chain(d, {});
  for (int i = 0; i < 20; i++) { CHECK_EQ(chain.ready(), size_t(1)); auto c = chain.take(5, 100); CHECK_EQ(c.size(), size_t(1)); chain.built(c[0]); }   // nothing else can run
  Deps w;
  std::set<std::string> blk;
  for (int i = 0; i < 40; i++) w["leaf" + std::to_string(i)] = {};
  Scheduler wide(w, blk);
  auto c = wide.take(8, 100);                                       // 40 ready nodes, 8 free slots: five each, not one chunk of 40
  CHECK_EQ(c.size(), size_t(8));
  for (const auto& x : c) CHECK_EQ(x.size(), size_t(5));
}

TEST(a_failed_leaf_blocks_everything_above_it_which_is_never_started_and_the_root_cause_is_named) {
  Deps d = {{"curl", {}}, {"zlib", {}}, {"nix", {"curl", "zlib"}}, {"git", {"curl"}}, {"app", {"nix", "git"}}, {"other", {"zlib"}}};
  Scheduler s(d, {"nix", "git", "app", "other", "curl", "zlib"});
  auto c = s.take(4, 100);
  CHECK_EQ(flat(c).size(), size_t(2));                              // curl and zlib
  s.failed("curl");
  s.built({"zlib"});
  CHECK(s.state("nix") == State::Blocked && s.state("git") == State::Blocked && s.state("app") == State::Blocked);
  CHECK(s.state("other") == State::Ready);                          // not above curl: still built
  CHECK_EQ(s.blocked_by("app"), std::string("curl"));
  CHECK_EQ(s.blocked_count("curl"), size_t(3));
  auto samples = s.blocked_samples("curl", 2);
  CHECK_EQ(samples.size(), size_t(2));
  CHECK(std::find(samples.begin(), samples.end(), "app") == samples.end());   // the nearest dependents first
  auto rest = run_all(s, 4);
  CHECK((rest == std::vector<std::string>{"other"}));               // blocked nodes are never submitted
  CHECK(s.finished());
  Stats st = s.stats();
  CHECK(st.failed == 1 && st.blocked == 3 && st.built == 2);        // N failures were one root cause
}

TEST(a_wide_fan_in_under_one_leaf_fails_once_not_per_dependent) {
  Deps d = {{"leaf", {}}};
  std::set<std::string> blk = {"leaf"};
  for (int i = 0; i < 100; i++) { d["dep" + std::to_string(i)] = {"leaf"}; blk.insert("dep" + std::to_string(i)); }
  Scheduler s(d, blk);
  s.take(4, 100);
  s.failed("leaf");
  CHECK_EQ(s.blocked_count("leaf"), size_t(100));
  CHECK(s.finished() && s.stats().failed == 1);
}

TEST(a_cycle_is_refused_and_named) {
  Deps d = {{"a", {"b"}}, {"b", {"c"}}, {"c", {"a"}}, {"ok", {}}};
  Scheduler s(d, {});
  CHECK(!s.cycle().empty());
  CHECK(s.cycle().find("a") != std::string::npos && s.cycle().find("->") != std::string::npos);
  CHECK_EQ(s.take(4, 10).size(), size_t(0));
}

TEST(two_manifests_that_share_nodes_build_them_once_blocking_ones_first) {
  // base needs {a, b}; everything needs base's nodes and {c, d}; b is shared, d is only everything's.
  Deps d = {{"a", {"b"}}, {"b", {}}, {"c", {"b"}}, {"d", {"c"}}};
  Scheduler s(d, {"a", "b"});                                       // blocking: base's closure
  auto order = run_all(s, 4);
  CHECK_EQ(order.size(), size_t(4));                                // b once, for both
  CHECK(pos(order, "a") < pos(order, "c"));                         // a blocking node goes before an advisory one that was ready together
  CHECK(pos(order, "b") < pos(order, "a") && pos(order, "b") < pos(order, "c") && pos(order, "c") < pos(order, "d"));
}

TEST(nodes_sharing_a_dependent_are_kept_together_and_infra_failures_are_requeued) {
  Deps d = {{"app1", {"x1", "x2"}}, {"app2", {"y1", "y2"}}, {"x1", {}}, {"x2", {}}, {"y1", {}}, {"y2", {}}};
  Scheduler s(d, {"app1", "app2", "x1", "x2", "y1", "y2"});
  auto c = s.take(2, 100);
  CHECK_EQ(c.size(), size_t(2));
  auto has = [](const std::vector<std::string>& v, const char* x) { return std::find(v.begin(), v.end(), x) != v.end(); };
  CHECK((has(c[0], "x1") == has(c[0], "x2")) && (has(c[0], "y1") == has(c[0], "y2")));   // siblings share a chunk
  s.requeue(c[0]);
  CHECK_EQ(s.ready(), c[0].size());                                  // back in the ready set, not failed, nothing blocked
  CHECK_EQ(s.stats().blocked, size_t(0));
}

TEST(the_query_output_is_parsed_and_dependencies_through_externals_and_files_are_kept) {
  RawGraph g;
  parse_graph("digraph mygraph {\n  node [shape=box];\n  \"//a:a\" -> \"//b:b\"\n  \"//a:a\" -> \"//a:a.c\"\n  \"//b:b\" -> \"@ext//x:x\"\n  \"@ext//x:x\" -> \"//c:c\"\n}\n", &g);
  CHECK_EQ(g.size(), size_t(3));
  auto labels = parse_labels("//a:a\n//b:b\n//c:c\n  \n@ext//x:x\n");
  CHECK_EQ(labels.size(), size_t(3));
  auto r = restrict_graph(g, labels);
  CHECK((r["//a:a"] == std::set<std::string>{"//b:b"}));   // the source file //a:a.c is not a node
  CHECK((r["//b:b"] == std::set<std::string>{"//c:c"}));                                  // b -> @ext -> c is an edge b -> c
}

TEST_MAIN()
