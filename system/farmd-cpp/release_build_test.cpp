// SPDX-License-Identifier: BSD-2-Clause
// `farmctl build world|ports|release`: the manifests' closures per ABI, the commit and the dirty tree, the farm of one, keep-going with a failure report,
// resume, and the gates (base and desktop block the release, everything only advises), against a scripted farm (farm_fake_env.hpp).
#include <fstream>
#include <sstream>

#include "farm_fake_env.hpp"
#include "release_build.hpp"
#include "release_progress.hpp"
#include "release_ledger.hpp"
#include "release_graph.hpp"
#include "sched.hpp"
#include "testutil.hpp"

using namespace tu;
namespace rel = farmd::drv::release;

namespace {
const std::string kCommit(40, 'a');

std::string manifest(const std::string& name, const std::string& includes, const std::string& roots) {
  return "{\"format\":\"daemonarchy-manifest/1\",\"name\":\"" + name + "\",\"version\":\"1.7.0\",\"title\":\"T " + name + "\",\"arches\":[\"amd64\",\"aarch64\"],"
         "\"includes\":[" + includes + "],\"roots\":[" + roots + "]}";
}
std::string root(const std::string& ref, const std::string& extra = "") { return "{\"ref\":\"" + ref + "\",\"default\":true" + extra + "}"; }

// A repository as `git show`, `git cat-file`, `git rev-parse` and `git status` see it.
struct Repo {
  std::map<std::string, std::string> files;
  std::string status;                       // `git status --porcelain` output
  std::string head = kCommit;
  Repo() {
    files["build/world_members.bzl"] = "WORLD_MEMBERS = [\n    \"//pkgs/core/ls:ls\",\n]\n\nWORLD_MEMBERS_AMD64 = [\n    \"//pkgs/boot/amd:amd\",\n]\n\nWORLD_MEMBERS_AARCH64 = [\n    \"//pkgs/boot/arm:arm\",\n]\n";
    files["build/ports/ports_index.json"] = "{\"devel/git\": {\"pkg\": \"pkgs/devel/git\"}}";
    files["pkgs/devel/git/BUILD.bazel"] = "upstream_build(\n    name = \"git\",\n)\nnix_pkg(\n    name = \"git_nix\",\n)\n";
    files["profiles/base.manifest.json"] = manifest("base", "", root("world:members") + "," + root("port:devel/git") + "," + root("port:lang/missing"));
    files["profiles/desktop.manifest.json"] = manifest("desktop", "\"base\"", root("bazel://pkgs/x11/hypr:hypr") + "," + root("bazel://pkgs/x11/chrome:chrome", ",\"arch\":[\"amd64\"]"));
    files["profiles/everything.manifest.json"] = manifest("everything", "\"base\",\"desktop\"", root("bazel://pkgs/misc/extra:extra"));
  }
  std::function<ExecResult(const std::vector<std::string>&)> fn() {
    return [this](const std::vector<std::string>& a) {
      ExecResult r;
      if (a[0] == "rev-parse") { std::string ref = a[1].substr(0, a[1].find('^')); r.rc = 0; r.out = (ref == "HEAD" ? head : ref.size() == 40 ? ref : kCommit) + "\n"; return r; }
      if (a[0] == "status") { r.rc = 0; r.out = status; return r; }
      if (a[0] == "show" || a[0] == "cat-file") {
        std::string spec = a.back();
        auto it = files.find(spec.substr(spec.find(':') + 1));
        if (it == files.end()) { r.rc = 128; return r; }
        r.rc = 0;
        if (a[0] == "show") r.out = it->second;
        return r;
      }
      r.rc = 1;
      return r;
    };
  }
};

struct Rig {
  TmpDir td;
  Repo repo;
  FakeEnv env;
  std::string farm, base_flags = "--no-graph";   // most tests are about the flat list; GraphRig turns the graph on
  Rig(std::initializer_list<const char*> abis = {"amd64"}) {
    env.repo = td.path;
    env.git_fn = repo.fn();
    env.tick = 0.001;
    run_sh("mkdir -p " + td.path + "/fleet");
    { std::ofstream(td.path + "/fleet/config.json") << "{\"bazel\":{\"config\":\"freebsd\",\"jobs\":4}}"; }
    std::string ws;
    int i = 0;
    for (const char* abi : abis) {
      i++;
      ws += std::string(i > 1 ? "," : "") + "{\"name\":\"w" + std::to_string(i) + "\",\"abi\":\"" + abi + "\",\"farmd\":\"http://x/w" + std::to_string(i) + "\",\"ssh\":[\"ssh\",\"w\"]}";
    }
    farm = td.path + "/farm.json";
    { std::ofstream(farm) << "{\"workers\":[" << ws << "]}"; }
  }
  static void run_sh(const std::string& c) { if (system(c.c_str()) != 0) {} }
  int go(const std::string& sub, std::string args) {
    std::vector<std::string> v;
    std::stringstream ss("--config " + farm + " --no-sync --poll 0 --progress-interval 0 --no-gc --progress-dir " + td.path + "/progress " + base_flags + " --label rb " + args);
    std::string w;
    while (ss >> w) v.push_back(w);
    return rel::command(env, sub, v);
  }
  Json report(const std::string& path) {
    Json j; std::string err;
    std::ifstream f(path); std::stringstream s; s << f.rdbuf();
    CHECK(Json::parse(s.str(), &j, &err));
    return j;
  }
  const Json& manifest_of(const Json& rep, const std::string& name) {
    for (const auto& m : rep.get("manifests").arr()) if (m.get("name").str() == name) return m;
    static Json none;
    return none;
  }
};
}  // namespace

namespace {
std::map<std::string, std::set<std::string>> parse_loads_for_test() {
  // what the release query prints: "B <BUILD label>" then the "L <loaded label>" lines of that package
  return drv::release::parse_loads(
      "B //build/rules:BUILD.bazel\n"
      "B //pkgs/devel/libz:BUILD.bazel\nL //build/rules:pkg.bzl\nL //pkgs/kernel/core/conf:kernel.bzl\nL @rules_cc//cc:defs.bzl\n"
      "B //pkgs/ftp/curl:BUILD.bazel\nL //build/rules:pkg.bzl\n"
      "B //:BUILD.bazel\nL //build/rules:lib.bzl\n");
}
}  // namespace

