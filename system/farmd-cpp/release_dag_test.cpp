// SPDX-License-Identifier: BSD-2-Clause
// The release DAG analysis on synthetic graphs shaped like the real ones (curl -> libnghttp2 -> ..., nix -> curl): closure, determinism, unresolved
// labels, cycles, the reason of inclusion, leaves-first levels and what a failed leaf blocks.
#include <algorithm>

#include "release_dag.hpp"
#include "release_graph.hpp"
#include "sched.hpp"
#include "testing.hpp"

using namespace farmd::drv::release;

namespace {
DepMap sample() {
  return {{"//nix", {"//curl", "//boost"}}, {"//curl", {"//nghttp2", "//zlib"}}, {"//nghttp2", {"//zlib"}}, {"//boost", {"//zlib"}},
          {"//zlib", {}}, {"//unrelated", {"//zlib"}}, {"//leaf", {}}};
}
}  // namespace

TEST(the_closure_holds_the_roots_and_everything_they_need_and_nothing_else) {
  DagReport r = analyze_dag(sample(), {"//nix", "//leaf"}, {});
  CHECK_EQ(r.nodes.size(), size_t(6));
  CHECK(!r.nodes.count("//unrelated"));
  CHECK(r.unresolved.empty());
  CHECK(r.cycles.empty());
}

TEST(levels_are_leaves_first_and_a_node_sits_above_all_its_dependencies) {
  DepMap d = sample();
  DagReport r = analyze_dag(d, {"//nix"}, {});
  CHECK_EQ(r.level["//zlib"], size_t(0));
  CHECK_EQ(r.level["//nghttp2"], size_t(1));
  CHECK_EQ(r.level["//curl"], size_t(2));
  CHECK_EQ(r.level["//nix"], size_t(3));
  for (const auto& n : r.nodes) for (const auto& x : d[n]) CHECK(r.level[x] < r.level[n]);
  CHECK_EQ(r.levels.size(), size_t(4));
  CHECK_EQ(r.levels[0][0], std::string("//zlib"));
}

TEST(the_answer_does_not_depend_on_the_order_of_the_roots) {
  DagReport a = analyze_dag(sample(), {"//nix", "//leaf", "//curl", "//nix"}, {});
  DagReport b = analyze_dag(sample(), {"//curl", "//nix", "//leaf"}, {});
  CHECK(a.nodes == b.nodes && a.via == b.via && a.level == b.level && a.levels == b.levels);
}

TEST(a_wanted_label_the_query_could_not_load_is_reported_not_dropped) {
  std::set<std::string> bad = {"//nope", "//also-nope"};
  DagReport r = analyze_dag(sample(), {"//nix", "//nope", "//also-nope"}, bad);
  CHECK_EQ(r.unresolved.size(), size_t(2));
  CHECK_EQ(r.unresolved[0], std::string("//also-nope"));
  CHECK(r.roots.count("//nix") && !r.roots.count("//nope"));
  DagReport s = analyze_dag(sample(), {"//ghost"}, {});   // not in the graph at all, even when the query did not say
  CHECK_EQ(s.unresolved.size(), size_t(1));
  CHECK(s.nodes.empty());
}

TEST(every_cycle_is_found_with_its_members_and_the_levels_still_come_out) {
  DepMap d = {{"//a", {"//b"}}, {"//b", {"//c"}}, {"//c", {"//a", "//leaf"}}, {"//x", {"//x"}}, {"//leaf", {}}, {"//top", {"//a", "//x"}}};
  DagReport r = analyze_dag(d, {"//top"}, {});
  CHECK_EQ(r.cycles.size(), size_t(2));
  CHECK_EQ(r.cycles[0].size(), size_t(3));            // a b c
  CHECK_EQ(r.cycles[1][0], std::string("//x"));       // the self loop
  CHECK_EQ(r.level["//a"], r.level["//b"]);
  CHECK(r.level["//top"] > r.level["//a"] && r.level["//a"] > r.level["//leaf"]);
  farmd::drv::sched::Scheduler s(d, {});              // the scheduler agrees that this graph cannot be built
  CHECK(!s.cycle().empty());
}

