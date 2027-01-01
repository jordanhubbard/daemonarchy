// SPDX-License-Identifier: BSD-2-Clause
// The folding of dependency graphs for the fleet page, what a release has left to build, the component graph and the fetch script.
#include "components.hpp"
#include "fleet_dag.hpp"
#include "fleet_fetch.hpp"
#include "testutil.hpp"

using namespace farmd;

namespace {
Json node(const Json& view, const std::string& id) {
  for (const auto& n : view.get("nodes").arr()) if (n.get("id").str() == id) return n;
  return Json();
}
bool edge(const Json& view, const std::string& from, const std::string& to) {
  for (const auto& e : view.get("edges").arr()) if (e.get("from").str() == from && e.get("to").str() == to) return true;
  return false;
}
dag::Graph big() {
  dag::Graph g;
  for (int i = 0; i < 2000; i++) g.deps["//pkgs/devel/lib" + std::to_string(i) + ":lib"] = {"//pkgs/core/c:c"};
  g.deps["//pkgs/core/c:c"] = {};
  g.deps["//system/tool:tool"] = {"//pkgs/devel/lib1:lib"};
  return g;
}
}  // namespace

TEST(a_large_graph_is_folded_to_what_fits_and_folders_open) {
  const dag::Graph g = big();
  Json top = dag::aggregate(g, "", 40);
  CHECK_EQ(top.get("total").as_int(), 2002);
  CHECK(top.get("nodes").arr().size() <= 40u);
  CHECK(node(top, "//pkgs/devel").get("folder").as_bool(false));
  CHECK_EQ(node(top, "//pkgs/devel").get("count").as_int(), 2000);
  CHECK(edge(top, "//pkgs/devel", "//pkgs/core/c:c"));
  Json in = dag::aggregate(g, "//pkgs/devel", 40);
  CHECK_EQ(in.get("total").as_int(), 2000);
  CHECK(in.get("nodes").arr().size() <= 40u + 14u);   // the boxes of the folder, and what it needs from outside
  CHECK(!node(in, "//pkgs/devel (others)").is_null());
  CHECK(node(in, "//pkgs/core").get("external").as_bool(false));   // outside the folder: folded to two levels
  long long held = 0;
  for (const auto& n : in.get("nodes").arr()) if (!n.get("external").as_bool(false)) held += n.get("count").as_int();
  CHECK_EQ(held, 2000);   // nothing is lost in the folding
  Json leaf = dag::aggregate(g, "//system", 40);
  CHECK(node(leaf, "//system/tool:tool").get("leaf").as_bool(false));
  // a focus is a whole path element, not a prefix of a name
  CHECK_EQ(dag::aggregate(g, "//pkgs/dev", 40).get("total").as_int(), 0);
}

TEST(what_is_left_of_a_release_has_the_states_of_its_ledger) {
  const auto deps = dag::parse_graph_tsv("#error\tx\n//a:a\n//b:b\t//a:a\n//c:c\t//b:b\n//d:d\t//a:a\n//e:e\t//d:d\n//f:f\t//a:a\n");
  const std::string ledger =
      "{\"ev\":\"node_built\",\"abi\":\"amd64\",\"label\":\"//a:a\"}\n"
      "{\"ev\":\"node_failed\",\"abi\":\"amd64\",\"label\":\"//d:d\"}\n"
      "{\"ev\":\"node_blocked\",\"abi\":\"amd64\",\"label\":\"//e:e\"}\n"
      "{\"ev\":\"node_built\",\"abi\":\"aarch64\",\"label\":\"//b:b\"}\n"
      "half a li";
  size_t built = 0;
  dag::Graph r = dag::remaining(deps, ledger, "amd64", {"//f:f"}, false, &built);
  CHECK_EQ(built, 1u);
  CHECK(!r.deps.count("//a:a"));
  CHECK_EQ(r.state["//b:b"], "ready");
  CHECK_EQ(r.state["//c:c"], "waiting");
  CHECK_EQ(r.state["//d:d"], "failed");
  CHECK_EQ(r.state["//e:e"], "blocked");
  CHECK_EQ(r.state["//f:f"], "running");
  Json v = dag::aggregate(r, "", 20);
  const dag::Graph again = dag::remaining(deps, ledger + "\n{\"ev\":\"run_start\"}\n", "amd64", {}, false, &built);
  CHECK_EQ(again.state.at("//d:d"), "ready");
  CHECK_EQ(again.state.at("//e:e"), "waiting");
  CHECK_EQ(built, 1u);
  CHECK_EQ(v.get("states").get("ready").as_int(), 1);
  CHECK_EQ(v.get("total").as_int(), 5);
  CHECK_EQ(dag::remaining(deps, ledger, "amd64", {}, true, nullptr).state["//a:a"], "built");
}

TEST(a_component_depends_on_components_through_what_lies_between) {
  std::vector<components::Component> c = {{"//p/app:app", "p/app", "app", "upstream_build"}, {"//p/lib:lib", "p/lib", "lib", "upstream_build"}};
  auto d = components::component_deps("digraph g {\n  \"//p/app:app\" -> \"//p/app:srcs\"\n  \"//p/app:srcs\" -> \"//p/lib:lib\"\n}\n", c);
  CHECK(d["//p/app:app"].count("//p/lib:lib"));
  CHECK(d["//p/lib:lib"].empty());
}

TEST(wrappers_stand_aside_and_components_are_grouped_by_category) {
  CHECK(components::is_wrapper("//build/nix/world:x"));
  CHECK(!components::is_wrapper("//pkgs/www/chromium:chromium"));
  std::vector<components::Component> v = {{"//pkgs/www/a:a", "pkgs/www/a", "a", "upstream_build"}, {"//pkgs/www/a:a_nix", "pkgs/www/a", "a_nix", "nix_pkg"},
                                          {"//pkgs/www/b:b_nix", "pkgs/www/b", "b_nix", "nix_pkg"}, {"//build/nix:w", "build/nix", "w", "nix_install"}};
  components::drop_wrappers(&v);
  CHECK_EQ(v.size(), 2u);   // a, and the package that has nothing beside it
  CHECK_EQ(components::category_of("pkgs/www/chromium"), "pkgs/www");
  CHECK_EQ(components::category_of("system/farmd-cpp"), "system");
  CHECK_EQ(components::category_of("pkgs"), "pkgs");
}

TEST(only_a_label_gets_into_the_fetch_script) {
  CHECK(fetch::label_ok("//pkgs/devel/libc++:libc++"));
  CHECK(!fetch::label_ok("//pkgs/x:y; rm -rf /"));
  CHECK(!fetch::label_ok("//pkgs/x:y'$(id)'"));
  CHECK(!fetch::label_ok("//pkgs/../etc:passwd"));
  CHECK(!fetch::label_ok("-o"));
  drv::FarmConfig c;
  drv::Profile p;
  drv::Worker w;
  w.name = "a"; w.abi = "amd64"; w.cache_url = "http://cache:9200";
  const std::string s = fetch::fetch_script(c, p, w, "0123456789ab", "amd64", {"//pkgs/x:y"});
  CHECK(s.find("build --config=freebsd-amd64") != std::string::npos);
  CHECK(s.find("--remote_cache=http://cache:9200") != std::string::npos);
  CHECK(s.find("cquery") != std::string::npos);
  CHECK(s.find("'//pkgs/x:y'") != std::string::npos);
  CHECK(s.find("0123456789ab") != std::string::npos);
}

TEST_MAIN()
