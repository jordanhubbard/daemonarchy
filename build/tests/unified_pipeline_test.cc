// Integration test of the unified monorepo build/Nix pipeline (MONO-001): what the Bazel rules nix_pkg, nix_system_index, kernel_kbi and
// abi_fingerprint produced for the sample packages of this directory (the unit tests of the tools are //build/tools:nixtool_test).
// Arguments, in order: report.json packages.nix names.tsv unresolved.txt core-tool-install.list abi kbi.digest upstream-install.list
#include <filesystem>
#include <iostream>
#include <regex>

#include "build/tools/testing.h"
#include "pkgs/sysutils/daemonarchy-pkg/dnix/json.h"

using dnix::Json;
namespace fs = std::filesystem;

static std::vector<std::string> g_args;
static std::string arg(size_t i) { return g_args.at(i); }
static Json report() { return Json::parse(bt::read_file(arg(0))); }
static std::vector<std::string> strs(const Json &a) { std::vector<std::string> v; for (const auto &x : a.a) v.push_back(x.s); return v; }
static bool contains(const std::vector<std::string> &v, const std::string &s) { for (const auto &x : v) if (x == s) return true; return false; }

TEST(unified_index_resolves_mixed_provenance_and_kbi) {
  CHECK_EQ(bt::strip(bt::read_file(arg(3))), std::string(""));
  Json r = report();
  CHECK_EQ(r.at("schema").s, std::string("daemonarchy/unified-package-index@1"));
  CHECK_EQ(r.at("unresolved_count").i, 0);
  CHECK_EQ(r.at("package_count").i, 7);
  const Json &pkgs = r.at("packages");
  // upstream-built packages depend directly on the in-tree core library in the same graph
  CHECK(contains(strs(pkgs.at("sample-upstream").at("deps")), "sample-core-lib"));
  CHECK(contains(strs(pkgs.at("sample-upstream-legacy").at("deps")), "sample-core-lib"));
  CHECK(contains(strs(pkgs.at("sample-core-tool").at("deps")), "sample-core-lib"));
  // the Linux-ABI driver resolves its KBI requirement to sample-kernel
  CHECK(contains(strs(pkgs.at("sample-linux-drv").at("deps")), "sample-kernel"));
  CHECK_EQ(pkgs.at("sample-linux-drv").at("kbi_requires").a.size(), 1u);
  CHECK(pkgs.at("sample-linux-drv").at("kbi_requires").a[0].s.rfind("linuxdrv:", 0) == 0);
  // the real system-shims package is in the same unified index
  CHECK_EQ(pkgs.at("system-shims").at("owner").s, std::string("package-engine"));
  CHECK_EQ(pkgs.at("system-shims").at("stratum").s, std::string("system"));
  // reverse SBOM index and the multi-version coexistence audit
  const Json &sbom = r.at("compiled_deps_index");
  CHECK(strs(sbom.at("cargo:serde@1.0.215").at("used_by")) == (std::vector<std::string>{"sample-upstream", "sample-upstream-legacy"}));
  CHECK(strs(sbom.at("cargo:syn@2.0.90").at("used_by")) == (std::vector<std::string>{"sample-upstream"}));
  CHECK(strs(sbom.at("cargo:syn@1.0.109").at("used_by")) == (std::vector<std::string>{"sample-upstream-legacy"}));
  CHECK(strs(sbom.at("in-tree:linuxdrv-alloc@1.7.0").at("used_by")) == (std::vector<std::string>{"sample-linux-drv"}));
  CHECK_EQ(r.at("multi_version_deps").canonical(), std::string("{\"cargo:syn\":[\"1.0.109\",\"2.0.90\"]}"));
  CHECK(strs(r.at("strata").at("kernel")) == (std::vector<std::string>{"sample-kernel", "sample-linux-drv"}));
  CHECK(strs(r.at("strata").at("core")) == (std::vector<std::string>{"sample-core-lib", "sample-core-tool"}));
  CHECK(strs(r.at("strata").at("system")) == (std::vector<std::string>{"system-shims"}));
  CHECK(strs(r.at("strata").at("app")) == (std::vector<std::string>{"sample-upstream", "sample-upstream-legacy"}));
  // the generated packages.nix references every package in one attribute set
  std::string nix = bt::read_file(arg(1));
  for (const char *p : {"sample-core-lib", "sample-core-tool", "sample-upstream", "sample-kernel", "sample-linux-drv", "system-shims"})
    CHECK(nix.find(std::string("\"") + p + "\" = import ") != std::string::npos);
  // pkg-names.tsv exposes the aliases of both the shims and the upstream packages
  std::map<std::string, std::vector<std::string>> names;
  for (const auto &line : bt::splitlines(bt::read_file(arg(2)))) if (!bt::strip(line).empty()) { auto f = bt::split(line, '\t'); names[f[0]] = f; }
  auto owner = [&](const char *alias) { auto it = names.find(alias); return it == names.end() || it->second.size() < 3 ? std::string("(no such name)") : it->second[2]; };
  CHECK_EQ(owner("make"), std::string("system-shims"));
  CHECK_EQ(owner("pkg"), std::string("system-shims"));
  CHECK_EQ(owner("up-tool"), std::string("sample-upstream"));
  CHECK_EQ(owner("sample-drv"), std::string("sample-linux-drv"));
}