TEST(the_shard_closure_of_a_node_is_the_shards_of_every_package_and_source_file_it_reaches_and_the_bzl_files_they_load) {
  drv::release::GraphResult gr;
  sched::RawGraph raw;
  raw["//pkgs/ftp/curl:curl"] = {"//pkgs/devel/libz:root", "//pkgs/ftp/curl:src/main.c", "@bazel_tools//tools/cpp:toolchain"};
  raw["//pkgs/devel/libz:root"] = {"//pkgs/kernel/core:sys/zlib.h", "//pkgs/kernel/core:dev/mlx5/mlx5.h", "//:world_file"};
  raw["//pkgs/other/x:x"] = {"//pkgs/other/y:y"};
  // the kernel is cut by subdirectory: its own files, sys/ and dev/mlx5
  srcsync::ShardMap map(std::set<std::string>{"pkgs/kernel/core", "pkgs/kernel/core/sys", "pkgs/kernel/core/dev/mlx5", "pkgs/ftp/curl", "pkgs/devel/libz", "pkgs/other/x", "pkgs/other/y", "pkgs/odd/lonely", "build"});
  std::set<std::string> rules = {"//pkgs/ftp/curl:curl", "//pkgs/devel/libz:root", "//pkgs/other/x:x", "//pkgs/other/y:y", "//pkgs/odd/lonely:l"};
  std::map<std::string, std::set<std::string>> loads = parse_loads_for_test();
  auto pk = drv::release::shard_closures(raw, {"//pkgs/ftp/curl:curl", "//pkgs/other/x:x", "//pkgs/odd/lonely:l"}, map, &rules, &loads);
  // the .bzl files loaded by pkgs/devel/libz live in build/ and in the kernel's conf/ (which belongs to the kernel's own shard here); @rules_cc is not ours
  CHECK_EQ(pk["//pkgs/ftp/curl:curl"], (std::set<std::string>{"pkgs/ftp/curl", "pkgs/devel/libz", "pkgs/kernel/core", "pkgs/kernel/core/sys", "pkgs/kernel/core/dev/mlx5", ".", "build"}));   // "." holds the root files; @bazel_tools is not ours
  CHECK_EQ(pk["//pkgs/other/x:x"], (std::set<std::string>{"pkgs/other/x", "pkgs/other/y"}));
  CHECK_EQ(pk["//pkgs/odd/lonely:l"], (std::set<std::string>{"pkgs/odd/lonely"}));   // a node with no edges is its own package
  // without `rules` only packages count: the file labels are then taken for packages' own targets
  auto pk2 = drv::release::shard_closures(raw, {"//pkgs/ftp/curl:curl"}, map, nullptr, nullptr);
  CHECK(!pk2["//pkgs/ftp/curl:curl"].count("pkgs/kernel/core/sys"));
  std::string path = std::string(getenv("TEST_TMPDIR") ? getenv("TEST_TMPDIR") : "/tmp") + "/pk-" + std::to_string(getpid()) + ".tsv";
  { std::ofstream f(path); for (const auto& kv : pk) { f << kv.first; for (const auto& p : kv.second) f << '\t' << p; f << '\n'; } }
  CHECK(drv::release::load_shards_file(path, &gr));
  CHECK_EQ(gr.shards, pk);
  unlink(path.c_str());
  CHECK(drv::release::shards_file_for("/c/graph.tsv", map) != drv::release::shards_file_for("/c/graph.tsv", srcsync::ShardMap(std::set<std::string>{"pkgs/kernel/core"})));   // another plan, another file
}

TEST(world_members_are_the_common_list_and_the_abis_own) {
  Repo r;
  auto amd = rel::world_members(r.files["build/world_members.bzl"], "amd64");
  CHECK(amd == (std::vector<std::string>{"//pkgs/boot/amd:amd", "//pkgs/core/ls:ls"}));
  auto arm = rel::world_members(r.files["build/world_members.bzl"], "aarch64");
  CHECK(arm == (std::vector<std::string>{"//pkgs/boot/arm:arm", "//pkgs/core/ls:ls"}));
}

TEST(a_manifests_targets_are_its_resolved_closure_per_abi) {
  Rig g;
  rel::Loader l(g.env, kCommit);
  Json m; std::string name, err;
  CHECK(l.load("desktop", &m, &name, &err));
  rel::Resolved res;
  CHECK(rel::resolve(l, m, "amd64", &res, &err));
  CHECK_EQ(res.refs.size(), size_t(5));                    // base first (world:members, git, missing), then the desktop's own
  CHECK_EQ(res.refs[0], std::string("world:members"));
  rel::Targets t = rel::targets_for(g.env, kCommit, res.refs, "amd64");
  CHECK(t.labels == (std::vector<std::string>{"//pkgs/boot/amd:amd", "//pkgs/core/ls:ls", "//pkgs/devel/git:git", "//pkgs/devel/git:git_nix", "//pkgs/x11/chrome:chrome", "//pkgs/x11/hypr:hypr"}));
  CHECK(t.unbuilt == (std::vector<std::string>{"port:lang/missing"}));   // a port that is not converted is said, never failed
  CHECK(rel::resolve(l, m, "aarch64", &res, &err));
  t = rel::targets_for(g.env, kCommit, res.refs, "aarch64");
  CHECK(std::find(t.labels.begin(), t.labels.end(), "//pkgs/x11/chrome:chrome") == t.labels.end());   // amd64 only
  CHECK(std::find(t.labels.begin(), t.labels.end(), "//pkgs/boot/arm:arm") != t.labels.end());
}

TEST(includes_cycles_exclusions_and_missing_manifests_are_reported) {
  Rig g;
  g.repo.files["profiles/a.manifest.json"] = manifest("a", "\"b\"", root("bazel://x:a"));
  g.repo.files["profiles/b.manifest.json"] = manifest("b", "\"a\"", root("bazel://x:b"));
  g.repo.files["profiles/c.manifest.json"] = "{\"format\":\"daemonarchy-manifest/1\",\"name\":\"c\",\"version\":\"1\",\"title\":\"c\",\"arches\":[\"amd64\"],\"includes\":[\"base\"],\"exclude\":[\"port:devel/git\"],\"roots\":[]}";
  rel::Loader l(g.env, kCommit);
  Json m; std::string name, err;
  CHECK(l.load("a", &m, &name, &err));
  rel::Resolved res;
  CHECK(!rel::resolve(l, m, "amd64", &res, &err));
  CHECK(err.find("cycle") != std::string::npos);
  CHECK(l.load("c", &m, &name, &err));
  CHECK(rel::resolve(l, m, "amd64", &res, &err));
  CHECK(std::find(res.refs.begin(), res.refs.end(), "port:devel/git") == res.refs.end());
  CHECK(!rel::resolve(l, m, "aarch64", &res, &err));               // c supports amd64 only
  CHECK(!l.load("nosuch", &m, &name, &err));
  CHECK(err.find("no manifest named nosuch") != std::string::npos);
}

TEST(the_manifest_validator_refuses_what_the_schema_does) {
  Json m; std::string err;
  CHECK(Json::parse(manifest("ok", "", root("port:a/b")), &m, &err));
  CHECK(rel::validate_manifest(m).empty());
  CHECK(Json::parse("{\"format\":\"x\",\"name\":\"Bad\",\"version\":\"1\",\"title\":\"\",\"arches\":[\"sparc\"],\"typo\":1,\"roots\":[{\"ref\":\"nix:foo\"},{\"ref\":\"port:a/b\",\"default\":false}]}", &m, &err));
  CHECK(rel::validate_manifest(m).size() >= 6);
}

TEST(the_shipped_manifests_are_valid_and_everything_is_the_superset) {
  const char* roots[] = {"profiles/", "../_main/profiles/", "../../profiles/"};
  int seen = 0;
  for (const char* r : roots) {
    std::ifstream probe(std::string(r) + "base.manifest.json");
    if (!probe) continue;
    for (const char* n : {"base", "desktop", "everything"}) {
      std::ifstream f(std::string(r) + n + ".manifest.json");
      CHECK_MSG(bool(f), n);
      std::stringstream s; s << f.rdbuf();
      Json m; std::string err;
      CHECK(Json::parse(s.str(), &m, &err));
      for (const auto& p : rel::validate_manifest(m)) CHECK_MSG(false, std::string(n) + ": " + p);
      if (std::string(n) == "everything") {
        CHECK(m.get("includes").arr().size() == 2);
        CHECK(m.get("roots").arr().size() > 100);
      }
      seen++;
    }
    break;
  }
  if (!seen) fprintf(stderr, "(profiles/ is not in the test data here: skipped)\n");
}