TEST(the_reason_of_inclusion_is_the_shortest_chain_from_a_root) {
  DagReport r = analyze_dag(sample(), {"//nix"}, {});
  auto p = inclusion_path(r, "//nghttp2");
  CHECK_EQ(p.size(), size_t(3));
  CHECK_EQ(p[0], std::string("//nix"));
  CHECK_EQ(p[1], std::string("//curl"));
  CHECK_EQ(p[2], std::string("//nghttp2"));
  CHECK_EQ(inclusion_path(r, "//zlib").size(), size_t(3));   // nix -> boost -> zlib (boost sorts before curl), a tie broken by label
  CHECK_EQ(inclusion_path(r, "//zlib")[1], std::string("//boost"));
  CHECK(inclusion_path(r, "//unrelated").empty());
  DagReport two = analyze_dag(sample(), {"//nix", "//curl"}, {});   // curl is a root itself: its own reason
  CHECK_EQ(inclusion_path(two, "//curl").size(), size_t(1));
}

TEST(a_failed_leaf_blocks_exactly_its_dependents) {
  DepMap d = sample();
  DagReport r = analyze_dag(d, {"//nix", "//leaf"}, {});
  auto b = blocked_by_failure(d, r, "//nghttp2");
  CHECK_EQ(b.size(), size_t(2));
  CHECK(b.count("//curl") && b.count("//nix"));
  CHECK_EQ(blocked_by_failure(d, r, "//zlib").size(), size_t(4));   // nghttp2, curl, boost, nix; not //unrelated (outside the closure) nor //leaf
  CHECK(blocked_by_failure(d, r, "//nix").empty());
}

TEST(a_bootstrap_cycle_is_broken_inside_and_kept_outside) {
  DepMap d = {{"//cc_binary", {"//toolchain"}}, {"//toolchain", {"//sysroot_overlay"}}, {"//sysroot_overlay", {"//sysroot_libs"}},
              {"//sysroot_libs", {"//toolchain", "//zlib"}}, {"//zlib", {}}, {"//self", {"//self"}}};
  auto cycles = break_cycles(&d);
  CHECK_EQ(cycles.size(), size_t(2));   // the three-node bootstrap and the self loop
  CHECK(d["//toolchain"].empty() && d["//sysroot_overlay"].empty());
  CHECK(d["//sysroot_libs"] == (std::set<std::string>{"//zlib"}));   // its way out stays
  CHECK(d["//cc_binary"] == (std::set<std::string>{"//toolchain", "//sysroot_overlay", "//sysroot_libs"}));  // it waits for the whole component
  CHECK(analyze_dag(d, {"//cc_binary"}, {}).cycles.empty());
  DepMap ok = sample();
  CHECK(break_cycles(&ok).empty());
  CHECK(ok == sample());
}

TEST(a_chunk_is_given_the_shards_of_its_own_abis_graph_and_the_whole_tree_for_an_unknown_label) {
  ClosureShards amd = {{"//a:a", {"pkgs/a", "build/sysroot"}}, {"//b:b", {"pkgs/b"}}};
  ClosureShards arm = {{"//a:a", {"pkgs/a", "build/sysroot", "pkgs/kernel-arm"}}};   // the same label has another closure in the other ABI's graph
  ClosureShards one = {{"//a:a", {"pkgs/a"}}, {"//c:c", {"pkgs/c"}}};
  auto f = closure_shards_fn({{"amd64", amd}, {"aarch64", arm}}, one);
  std::set<std::string> got;
  CHECK(f("amd64", {"//a:a", "//b:b"}, &got));                              // the union of a chunk's labels, from the amd64 graph
  CHECK_EQ(got, (std::set<std::string>{"pkgs/a", "build/sysroot", "pkgs/b"}));
  got.clear();
  CHECK(f("aarch64", {"//a:a"}, &got));
  CHECK_EQ(got, (std::set<std::string>{"pkgs/a", "build/sysroot", "pkgs/kernel-arm"}));   // not amd64's, not the single graph's
  got.clear();
  CHECK(!f("aarch64", {"//a:a", "//b:b"}, &got));                           // //b:b is not in the aarch64 graph: the whole tree
  CHECK(got.empty());                                                       // and nothing is half-added
  // an ABI with no graph of its own uses the single graph
  auto g = closure_shards_fn({{"amd64", amd}}, one);
  got.clear();
  CHECK(g("aarch64", {"//c:c"}, &got));
  CHECK_EQ(got, (std::set<std::string>{"pkgs/c"}));
  // no closures at all: every label is unknown
  auto none = closure_shards_fn({}, {});
  CHECK(!none("amd64", {"//a:a"}, &got));
  got.clear();
  CHECK(f("amd64", {}, &got) && got.empty());                               // no labels: nothing needed
}

TEST_MAIN()
