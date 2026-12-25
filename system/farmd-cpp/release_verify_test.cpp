// SPDX-License-Identifier: BSD-2-Clause
// The graph verifier on synthetic graphs: the sample, cquery text, the closure comparison (extra, foreign, missing, implicit) and the schedule check.
#include <algorithm>
#include <cstdio>
#include <fstream>

#include "release_graph.hpp"
#include "release_verify.hpp"
#include "sched.hpp"
#include "testing.hpp"

using namespace farmd::drv::release;

namespace {
DepMap kbi_graph() {   // the union graph of select(): //kbi reaches both CPUs' generators
  return {{"//drm", {"//kbi"}}, {"//kbi", {"//kbi_amd64", "//kbi_arm64"}}, {"//kbi_amd64", {"//gen_amd64"}}, {"//kbi_arm64", {"//gen_arm64"}},
          {"//gen_amd64", {}}, {"//gen_arm64", {}}};
}
std::set<std::string> S(std::initializer_list<const char*> l) { return std::set<std::string>(l.begin(), l.end()); }
}  // namespace

TEST(the_sample_is_deterministic_spread_and_keeps_the_labels_asked_for) {
  std::vector<std::string> w;
  for (int i = 0; i < 100; i++) w.push_back("//p/" + std::to_string(1000 + i) + ":x");
  auto a = pick_sample(w, 10), b = pick_sample(w, 10);
  CHECK_EQ(a.size(), size_t(10));
  CHECK(a == b);
  CHECK(a.front() < "//p/1010:x");   // spread: the first and the last tenth are both in
  CHECK(a.back() >= "//p/1090:x");
  auto m = pick_sample(w, 3, {"//p/1055:x", "//not/there:x"});
  CHECK_EQ(m.size(), size_t(3));
  CHECK(std::find(m.begin(), m.end(), "//p/1055:x") != m.end());
  CHECK_EQ(pick_sample(w, 500).size(), size_t(100));
}

TEST(cquery_labels_lose_their_configuration_and_other_repositories_are_ignored) {
  auto s = parse_cquery_labels("//a:b (abc123)\n//a:c (null)\n@zlib//:z (abc)\nINFO: Analyzed\n  //d:e (def)\n\n//f:g\n");
  CHECK(s == S({"//a:b", "//a:c", "//d:e", "//f:g"}));
}

TEST(label_kinds_tell_work_from_configuration) {
  auto k = parse_label_kinds("cc_library rule //a:b (abc)\nplatform rule //build/platforms:freebsd_amd64\nsource file //a:b.c\nINFO: x\n");
  CHECK_EQ(k.size(), size_t(2));
  CHECK_EQ(k["//a:b"], std::string("cc_library"));
  CHECK(is_configuration_kind(k["//build/platforms:freebsd_amd64"]));
  CHECK(!is_configuration_kind("genrule"));
}

TEST(sections_split_a_script_output_by_label) {
  auto m = split_sections("===//a:b===\n//x:y (1)\n//x:z (1)\n===IMPLICIT //a:b===\n//x:q\n");
  CHECK_EQ(m.size(), size_t(2));
  CHECK(parse_cquery_labels(m["//a:b"]) == S({"//x:y", "//x:z"}));
  CHECK(parse_cquery_labels(m["IMPLICIT //a:b"]) == S({"//x:q"}));
}

TEST(a_label_of_the_other_cpu_is_foreign_but_a_word_that_merely_contains_it_is_not) {
  CHECK(foreign_to_abi("//pkgs/kernel/core:kernel_arm64_gen", "amd64"));
  CHECK(foreign_to_abi("//pkgs/boot:loader_amd64", "aarch64"));
  CHECK(!foreign_to_abi("//pkgs/kernel/core:kernel_amd64_gen", "amd64"));
  CHECK(!foreign_to_abi("//pkgs/x:xarm64y", "amd64"));
}

TEST(the_union_graph_has_the_other_cpus_nodes_that_a_cquery_does_not) {
  DepMap g = kbi_graph();
  auto closure = closure_of(g, {"//drm"});
  CHECK_EQ(closure.size(), size_t(6));
  auto c = compare_closure("amd64", "//drm", closure, S({"//drm", "//kbi", "//kbi_amd64", "//gen_amd64"}), {}, true, "");
  CHECK(c.missing.empty());
  CHECK(c.extra == (std::vector<std::string>{"//gen_arm64", "//kbi_arm64"}));
  CHECK(c.extra_foreign == c.extra);
  VerifyReport r;
  r.abis["amd64"].push_back(c);
  CHECK(!r.ok());
  CHECK(render_verify(r).find("NOT verified") != std::string::npos);
}

TEST(a_node_only_cquery_has_is_a_missing_edge_and_an_implicit_one_is_named) {
  auto c = compare_closure("aarch64", "//a", S({"//a"}), S({"//a", "//tool", "//tc"}), S({"//a", "//tool"}), true, "");
  CHECK(c.extra.empty());
  CHECK(c.missing == (std::vector<std::string>{"//tc", "//tool"}));
  CHECK(c.missing_implicit == (std::vector<std::string>{"//tool"}));
  auto ok = compare_closure("aarch64", "//a", S({"//a", "//b"}), S({"//a", "//b"}), {}, true, "");
  VerifyReport r;
  r.abis["aarch64"].push_back(ok);
  CHECK(r.ok());
  r.abis["aarch64"].push_back(compare_closure("aarch64", "//z", {}, {}, {}, false, "no answer"));
  CHECK(!r.ok());
}