TEST(the_everything_manifest_lists_every_unpruned_buildable_package) {
  TmpDir td;
  Rig::run_sh("mkdir -p " + td.path + "/pkgs/a/one " + td.path + "/pkgs/a/two " + td.path + "/pkgs/b/pruned " + td.path + "/pkgs/c/none");
  { std::ofstream(td.path + "/.bazelignore") << "# pruned\npkgs/b/pruned\n"; }
  { std::ofstream(td.path + "/pkgs/a/one/BUILD.bazel") << "upstream_build(\n    name = \"one\",\n)\nnix_pkg(\n    name = \"one_nix\",\n)\ncc_binary(name = \"native\")\n"; }
  { std::ofstream(td.path + "/pkgs/a/two/BUILD.bazel") << "daemonarchy_pkg(\n    name = \"two\",\n)\n"; }
  { std::ofstream(td.path + "/pkgs/b/pruned/BUILD.bazel") << "upstream_build(\n    name = \"pruned\",\n)\n"; }
  { std::ofstream(td.path + "/pkgs/c/none/BUILD.bazel") << "cc_binary(name = \"none\")\n"; }
  std::string err, text = rel::generate_everything(td.path, &err);
  Json m;
  CHECK(Json::parse(text, &m, &err));
  CHECK(rel::validate_manifest(m).empty());
  std::vector<std::string> refs;
  for (const auto& r : m.get("roots").arr()) refs.push_back(r.get("ref").str());
  CHECK(refs == (std::vector<std::string>{"bazel://pkgs/a/one:one", "bazel://pkgs/a/one:one_nix", "bazel://pkgs/a/two:two"}));
  CHECK_EQ(rel::generate_everything(td.path, &err), text);           // deterministic
}

TEST(the_farm_is_found_by_flag_then_environment_then_home_then_the_checkout_else_it_is_the_local_farmd) {
  TmpDir td;
  Rig::run_sh("mkdir -p " + td.path + "/home/.config/farmd " + td.path + "/repo/fleet");
  std::string src;
  setenv("HOME", (td.path + "/home").c_str(), 1);
  unsetenv("FARMCTL_FARM");
  CHECK_EQ(rel::find_farm_config("", td.path + "/repo", &src), std::string(""));   // nothing: the farm of one
  { std::ofstream(td.path + "/repo/fleet/farm.local.json") << "{}"; }
  CHECK_EQ(rel::find_farm_config("", td.path + "/repo", &src), td.path + "/repo/fleet/farm.local.json");
  { std::ofstream(td.path + "/home/.config/farmd/farm.json") << "{}"; }
  CHECK_EQ(rel::find_farm_config("", td.path + "/repo", &src), td.path + "/home/.config/farmd/farm.json");
  setenv("FARMCTL_FARM", "/env/farm.json", 1);
  CHECK_EQ(rel::find_farm_config("", td.path + "/repo", &src), std::string("/env/farm.json"));
  CHECK_EQ(rel::find_farm_config("/flag.json", td.path + "/repo", &src), std::string("/flag.json"));
  unsetenv("FARMCTL_FARM");
  FarmConfig one = rel::local_farm("x86_64");
  CHECK_EQ(one.workers.size(), size_t(1));
  CHECK_EQ(one.workers[0].abi, std::string("amd64"));
  CHECK((one.workers[0].ssh == std::vector<std::string>{"sh", "-c"}));   // reached without ssh
  CHECK_EQ(rel::local_farm("arm64").workers[0].abi, std::string("aarch64"));
  CHECK_EQ(rel::abi_of_machine("riscv64"), std::string(""));
}

TEST(a_dirty_tree_is_refused_unless_allowed_and_only_the_commit_is_built) {
  Rig g;
  g.repo.status = " M system/farmd-cpp/fanout.cpp\n";
  CHECK_EQ(g.go("world", "--list"), 2);
  CHECK(g.env.rsh_calls.empty() && g.env.submitted.empty());
  CHECK_EQ(g.go("world", "--list --allow-dirty"), 0);
  CHECK_EQ(g.go("world", "--list --commit " + std::string(40, 'b')), 0);   // another commit than HEAD is not affected by the tree
}

TEST(world_builds_the_base_closure_and_reports_it_per_manifest_and_abi) {
  Rig g({"amd64", "aarch64"});
  std::string rep = g.td.path + "/r.json";
  CHECK_EQ(g.go("world", "--chunk 100 --report " + rep), 0);
  Json j = g.report(rep);
  const Json& base = g.manifest_of(j, "base");
  CHECK_EQ(base.get("gate").str(), std::string("blocking"));
  CHECK_EQ(base.get("abis").get("amd64").get("targets").as_int(), 4);     // ls, amd, git, git_nix
  CHECK_EQ(base.get("abis").get("amd64").get("built").as_int(), 4);
  CHECK_EQ(base.get("abis").get("aarch64").get("built").as_int(), 4);
  CHECK_EQ(j.get("exit_status").as_int(), 0);
  CHECK(j.get("release_blockers_passed").as_bool());
  CHECK_EQ(base.get("unbuilt_refs").arr().size(), size_t(1));
}

TEST(one_failing_package_does_not_stop_the_rest_and_every_failure_is_reported) {
  Rig g;
  g.env.log_fn = [&](const Worker&, const std::string& id) {
    std::string script = g.env.tasks.at(id).script;
    std::string out = "INFO: Build completed";
    if (script.find("//pkgs/devel/git:git ") != std::string::npos || script.find("//pkgs/boot/amd:amd") != std::string::npos)
      out = "ERROR: /w/pkgs/x/BUILD.bazel:1:1: Building upstream package x failed: (Exit 2) for //pkgs/boot/amd:amd\\nFAILED: Build did NOT complete successfully";
    for (size_t p; (p = out.find("\\n")) != std::string::npos;) out.replace(p, 2, "\n");
    return out;
  };
  std::string rep = g.td.path + "/r.json";
  CHECK_EQ(g.go("world", "--chunk 1 --report " + rep), 1);               // base is a blocker
  Json j = g.report(rep);
  const Json& e = g.manifest_of(j, "base").get("abis").get("amd64");
  CHECK_EQ(e.get("built").as_int(), 3);                                    // every other label was still built
  CHECK_EQ(e.get("failed").arr().size(), size_t(1));
  CHECK_EQ(e.get("failed").arr()[0].get("label").str(), std::string("//pkgs/boot/amd:amd"));
  CHECK(!e.get("failed").arr()[0].get("task").str().empty());             // where to find its log
  CHECK(!e.get("failed").arr()[0].get("worker").str().empty());
  CHECK(!j.get("release_blockers_passed").as_bool());
  {   // the progress snapshot for the fleet page: the end, the rows and the failed root with what it blocks
    rel::FeedOptions fo;
    fo.dirs = {g.td.path + "/progress"};
    Json feed = rel::load_progress(fo, static_cast<double>(time(nullptr)));
    CHECK_EQ(feed.get("runs").arr().size(), size_t(1));
    const Json& pr = feed.get("runs").arr()[0];
    CHECK_EQ(pr.get("stage").str(), std::string("failed"));
    CHECK_EQ(pr.get("command").str(), std::string("world"));
    CHECK_EQ(pr.get("exit_status").as_int(), 1);
    CHECK_EQ(pr.get("manifests").arr()[0].get("name").str(), std::string("base"));
    CHECK_EQ(pr.get("manifests").arr()[0].get("built").as_int(), 3);
    CHECK_EQ(pr.get("manifests").arr()[0].get("failed").as_int(), 1);
    CHECK_EQ(pr.get("failed_roots").arr().size(), size_t(1));
    CHECK_EQ(pr.get("failed_roots").arr()[0].get("label").str(), std::string("//pkgs/boot/amd:amd"));
    CHECK(!pr.get("stages").arr().empty());
  }
  // resume: only what failed is built again, and it passes now
  g.env.log_fn = nullptr;
  size_t before = g.env.submitted.size();
  CHECK_EQ(g.go("world", "--chunk 1 --resume " + rep), 0);
  CHECK_EQ(g.env.submitted.size() - before, size_t(1));
  CHECK(g.env.tasks.at("t" + std::to_string(g.env.n)).script.find("//pkgs/boot/amd:amd") != std::string::npos);
}

