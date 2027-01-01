// SPDX-License-Identifier: BSD-2-Clause
#include <fstream>

#include "component_query.hpp"
#include "testing.hpp"
#include "testutil.hpp"

using namespace farmd;
using tu::TmpDir;

namespace {

query::Index tree() {
  query::Index x;
  x.items = {
      {"//pkgs/libc/libc:libc", "pkgs/libc/libc", "libc", "cc_library", "", "BSD-2-Clause", "", "", {"base", "desktop"}, {}},
      {"//pkgs/devel/qt6-base:qt6-base", "pkgs/devel/qt6-base", "qt6-base", "upstream_build", "6.8.1", "LGPL-3.0-only OR GPL-3.0-only", "devel/qt6-base",
       "//pkgs/devel/qt6-base:qt6-base_nix", {"desktop"}, {"//pkgs/libc/libc:libc"}},
      {"//pkgs/www/chromium:chromium", "pkgs/www/chromium", "chromium", "upstream_build", "140.0", "BSD-3-Clause", "www/chromium", "", {}, {"//pkgs/devel/qt6-base:qt6-base"}},
  };
  return x;
}

const query::Evidence kBuilt = [](const std::string& abi, std::set<std::string>* b, std::string* note, std::string* err) {
  if (abi != "amd64") { *err = "no record for " + abi; return false; }
  *b = {"//pkgs/libc/libc:libc", "//pkgs/devel/qt6-base:qt6-base_nix"};
  *note = "amd64: from a test";
  return true;
};

// the names selected, space separated; "!" and the message when refused
std::string pick(const std::string& expression, const query::Index& x = tree()) {
  std::set<std::string> out;
  std::vector<std::string> notes;
  std::string err, names;
  if (!query::select(x, expression, kBuilt, &out, &notes, &err)) return "!" + err;
  for (const auto& l : out) names += (names.empty() ? "" : " ") + l.substr(l.rfind(':') + 1);
  return names;
}

bool refused(const std::string& e, const std::string& why) { const std::string r = pick(e); return r.size() && r[0] == '!' && r.find(why) != std::string::npos; }

}  // namespace

TEST(a_bare_glob_means_what_it_always_has_and_side_by_side_is_or) {
  CHECK_EQ(pick("qt6*"), "qt6-base");
  CHECK_EQ(pick("//pkgs/www/*"), "chromium");
  CHECK_EQ(pick("qt6* chromium"), "qt6-base chromium");
  CHECK(!query::is_expression({"qt6*", "//pkgs/devel/*"}));
  CHECK(query::is_expression({"deps(chromium)"}));
  CHECK(query::is_expression({"a", "and", "b"}));
}

TEST(attributes_relations_and_the_three_operators) {
  CHECK_EQ(pick("path(pkgs/devel/*)"), "qt6-base");
  CHECK_EQ(pick("name(*o*)"), "chromium");
  CHECK_EQ(pick("kind(upstream*) and not name(chromium)"), "qt6-base");
  CHECK_EQ(pick("kind(\"cc_library rule\")"), "libc");
  CHECK_EQ(pick("license(*GPL*)"), "qt6-base");
  CHECK_EQ(pick("license(\"LGPL-3.0-only OR *\")"), "qt6-base");
  CHECK_EQ(pick("version(6.*) or origin(www/*)"), "qt6-base chromium");
  CHECK_EQ(pick("version(*)"), "qt6-base chromium");   // libc records none
  CHECK_EQ(pick("manifest(base)"), "libc");
  CHECK_EQ(pick("manifest(desktop) and not manifest(base)"), "qt6-base");
  CHECK_EQ(pick("deps(qt6-base)"), "qt6-base libc");
  CHECK_EQ(pick("rdeps(qt6-base)"), "qt6-base chromium");
  CHECK_EQ(pick("deps(chromium) and rdeps(libc) and not (chromium or libc)"), "qt6-base");
  CHECK_EQ(pick("libc or chromium and qt6*"), "libc");   // and binds tighter than or
  CHECK_EQ(pick("built(amd64)"), "libc");
  CHECK_EQ(pick("packaged(amd64)"), "qt6-base");
  CHECK_EQ(query::with_dependencies(tree(), {"//pkgs/www/chromium:chromium"}).size(), 3u);
}

TEST(what_cannot_be_known_is_an_error_not_an_empty_answer) {
  CHECK(refused("built(aarch64)", "no record for aarch64"));
  CHECK(refused("not packaged(aarch64)", "no record for aarch64"));
  query::Index x = tree();
  x.manifest_errors["base"] = "no manifest named base";
  CHECK_EQ(pick("manifest(base)", x), "!manifest(base) cannot be known: no manifest named base");
}

TEST(the_parser_refuses_what_it_does_not_understand) {
  CHECK(refused("", "empty"));
  CHECK(refused("deps(", "missing"));
  CHECK(refused("(libc", "a ) is missing"));
  CHECK(refused("libc)", "unexpected"));
  CHECK(refused("and libc", "needs something before"));
  CHECK(refused("libc and", "missing at the end"));
  CHECK(refused("somepath(a)", "no such function"));
  CHECK(refused("manifest(server)", "base or desktop"));
  CHECK(refused("built(riscv64)", "amd64 or aarch64"));
  CHECK(refused("name(a b)", "one argument"));
  CHECK(refused("name((a))", "one word"));
  CHECK(refused("\"open", "quote"));
  CHECK(refused(std::string(query::kMaxExpression + 1, 'a'), "longer than"));
  std::string many, deep;
  for (int i = 0; i < 101; i++) many += "a ";
  CHECK(refused(many, "more than"));
  for (int i = 0; i < 60; i++) deep += "not ";
  CHECK(refused(deep + "a", "nested too deeply"));
}

TEST(evidence_is_every_ledger_and_says_how_much_is_from_other_commits) {
  TmpDir d;
  const std::string runs = d.path + "/runs";
  ::mkdir(runs.c_str(), 0700);
  ::mkdir((runs + "/r1").c_str(), 0700);
  std::ofstream(runs + "/r1/release.ledger.jsonl") << "{\"commit\":\"aaaaaaaaaaaaaaaa\",\"dry_run\":false,\"ev\":\"run_start\"}\n"
                                                      "{\"abi\":\"amd64\",\"ev\":\"node_built\",\"label\":\"//x:y\"}\n";
  std::set<std::string> built;
  std::string note, err;
  CHECK(query::ledger_evidence(runs, d.path + "/none", "aaaaaaaaaaaaaaaa")("amd64", &built, &note, &err));
  CHECK_EQ(built.count("//x:y"), 1u);
  CHECK(note.find("; 0 of them only by runs of other commits") != std::string::npos);
  built.clear();
  CHECK(query::ledger_evidence(runs, d.path + "/none", "bbbbbbbbbbbbbbbb")("amd64", &built, &note, &err));
  CHECK(note.find("; 1 of them only by runs of other commits than bbbbbbbbbbbb") != std::string::npos);
  CHECK(!query::ledger_evidence(runs, d.path + "/none", "aaaaaaaaaaaaaaaa")("aarch64", &built, &note, &err));
  CHECK(err.find("cannot be known") != std::string::npos);
}

TEST_MAIN()