TEST(abi_fingerprint_format) {
  CHECK(std::regex_match(bt::strip(bt::read_file(arg(5))), std::regex("daemonarchy1\\.7-(amd64|aarch64)-[0-9a-f]{12}")));
}

TEST(every_package_owner_is_a_declared_literate_ai_component) {
  std::set<std::string> declared;
  for (const auto &e : fs::directory_iterator("components")) if (fs::exists(e.path() / "component.md")) declared.insert(e.path().filename().string());
  CHECK(!declared.empty());
  Json r = report();
  for (const auto &kv : r.at("packages").o) {
    if (!declared.count(kv.second.at("owner").s)) { std::cerr << kv.first << " declares unknown component " << kv.second.at("owner").s << "\n"; CHECK(false); }
  }
}

TEST(setuid_mode_stripped_for_store_and_preserved_in_manifest) {
  CHECK(bt::read_file(arg(4)).find("f 0555 4755 usr/bin/sample-tool") != std::string::npos);
}

TEST(upstream_modes_and_owner_reach_the_manifest) {
  auto rows = bt::splitlines(bt::read_file(arg(7)));
  CHECK(contains(rows, "f 0555 4111 usr/bin/up-tool"));
  CHECK(contains(rows, "o root wheel usr/bin/up-tool"));
}

TEST(kbi_digest_matches_driver_requirement) {
  std::string digest = bt::strip(bt::read_file(arg(6)));
  CHECK(std::regex_match(digest, std::regex("[0-9a-f]{64}")));
  Json r = report();
  CHECK(strs(r.at("packages").at("sample-linux-drv").at("kbi_requires")) == (std::vector<std::string>{"linuxdrv:" + digest}));
  CHECK(strs(r.at("packages").at("sample-kernel").at("kbi_provides")) == (std::vector<std::string>{"linuxdrv:" + digest}));
}

// dist_set: the store directory of the package, its index (with the world list) and the set digest in the report. The rule's outputs come
// after the other arguments in the order Bazel lists them (a directory, a directory, then .index.json, .list, .log, .report files).
TEST(dist_set_packs_a_partial_set_of_the_base_manifest) {
  std::string report, index, log;
  for (size_t i = 8; i < g_args.size(); i++) {
    const std::string &a = g_args[i];
    if (bt::ends_with(a, ".report")) report = a;
    else if (bt::ends_with(a, ".index.json")) index = a;
    else if (bt::ends_with(a, ".log")) log = a;
  }
  CHECK(!report.empty() && !index.empty() && !log.empty());
  std::string digest = bt::strip(bt::read_file(report));
  CHECK(std::regex_match(digest, std::regex("[0-9a-f]{64}")));
  Json idx = Json::parse(bt::read_file(index));
  CHECK_EQ(idx.at("format").s, std::string("daemonarchy-index/1"));
  CHECK_EQ(idx.at("world").a.size(), 1u);
  CHECK_EQ(idx.at("world").a[0].s, std::string("bazel://build/tests:sample_install"));
  const Json &pkg = idx.at("packages").at("bazel://build/tests:sample_install");
  CHECK(bt::base_name(pkg.at("store").s).size() > 33 && bt::ends_with(pkg.at("store").s, "-sample-install-1.0"));
  std::string text = bt::read_file(log);
  CHECK(text.find("mkindex: 1 packages") != std::string::npos);
  CHECK(text.find("missing [") != std::string::npos);   // the roots of the manifest that are not built are reported, and the set is partial
}

int main(int argc, char **argv) {
  g_args.assign(argv + 1, argv + argc);
  if (g_args.size() < 8) { std::cerr << "usage: unified_pipeline_test report nix names unresolved core-tool-list abi kbi upstream-list\n"; return 2; }
  return tt::run_all();
}