// The user saw a run that was still building reported as failed: release.json said "failed", exit status 1, from its first snapshot.
TEST(a_report_written_while_the_run_goes_says_in_progress_not_failed) {
  Rig g;
  std::string rep = g.td.path + "/r.json", seen;
  int asked = 0;
  g.env.state_fn = [&](const Worker&, const std::string&) {
    TaskInfo ti;
    ti.answered = true;
    if (seen.empty()) { std::ifstream f(rep); std::stringstream s; s << f.rdbuf(); seen = s.str(); }
    ti.state = seen.empty() && ++asked < 200 ? "running" : "succeeded";
    return ti;
  };
  CHECK_EQ(g.go("release", "--progress-interval 0 --report " + rep), 0);
  Json mid;
  std::string err;
  CHECK(Json::parse(seen, &mid, &err));
  CHECK(!mid.get("complete").as_bool());
  CHECK(mid.get("exit_status").is_null());
  CHECK(mid.get("release_blockers_passed").is_null());
  CHECK_EQ(g.manifest_of(mid, "base").get("status").str(), std::string("in_progress"));
  CHECK_EQ(g.manifest_of(g.report(rep), "base").get("status").str(), std::string("passed"));
}

TEST(only_filters_the_labels_by_glob) {
  Rig g;
  CHECK_EQ(g.go("world", "--only //pkgs/core/* --only //pkgs/devel/git:git"), 0);
  size_t n = 0;
  for (const auto& kv : g.env.tasks) { CHECK(kv.second.script.find("//pkgs/boot/amd") == std::string::npos); n++; }
  CHECK_EQ(n, size_t(1));
}

TEST(everything_is_advisory_a_failure_there_has_its_own_status_and_does_not_mask_a_blocker) {
  Rig g;
  g.env.log_fn = [&](const Worker&, const std::string& id) {
    std::string script;
    { std::lock_guard<std::mutex> l(g.env.mu); script = g.env.tasks.at(id).script; }
    return script.find("//pkgs/misc/extra:extra") != std::string::npos ? std::string("ERROR: /w/BUILD.bazel:1:1: Building //pkgs/misc/extra:extra failed\n") : std::string("INFO: ok");
  };
  std::string rep = g.td.path + "/r.json";
  CHECK_EQ(g.go("ports", "--report " + rep), 3);                          // everything alone: advisory failure
  CHECK_EQ(g.manifest_of(g.report(rep), "everything").get("gate").str(), std::string("advisory"));
  CHECK_EQ(g.go("release", "--report " + rep), 3);                        // blockers pass, everything fails behind them
  Json j = g.report(rep);
  CHECK(j.get("release_blockers_passed").as_bool());
  CHECK_EQ(g.manifest_of(j, "base").get("status").str(), std::string("passed"));
  CHECK_EQ(g.manifest_of(j, "desktop").get("status").str(), std::string("passed"));
  CHECK_EQ(g.manifest_of(j, "everything").get("status").str(), std::string("failed"));
  bool low = false;
  for (const auto& p : g.env.priorities) if (p.first.rfind("rbe-", 0) == 0 && p.second < 0) low = true;
  CHECK(low);                                                              // the background run is submitted at a lower priority
  for (const auto& p : g.env.priorities) if (p.first.rfind("rb-", 0) == 0) CHECK_EQ(p.second, 0);
  // a blocker failing is exit 1 whatever everything does
  g.env.log_fn = [&](const Worker&, const std::string& id) {
    std::string script;
    { std::lock_guard<std::mutex> l(g.env.mu); script = g.env.tasks.at(id).script; }
    return script.find("//pkgs/x11/hypr:hypr") != std::string::npos || script.find("//pkgs/misc/extra:extra") != std::string::npos ? std::string("ERROR: /w/BUILD.bazel: //pkgs/x11/hypr:hypr failed\n") : std::string("INFO: ok");
  };
  CHECK_EQ(g.go("release", "--report " + rep), 1);
  CHECK(!g.report(rep).get("release_blockers_passed").as_bool());
  // --no-background-everything leaves everything out; --gate promotes it
  size_t before = g.env.submitted.size();
  g.env.log_fn = nullptr;
  CHECK_EQ(g.go("release", "--no-background-everything"), 0);
  for (size_t i = before; i < g.env.submitted.size(); i++) CHECK(g.env.submitted[i].second.rfind("rbe-", 0) != 0);
  g.env.log_fn = [&](const Worker&, const std::string&) { return std::string("ERROR: //pkgs/misc/extra:extra failed\n"); };
  CHECK_EQ(g.go("ports", "--gate everything=blocking"), 1);
}

TEST(ctrl_c_cancels_every_submitted_task_and_reports_what_was_left) {
  Rig g;
  g.env.state_fn = [&](const Worker&, const std::string&) {
    TaskInfo t; t.answered = true; t.state = "running";
    farmd::drv::g_interrupted = 1;                                             // the user presses Ctrl-C while the chunks run
    return t;
  };
  std::string rep = g.td.path + "/r.json";
  CHECK_EQ(g.go("world", "--chunk 1 --report " + rep), 130);
  CHECK(!g.env.cancelled.empty());
  Json j = g.report(rep);
  CHECK(j.get("interrupted").as_bool());
  CHECK(g.manifest_of(j, "base").get("abis").get("amd64").get("pending").arr().size() > 0);
  farmd::drv::g_interrupted = 0;
}