TEST(the_schedule_takes_every_node_once_after_its_dependencies) {
  DepMap g = kbi_graph();
  g["//lone"] = {};
  size_t rounds = 0;
  CHECK(check_schedule(g, 2, &rounds).empty());
  CHECK(rounds >= 3);   // three levels at least
  CHECK(check_schedule(g, 1).empty());
  CHECK(check_schedule({{"//a", {"//ext/x"}}}, 5).empty());   // a dependency that is not a node is taken as built
}

TEST(a_cycle_is_a_schedule_violation) {
  auto bad = check_schedule({{"//a", {"//b"}}, {"//b", {"//a"}}}, 5);
  CHECK_EQ(bad.size(), size_t(1));
  CHECK(bad[0].find("cycle") == 0);
}

TEST(a_dependency_without_a_node_is_dangling_but_an_external_one_is_not) {
  auto d = dangling_edges({{"//a", {"//b", "//gone", "@ext//:x"}}, {"//b", {}}});
  CHECK(d == (std::vector<std::string>{"//a -> //gone"}));
}

TEST(query_errors_are_pulled_out_of_bazel_stderr_once) {
  auto e = extract_query_errors("Loading: 5 packages\nERROR: /w/a/BUILD:8:15: no such target '//x:pkg'\nERROR: /w/a/BUILD:8:15: no such target '//x:pkg'\nINFO: Found\n\rLoading: 6ERROR:   other  \n");
  CHECK_EQ(e.size(), size_t(2));
  CHECK(e[0].find("no such target") != std::string::npos);
  CHECK_EQ(e[1], std::string("other"));
  CHECK_EQ(extract_query_errors("ERROR: a\nERROR: b\nERROR: c\n", 2).size(), size_t(2));
  VerifyReport r;
  CHECK(r.ok());
  r.query_errors = e;
  CHECK(!r.ok());
}

TEST(cquery_nodes_lose_their_configuration_so_both_configurations_are_one_node) {
  farmd::drv::sched::RawGraph g;
  farmd::drv::sched::parse_graph("digraph {\n  \"//a:a (abc123)\" -> \"//b:b (abc123)\"\n  \"//a:a (def456)\" -> \"//tool:t (def456)\"\n  \"//a:a\" -> \"//c:c\"\n}\n", &g);
  CHECK(g["//a:a"] == S({"//b:b", "//tool:t", "//c:c"}));
  auto l = farmd::drv::sched::parse_labels("//x:y (abc123)\n//x:z\n@ext//:q (n)\n");
  CHECK(l == S({"//x:y", "//x:z"}));
}

TEST(pc_requires_are_read_without_versions_variables_and_substitutions) {
  auto r = parse_pc_requires("Name: png\nRequires: zlib >= 1.2, libnghttp2\nRequires.private: ${extra} @PRIV@ %x% foo-2.0,bar\nLibs: -lpng\nRequires.private:\n");
  CHECK(r == (std::vector<std::string>{"zlib", "libnghttp2", "foo-2.0", "bar"}));
  CHECK(parse_pc_requires("Requires-ish: no\nDescription: Requires: not one\n").empty());
}

TEST(a_dependent_that_lists_curl_but_not_nghttp2_is_a_gap_and_one_that_lists_both_is_not) {
  PcMap pcs = {{"pkgs/ftp/curl", {{"libcurl", {"libnghttp2", "zlib"}}}}, {"pkgs/www/nghttp2", {{"libnghttp2", {}}}}};
  DepMap g = {{"//pkgs/sysutils/nix:nix", {"//pkgs/ftp/curl:curl", "//pkgs/devel/libz:root"}},
              {"//pkgs/net/ok:ok", {"//pkgs/ftp/curl:curl", "//pkgs/www/nghttp2:nghttp2", "//pkgs/devel/libz:root"}},
              {"//pkgs/ftp/curl:curl", {}}, {"//build/x:y", {"//pkgs/ftp/curl:curl"}}};
  auto gaps = pc_requires_gaps(g, pcs);
  CHECK_EQ(gaps.size(), size_t(1));
  CHECK_EQ(gaps[0].dependent, std::string("//pkgs/sysutils/nix:nix"));
  CHECK_EQ(gaps[0].needs, std::string("libnghttp2"));   // zlib is provided by libz:root (names that mean one package)
  CHECK_EQ(gaps[0].via, std::string("//pkgs/ftp/curl:curl"));
  VerifyReport r;
  r.pc_gaps = gaps;
  CHECK(r.ok());   // advisory
  CHECK(render_verify(r).find("libnghttp2") != std::string::npos);
}

TEST(a_cached_graph_keeps_its_query_errors) {
  std::string path = std::string(getenv("TEST_TMPDIR") ? getenv("TEST_TMPDIR") : "/tmp") + "/verify-graph-test.tsv";
  { std::ofstream f(path); f << "#error\tno such target //x:pkg\n#unresolved\t//u:u\n//a:a\t//b:b\n//b:b\n"; }
  farmd::drv::release::GraphResult g;
  CHECK(farmd::drv::release::load_graph_file(path, &g));
  CHECK_EQ(g.query_errors.size(), size_t(1));
  CHECK_EQ(g.deps.size(), size_t(2));
  CHECK_EQ(g.edges, size_t(1));
  CHECK(g.unresolved.count("//u:u"));
  remove(path.c_str());
}

TEST_MAIN()