TEST(progress_is_one_line_per_manifest_and_abi_for_all_manifests_of_the_run) {
  Rig g({"amd64", "aarch64"});
  CHECK_EQ(g.go("release", ""), 0);
  std::map<std::string, int> seen;
  for (const auto& m : g.env.messages)
    for (const char* name : {"base", "desktop", "everything"})
      for (const char* abi : {"[amd64]", "[aarch64]"})
        if (m.rfind(name, 0) == 0 && m.find(abi) != std::string::npos && m.find("labels") != std::string::npos) seen[std::string(name) + abi]++;
  CHECK_EQ(seen.size(), size_t(6));                          // base, desktop and everything, each on both ABIs: not only the last manifest
}

TEST(the_release_cleans_the_workers_before_and_after_and_reports_what_was_freed_per_worker) {
  Rig g;
  int rm = 0;
  g.env.farmd_fn = [&](const Worker&, const std::string&, const std::string& path, const std::string&) {
    FarmdReply r; r.answered = true; r.status = 200; r.body = path.find("/v1/tasks") == 0 ? "{\"tasks\":[]}" : "{}"; return r;
  };
  g.env.rsh_fn = [&](const Worker&, const std::string& s, const std::string*) {
    ExecResult r; r.rc = 0;
    if (s.find("NOW $(date") != std::string::npos) r.out = "NOW 1800000000\nDF /dev/x 2000000 1000000 1000000 50% /\nENT\trb1\t1799990000\t1000\nENT\trb2\t1799990100\t1000\nENT\trb3\t1799990200\t1000\n";
    else if (s.find("rm -rf --") != std::string::npos) rm++;
    else if (s.find("df -Pk") != std::string::npos) r.out = "DF /dev/x 2000000 900000 1100000 45% /\n";
    return r;
  };
  std::string rep = g.td.path + "/r.json";
  std::vector<std::string> v = {"--config", g.farm, "--no-sync", "--poll", "0", "--progress-interval", "0", "--no-progress", "--label", "rb", "--report", rep};
  CHECK_EQ(rel::command(g.env, "world", v), 0);
  CHECK(rm >= 1);                                           // output bases older than the limit were removed before and after
  bool before = false, after = false;
  for (const auto& m : g.env.messages) { if (m.rfind("gc before", 0) == 0) before = true; if (m.rfind("gc after", 0) == 0) after = true; }
  CHECK(before && after);
  Json j = g.report(rep);
  CHECK(j.get("freed_kb").get("w1").as_int() > 0);          // per worker, in the report (and printed in the summary)
  CHECK_EQ(j.get("gc").arr().size(), size_t(2));
  rm = 0;
  v.push_back("--no-gc");
  CHECK_EQ(rel::command(g.env, "world", v), 0);
  CHECK_EQ(rm, 0);                                          // --no-gc leaves the disks alone
}

TEST(a_run_only_touches_the_workers_of_the_abis_it_builds) {
  Rig g({"amd64", "aarch64"});                               // w1 is amd64, w2 is aarch64
  std::set<std::string> touched;
  g.env.farmd_fn = [&](const Worker&, const std::string&, const std::string& path, const std::string&) {
    FarmdReply r; r.answered = true; r.status = 200; r.body = path.find("/v1/tasks") == 0 ? "{\"tasks\":[]}" : "{}"; return r;
  };
  g.env.rsh_fn = [&](const Worker& w, const std::string&, const std::string*) { touched.insert(w.name); ExecResult r; r.rc = 0; return r; };
  std::string rep = g.td.path + "/r.json";
  std::vector<std::string> v = {"--config", g.farm, "--abis", "amd64", "--poll", "0", "--progress-interval", "0", "--no-progress", "--no-graph", "--label", "rb", "--report", rep};
  CHECK_EQ(rel::command(g.env, "world", v), 0);
  CHECK(touched.count("w1") == 1);                           // the amd64 worker was cleaned, given the tree and used
  CHECK(touched.count("w2") == 0);                           // the aarch64 worker was not touched at all: no gc, no sync
  bool said = false;
  for (const auto& m : g.env.messages) if (m.rfind("w2: not part of this run", 0) == 0) said = true;
  CHECK(said);
  touched.clear();
  std::vector<std::string> all = {"--config", g.farm, "--poll", "0", "--progress-interval", "0", "--no-progress", "--no-graph", "--label", "rb", "--report", g.td.path + "/r2.json"};
  CHECK_EQ(rel::command(g.env, "world", all), 0);
  CHECK(touched.count("w1") == 1 && touched.count("w2") == 1);   // no --abis: every ABI of the farm, as before
}

TEST(a_failing_gc_never_keeps_a_worker_out_of_the_run) {
  Rig g;
  g.env.rsh_fn = [&](const Worker&, const std::string& s, const std::string*) {
    ExecResult r; r.rc = 0;
    if (s.find("NOW $(date") != std::string::npos) { r.rc = 1; r.err = "du: fs15/geom_stripe: No such file or directory"; }   // a du racing with an rm: no usable listing at all
    else if (s.find("rm -rf --") != std::string::npos) { r.rc = 1; r.err = "rm: Permission denied"; }
    return r;
  };
  std::string rep = g.td.path + "/r.json";
  std::vector<std::string> v = {"--config", g.farm, "--no-sync", "--poll", "0", "--progress-interval", "0", "--no-progress", "--no-graph", "--label", "rb", "--report", rep};
  CHECK_EQ(rel::command(g.env, "world", v), 0);             // the gc warned; the build ran on the worker
  CHECK(!g.env.submitted.empty() && g.env.submitted[0].first == "w1");
  CHECK(g.report(rep).get("farm").get("excluded").obj().empty());
}

// ---- the dependency graph --------------------------------------------------------------------------------------------------------------------
namespace {
// A worker that answers `bazel query` with a fixed graph: libc and curl are leaves outside the manifests; ls and amd use libc, git uses curl, git_nix packs git.
struct GraphRig : Rig {
  std::vector<std::pair<std::string, std::string>> edges = {{"//pkgs/devel/git:git", "//pkgs/devel/curl:curl"}, {"//pkgs/devel/git:git_nix", "//pkgs/devel/git:git"},
                                                           {"//pkgs/boot/amd:amd", "//pkgs/libc/libc:libc"}, {"//pkgs/core/ls:ls", "//pkgs/libc/libc:libc"}};
  int queries = 0;
  std::string query_on, query_in, query_error;   // where the query ran, its labels, and what to say on stderr instead of answering
  GraphRig(std::initializer_list<const char*> abis = {"amd64"}) : Rig(abis) {
    base_flags = "";
    static int n = 0;
    setenv("FARMCTL_CACHE_DIR", (td.path + "/cache" + std::to_string(++n)).c_str(), 1);
    env.rsh_fn = [this](const Worker& w, const std::string& s, const std::string* in) {
      ExecResult r; r.rc = 0;
      if (s.find("===RULES===") != std::string::npos) {
        std::lock_guard<std::mutex> l(env.mu);
        queries++;
        query_on = w.name;
        query_in = in ? *in : "";
        if (!query_error.empty()) { r.out = "===RULES===\n===GRAPH===\n===END===\n===ERR===\n" + query_error; return r; }
        std::string rules;
        if (in) for (char ch : *in) if (ch != '"') rules += ch;   // the labels come quoted
        rules += "//pkgs/devel/curl:curl\n//pkgs/libc/libc:libc\n";
        std::string dot;
        for (const auto& e : edges) dot += "  \"" + e.first + "\" -> \"" + e.second + "\"\n";
        r.out = "===RULES===\n" + rules + "===GRAPH===\ndigraph mygraph {\n" + dot + "}\n===END===\n";
      }
      return r;
    };
  }
  std::vector<std::string> labels_of(const std::string& script) {   // the labels a chunk's script builds
    std::vector<std::string> out;
    std::stringstream ss(script.substr(script.find(" build ")));
    std::string w;
    while (ss >> w) if (w.rfind("//", 0) == 0) { while (!w.empty() && w.back() == ';') w.pop_back(); out.push_back(w); }
    return out;
  }
  // The labels of every chunk in submission order.
  std::vector<std::vector<std::string>> chunks() {
    std::vector<std::vector<std::string>> out;
    for (int i = 1; i <= env.n; i++) { auto it = env.tasks.find("t" + std::to_string(i)); if (it != env.tasks.end()) out.push_back(labels_of(it->second.script)); }
    return out;
  }
  size_t times_built(const std::string& label) { size_t n = 0; for (const auto& c : chunks()) n += std::count(c.begin(), c.end(), label); return n; }
};
}  // namespace

TEST(the_graph_is_built_leaves_first_each_node_exactly_once) {
  GraphRig g;
  std::string rep = g.td.path + "/r.json";
  CHECK_EQ(g.go("world", "--report " + rep), 0);
  CHECK_EQ(g.queries, 1);                                          // one query for the ABI
  auto ch = g.chunks();
  auto round_of = [&](const std::string& l) { for (size_t i = 0; i < ch.size(); i++) if (std::count(ch[i].begin(), ch[i].end(), l)) return static_cast<int>(i); return -1; };
  for (const char* l : {"//pkgs/devel/curl:curl", "//pkgs/libc/libc:libc", "//pkgs/devel/git:git", "//pkgs/devel/git:git_nix", "//pkgs/core/ls:ls", "//pkgs/boot/amd:amd"})
    CHECK_MSG(g.times_built(l) == 1, l);                           // built once, not once per chunk
  CHECK(round_of("//pkgs/devel/curl:curl") < round_of("//pkgs/devel/git:git"));
  CHECK(round_of("//pkgs/devel/git:git") < round_of("//pkgs/devel/git:git_nix"));
  CHECK(round_of("//pkgs/libc/libc:libc") < round_of("//pkgs/core/ls:ls"));
  Json j = g.report(rep);
  CHECK_EQ(g.manifest_of(j, "base").get("abis").get("amd64").get("built").as_int(), 4);
  size_t chunks_after_first = g.env.submitted.size();
  CHECK_EQ(g.go("world", "--report " + rep), 0);                   // the second run reads the graph from the cache: no second query
  CHECK_EQ(g.queries, 1);
  CHECK(g.env.submitted.size() > chunks_after_first);
}

TEST(a_failed_leaf_blocks_what_is_above_it_is_reported_once_with_its_dependents_and_resume_rebuilds_only_those) {
  GraphRig g;
  g.env.log_fn = [&](const Worker&, const std::string& id) {
    std::string script;
    { std::lock_guard<std::mutex> l(g.env.mu); script = g.env.tasks.at(id).script; }
    return script.find("//pkgs/devel/curl:curl") != std::string::npos ? std::string("ERROR: /w/pkgs/devel/curl/BUILD.bazel:1:1: Building //pkgs/devel/curl:curl failed\n") : std::string("INFO: ok");
  };
  std::string rep = g.td.path + "/r.json";
  CHECK_EQ(g.go("world", "--report " + rep), 1);
  CHECK_EQ(g.times_built("//pkgs/devel/git:git"), size_t(0));      // never started: its dependency failed
  CHECK_EQ(g.times_built("//pkgs/devel/git:git_nix"), size_t(0));
  Json j = g.report(rep);
  const Json& e = g.manifest_of(j, "base").get("abis").get("amd64");
  CHECK_EQ(e.get("failed").arr().size(), size_t(1));               // one root cause, not three failures
  CHECK_EQ(e.get("failed").arr()[0].get("label").str(), std::string("//pkgs/devel/curl:curl"));
  CHECK_EQ(e.get("failed").arr()[0].get("blocks").as_int(), 2);
  CHECK(!e.get("failed").arr()[0].get("blocked_examples").arr().empty());
  CHECK_EQ(e.get("blocked").arr().size(), size_t(2));
  CHECK_EQ(e.get("blocked").arr()[0].get("by").str(), std::string("//pkgs/devel/curl:curl"));
  CHECK_EQ(e.get("built").as_int(), 2);                            // ls and amd do not depend on curl
  // resume: the failed root and its blocked dependents only
  g.env.log_fn = nullptr;
  size_t before = g.env.n;
  CHECK_EQ(g.go("world", "--resume " + rep), 0);
  for (int i = static_cast<int>(before) + 1; i <= g.env.n; i++) {
    auto l = g.labels_of(g.env.tasks.at("t" + std::to_string(i)).script);
    CHECK(std::find(l.begin(), l.end(), "//pkgs/core/ls:ls") == l.end());
  }
  CHECK_EQ(g.times_built("//pkgs/devel/git:git_nix"), size_t(1));
}

TEST(a_run_writes_a_ledger_as_it_goes_and_a_restart_from_the_ledger_alone_does_not_rebuild_what_is_built) {
  GraphRig g;
  g.env.log_fn = [&](const Worker&, const std::string& id) {
    std::string script;
    { std::lock_guard<std::mutex> l(g.env.mu); script = g.env.tasks.at(id).script; }
    return script.find("//pkgs/devel/curl:curl") != std::string::npos ? std::string("ERROR: /w/pkgs/devel/curl/BUILD.bazel:1:1: Building //pkgs/devel/curl:curl failed\n") : std::string("INFO: ok");
  };
  std::string rep = g.td.path + "/r.json", led = g.td.path + "/r.ledger.jsonl";
  CHECK_EQ(g.go("world", "--report " + rep), 1);
  rel::LedgerState st;
  std::string err;
  CHECK(rel::replay_ledger(led, &st, &err));
  CHECK_EQ(st.runs, size_t(1));
  CHECK(st.ended);
  auto built = st.built_for(st.commit, "amd64");
  CHECK((built == std::set<std::string>{"//pkgs/core/ls:ls", "//pkgs/boot/amd:amd", "//pkgs/libc/libc:libc"}));   // the nodes that built; the failed root and what it blocks are not
  { std::ifstream f(led); std::stringstream ss; ss << f.rdbuf();
    CHECK(ss.str().find("\"ev\":\"node_failed\"") != std::string::npos);
    CHECK(ss.str().find("\"ev\":\"node_blocked\"") != std::string::npos);
    CHECK(ss.str().find("\"ev\":\"run_start\"") != std::string::npos);
    CHECK(ss.str().find("\"worker\":\"w1\"") != std::string::npos); }
  // the driver was killed: only the ledger is left
  std::remove(rep.c_str());
  g.env.log_fn = nullptr;
  size_t before = g.env.n;
  CHECK_EQ(g.go("world", "--resume " + led), 0);
  for (int i = static_cast<int>(before) + 1; i <= g.env.n; i++) {
    auto l = g.labels_of(g.env.tasks.at("t" + std::to_string(i)).script);
    CHECK(std::find(l.begin(), l.end(), "//pkgs/core/ls:ls") == l.end());
    CHECK(std::find(l.begin(), l.end(), "//pkgs/boot/amd:amd") == l.end());
  }
  CHECK_EQ(g.times_built("//pkgs/devel/git:git_nix"), size_t(1));
  CHECK_EQ(g.times_built("//pkgs/core/ls:ls"), size_t(1));          // once, in the first run
  rel::LedgerState st2;
  CHECK(rel::replay_ledger(led, &st2, &err));                       // the same ledger, appended to
  CHECK_EQ(st2.runs, size_t(2));
  CHECK_EQ(st2.built_for(st2.commit, "amd64").size(), size_t(6));
  Json j = g.report(rep);                                           // the report is rewritten, and counts what the ledger had built
  CHECK_EQ(g.manifest_of(j, "base").get("abis").get("amd64").get("built").as_int(), 4);
  CHECK(j.get("complete").as_bool());
}

TEST(a_ledger_of_another_commit_is_not_taken_as_built) {
  GraphRig g;
  std::string rep = g.td.path + "/r.json", led = g.td.path + "/r.ledger.jsonl";
  CHECK_EQ(g.go("world", "--report " + rep), 0);
  rel::LedgerState st;
  std::string err;
  CHECK(rel::replay_ledger(led, &st, &err));
  CHECK_EQ(st.built_for(st.commit, "amd64").size(), size_t(6));
  // rewrite the ledger as another commit's
  { std::ifstream f(led); std::stringstream ss; ss << f.rdbuf(); std::string t = ss.str(); size_t at;
    while ((at = t.find(st.commit)) != std::string::npos) t.replace(at, st.commit.size(), std::string(st.commit.size(), '0'));
    std::ofstream o(led); o << t; }
  size_t before = g.env.n;
  CHECK_EQ(g.go("world", "--resume " + led + " --commit HEAD"), 0);
  CHECK_EQ(g.times_built("//pkgs/core/ls:ls"), size_t(2));          // scheduled again (the remote cache answers for it)
  CHECK(g.env.n > static_cast<int>(before));
}

// Regression (gate run of 2026-12-31): 4091 of 4092 targets were built, and every resume walked some 2,500 dependency nodes again, over an hour, because
// only the manifests' targets were taken from the ledger.
TEST(a_resumed_graph_build_does_not_walk_the_dependencies_the_ledger_has_built) {
  GraphRig g;
  g.env.log_fn = [&](const Worker&, const std::string& id) {
    std::string script;
    { std::lock_guard<std::mutex> l(g.env.mu); script = g.env.tasks.at(id).script; }
    return script.find("//pkgs/devel/git:git_nix") != std::string::npos ? std::string("ERROR: /w/pkgs/devel/git/BUILD.bazel:1:1: Building //pkgs/devel/git:git_nix failed\n") : std::string("INFO: ok");
  };
  std::string rep = g.td.path + "/r.json", led = g.td.path + "/r.ledger.jsonl";
  CHECK_EQ(g.go("world", "--report " + rep), 1);
  g.env.log_fn = nullptr;
  size_t before = g.env.n;
  CHECK_EQ(g.go("world", "--resume " + led), 0);
  CHECK_EQ(g.env.n, static_cast<int>(before) + 1);                 // one chunk: the failed node
  CHECK((g.labels_of(g.env.tasks.at("t" + std::to_string(g.env.n)).script) == std::vector<std::string>{"//pkgs/devel/git:git_nix"}));
  for (const char* l : {"//pkgs/devel/curl:curl", "//pkgs/libc/libc:libc"}) CHECK_MSG(g.times_built(l) == 1, l);   // dependencies outside the manifests
  std::ifstream f(led); std::string line; size_t curl = 0;        // and they are not recorded a second time
  while (std::getline(f, line)) if (line.find("node_built") != std::string::npos && line.find("//pkgs/devel/curl:curl\"") != std::string::npos) curl++;
  CHECK_EQ(curl, size_t(1));
}

TEST(a_resume_with_another_remote_cache_takes_nothing_as_built) {
  GraphRig g;
  std::string rep = g.td.path + "/r.json", led = g.td.path + "/r.ledger.jsonl";
  auto cache = [&](const std::string& url) {
    std::ifstream in(g.farm); std::stringstream s; s << in.rdbuf(); std::string t = s.str();
    const size_t at = t.find("\"cache_url\"");
    if (at != std::string::npos) t.erase(1, t.find("\"workers\"") - 1);
    t.insert(1, "\"cache_url\":\"" + url + "\",");
    std::ofstream(g.farm) << t;
  };
  cache("http://one:9200");
  CHECK_EQ(g.go("world", "--report " + rep), 0);
  size_t before = g.env.n;
  CHECK_EQ(g.go("world", "--resume " + led), 0);
  CHECK_EQ(g.env.n, static_cast<int>(before));                     // the same cache: nothing left to do
  cache("http://two:9200");
  CHECK_EQ(g.go("world", "--resume " + led), 0);
  CHECK_EQ(g.times_built("//pkgs/libc/libc:libc"), size_t(2));
}

TEST(a_dependency_cycle_is_refused_before_anything_is_built) {
  GraphRig g;
  g.edges.push_back({"//pkgs/devel/curl:curl", "//pkgs/devel/git:git"});   // git -> curl -> git
  CHECK_EQ(g.go("world", ""), 1);
  CHECK(g.env.submitted.empty());
}

TEST(two_manifests_share_their_nodes_which_are_built_once_blocking_work_first_and_advisory_work_queued_behind) {
  GraphRig g;
  CHECK_EQ(g.go("release", ""), 0);
  for (const char* l : {"//pkgs/devel/curl:curl", "//pkgs/libc/libc:libc", "//pkgs/devel/git:git", "//pkgs/x11/hypr:hypr", "//pkgs/misc/extra:extra"}) CHECK_MSG(g.times_built(l) == 1, l);
  bool advisory_low = false, blocking_normal = false;
  for (const auto& p : g.env.priorities) { if (p.second < 0) advisory_low = true; else blocking_normal = true; }
  CHECK(advisory_low && blocking_normal);                          // everything's own nodes at a lower priority than the blockers'
  // an advisory node is never started while a blocking one is ready: hypr (blocking) is submitted before extra (advisory)
  size_t hypr = 99, extra = 99, i = 0;
  for (const auto& c : g.chunks()) { for (const auto& l : c) { if (l == "//pkgs/x11/hypr:hypr") hypr = std::min(hypr, i); if (l == "//pkgs/misc/extra:extra") extra = std::min(extra, i); } i++; }
  CHECK(hypr <= extra);
}

TEST(progress_says_how_much_of_the_possible_parallelism_is_used) {
  GraphRig g;
  CHECK_EQ(g.go("world", ""), 0);
  bool saw_ready_line = false, saw_parallelism = false;
  for (const auto& m : g.env.messages) {
    if (m.rfind("base", 0) == 0 && m.find("ready") != std::string::npos && m.find("blocked") != std::string::npos && m.find("built") != std::string::npos) saw_ready_line = true;
    if (m.rfind("parallelism [amd64]", 0) == 0 && m.find("ready nodes for") != std::string::npos && m.find("cores busy") != std::string::npos) saw_parallelism = true;
  }
  CHECK(saw_ready_line && saw_parallelism);
}

TEST(the_query_quotes_its_labels_runs_once_for_all_abis_on_the_worker_with_the_most_memory_and_says_why_it_failed) {
  GraphRig g({"amd64", "aarch64"});
  { std::ofstream(g.farm) << "{\"workers\":[{\"name\":\"w1\",\"abi\":\"amd64\",\"mem_gib\":8,\"farmd\":\"http://x/w1\",\"ssh\":[\"ssh\",\"w\"]},"
                                  "{\"name\":\"w2\",\"abi\":\"aarch64\",\"mem_gib\":32,\"farmd\":\"http://x/w2\",\"ssh\":[\"ssh\",\"w\"]}]}"; }
  g.edges.push_back({"//pkgs/libc/libcxx:c++", "//pkgs/libc/libc:libc"});
  CHECK_EQ(g.go("world", ""), 0);
  CHECK_EQ(g.queries, 1);                                          // one query for both ABIs
  CHECK_EQ(g.query_on, std::string("w2"));                         // on the worker with the most memory, whatever its ABI
  CHECK(g.query_in.find("\"//pkgs/core/ls:ls\"\n") != std::string::npos);   // labels are quoted: a + is an operator in a query
  bool graph_line = false;
  for (const auto& m : g.env.messages) if (m.rfind("graph: ", 0) == 0 && m.find("nodes") != std::string::npos && m.find("edges") != std::string::npos) graph_line = true;
  CHECK(graph_line);
  bool both = false, a = false, r = false;
  for (const auto& m : g.env.messages) { if (m.rfind("graph [amd64]", 0) == 0) a = true; if (m.rfind("graph [aarch64]", 0) == 0) r = true; }
  both = a && r;
  CHECK(both);                                                     // a graph line for every ABI
  GraphRig f;
  f.query_error = "ERROR: syntax error at '+': //pkgs/x:libc++";
  CHECK_EQ(f.go("world", ""), 0);                                  // falls back to the flat list...
  bool said = false;
  for (const auto& m : f.env.messages) if (m.find("syntax error at '+'") != std::string::npos && m.find("flat list") != std::string::npos) said = true;
  CHECK(said);                                                     // ...and says why, with bazel's own words
}

TEST(a_graph_file_replaces_the_query_and_list_graph_builds_nothing) {
  GraphRig g;
  { std::ofstream f(g.td.path + "/g.tsv");
    f << "//pkgs/devel/git:git\t//pkgs/devel/curl:curl\n//pkgs/devel/curl:curl\n//pkgs/devel/git:git_nix\t//pkgs/devel/git:git\n//pkgs/boot/amd:amd\n//pkgs/core/ls:ls\n"; }
  CHECK_EQ(g.go("world", "--graph-from " + g.td.path + "/g.tsv"), 0);
  CHECK_EQ(g.queries, 0);
  CHECK_EQ(g.times_built("//pkgs/devel/curl:curl"), size_t(1));
  size_t before = g.env.submitted.size();
  CHECK_EQ(g.go("world", "--list-graph --graph-from " + g.td.path + "/g.tsv"), 0);
  CHECK_EQ(g.env.submitted.size(), before);                        // nothing built
  GraphRig f;
  f.query_error = "ERROR: boom";
  CHECK_EQ(f.go("world", "--list-graph"), 1);                      // a failed query is an error in the dry mode, never a build
  CHECK(f.env.submitted.empty());
}

TEST(a_failing_query_falls_back_to_the_flat_list) {
  Rig g;                                                           // the fake worker answers the query with nothing
  std::string rep = g.td.path + "/r.json";
  setenv("FARMCTL_CACHE_DIR", (g.td.path + "/cachex").c_str(), 1);
  std::vector<std::string> v = {"--config", g.farm, "--no-sync", "--poll", "0", "--progress-interval", "0", "--no-progress", "--no-gc", "--label", "rb", "--report", rep};
  CHECK_EQ(rel::command(g.env, "world", v), 0);
  bool said = false;
  for (const auto& m : g.env.messages) if (m.find("building the flat list") != std::string::npos) said = true;
  CHECK(said);
}

TEST(a_targets_file_replaces_the_manifests) {
  Rig g;
  { std::ofstream(g.td.path + "/t.txt") << "//pkgs/a:a\n# comment\n//pkgs/b:b\n"; }
  CHECK_EQ(g.go("world", "--targets " + g.td.path + "/t.txt"), 0);
  CHECK_EQ(g.env.tasks.size(), size_t(1));
  CHECK(g.env.tasks.begin()->second.script.find("//pkgs/a:a //pkgs/b:b") != std::string::npos);
}

TEST(failed_labels_and_the_cache_hit_rate_are_read_from_logs_and_metrics) {
  auto l = rel::failed_labels("INFO: x //pkgs/ok:ok\nERROR: /w/pkgs/a/BUILD.bazel:3:1: Building upstream package a (make) failed: (Exit 2): //pkgs/a:a\n//pkgs/t:t FAILED in 1s\n");
  CHECK((l == std::vector<std::string>{"//pkgs/a:a", "//pkgs/t:t"}));
  std::string before = "bazel_remote_incoming_requests_total{method=\"GET\",kind=\"CAS\",status=\"OK\"} 10\nbazel_remote_incoming_requests_total{method=\"GET\",kind=\"CAS\",status=\"NotFound\"} 10\n";
  std::string after = "bazel_remote_incoming_requests_total{method=\"GET\",kind=\"CAS\",status=\"OK\"} 40\nbazel_remote_incoming_requests_total{method=\"GET\",kind=\"CAS\",status=\"NotFound\"} 20\n";
  CHECK(std::abs(rel::cache_hit_rate(before, after) - 0.75) < 1e-9);
  CHECK(rel::cache_hit_rate("", "") < 0);
}

TEST(detach_forwards_all_boolean_flags_without_bogus_values) {
  Rig g;
  CHECK_EQ(g.go("world", "--detach --abi-graph --no-progress --pool --allow-dirty --fail-fast --keep-going --json --list --no-background-everything --verbose --json-events --chunk 4 --retries 2"), 0);
  CHECK_EQ(g.env.tasks.size(), size_t(1));
  const std::string& script = g.env.tasks.begin()->second.script;
  // Every boolean flag must be forwarded bare (never "--flag '1'" or "--flag 1").
  for (const char* flag : {"no-graph", "abi-graph", "no-gc", "no-progress", "pool", "allow-dirty", "fail-fast", "keep-going", "json", "list", "no-sync", "no-background-everything", "verbose", "json-events"}) {
    std::string bare = std::string(" --") + flag;
    CHECK(script.find(bare) != std::string::npos);
    CHECK(script.find(bare + " 1") == std::string::npos);
    CHECK(script.find(bare + " '1'") == std::string::npos);
  }
  // Value flags keep their values, and --detach itself is not forwarded.
  CHECK(script.find(" --chunk 4") != std::string::npos || script.find(" --chunk '4'") != std::string::npos);
  CHECK(script.find(" --retries 2") != std::string::npos || script.find(" --retries '2'") != std::string::npos);
  CHECK(script.find(" --detach") == std::string::npos);
}

TEST_MAIN()
