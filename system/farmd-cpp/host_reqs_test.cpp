// SPDX-License-Identifier: BSD-2-Clause
// Host requirements of a job: what the graph declares, what a worker does about it (with a fake package manager: nothing is installed) and where the
// dispatcher puts a job a worker refused.
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <thread>

#include "farm_fake_env.hpp"
#include "host_reqs.hpp"
#include "package_gate.hpp"

using namespace farmd;
using namespace farmd::drv;
using namespace tu;

namespace {
// A package manager: what is installed, what can be, and every command run.
struct FakePkg {
  std::mutex mu;
  std::set<std::string> installed, available;
  std::string plan_out;
  std::vector<std::string> calls;
  ExecResult run(const std::vector<std::string>& a) {
    std::lock_guard<std::mutex> l(mu);
    std::string line;
    for (const auto& s : a) line += (line.empty() ? "" : " ") + s;
    calls.push_back(line);
    ExecResult r;
    r.rc = 0;
    if (a[0] == "check") r.rc = installed.count(a[1]) ? 0 : 1;
    if (a[0] == "plan") r.out = plan_out;
    if (a[0] == "install")
      for (size_t i = 1; i < a.size(); i++) {
        if (available.count(a[i])) installed.insert(a[i]);
        else { r.rc = 1; r.err = "pkg: No packages available to install matching '" + a[i] + "'\n"; }
      }
    return r;
  }
  bool ran(const std::string& what) {
    std::lock_guard<std::mutex> l(mu);
    for (const auto& c : calls) if (c.rfind(what, 0) == 0) return true;
    return false;
  }
};

PackageConfig fake_config() {
  PackageConfig c;
  c.check = {"check"}; c.plan = {"plan"}; c.install = {"install"};
  return c;
}

PackageGate::Out decide(PackageGate& g, const std::vector<std::string>& want, std::string* why) {
  for (int i = 0; i < 2000; i++) {
    PackageGate::Out o = g.check(want, why);
    if (o != PackageGate::Out::Defer) return o;
    std::this_thread::sleep_for(std::chrono::milliseconds(2));
  }
  return PackageGate::Out::Defer;
}

PackageGate::Hooks hooks_of(FakePkg& f, std::atomic<double>* now = nullptr) {
  PackageGate::Hooks h;
  h.exec = [&f](const std::vector<std::string>& a, int) { return f.run(a); };
  if (now) h.clock = [now] { return now->load(); };
  return h;
}
}  // namespace

TEST(gate_installs_what_is_missing_and_only_that) {
  FakePkg f;
  f.installed = {"git"};
  f.available = {"rust", "llvm22"};
  PackageGate g(fake_config(), hooks_of(f));
  std::string why;
  CHECK(decide(g, {"rust", "git", "llvm22"}, &why) == PackageGate::Out::Start);
  CHECK(f.ran("install llvm22 rust"));
  CHECK(!f.ran("install git"));
}

TEST(gate_refuses_what_cannot_be_installed_and_tries_again_later) {
  FakePkg f;
  std::atomic<double> now{0};
  PackageGate g(fake_config(), hooks_of(f, &now));
  std::string why;
  CHECK(decide(g, {"libpci"}, &why) == PackageGate::Out::Refuse);
  CHECK(why.find("cannot install host packages libpci") != std::string::npos);
  f.available = {"libpci"};
  CHECK(g.check({"libpci"}, &why) == PackageGate::Out::Refuse);   // remembered
  now = 10000;
  CHECK(decide(g, {"libpci"}, &why) == PackageGate::Out::Start);
}

TEST(gate_never_removes_packages) {
  FakePkg f;
  f.available = {"node"};
  f.plan_out = "Installed packages to be REMOVED:\n\tnode24\n";
  PackageGate g(fake_config(), hooks_of(f));
  std::string why;
  CHECK(decide(g, {"node"}, &why) == PackageGate::Out::Refuse);
  CHECK(!f.ran("install"));
}

TEST(gate_without_a_package_manager_refuses) {
  FakePkg f;
  PackageGate g(PackageConfig(), hooks_of(f));
  std::string why;
  CHECK(g.check({}, &why) == PackageGate::Out::Start);
  CHECK(decide(g, {"rust"}, &why) == PackageGate::Out::Refuse);
  CHECK(why.find("rust") != std::string::npos);
}

TEST(package_names_are_not_options) {
  CHECK(valid_package_name("py312-Jinja2"));
  CHECK(!valid_package_name("-y"));
  CHECK(!valid_package_name("a b"));
  CHECK(!valid_package_name(""));
}

TEST(requirements_follow_the_declarations_of_the_closure) {
  const char* xml =
      "<query version=\"2\">\n"
      "    <rule class=\"upstream_build\" location=\"/t/pkgs/www/chromium/BUILD.bazel:1\" name=\"//pkgs/www/chromium:chromium\">\n"
      "        <string name=\"name\" value=\"chromium\"/>\n"
      "        <list name=\"host_packages\">\n"
      "            <string value=\"rust\"/>\n"
      "        </list>\n"
      "        <list name=\"rdeps\">\n"
      "            <string value=\"not-a-host-package\"/>\n"
      "        </list>\n"
      "    </rule>\n"
      "</query>\n";
  auto d = parse_declarations(xml);
  CHECK_EQ(d.size(), 1u);
  CHECK(d["//pkgs/www/chromium:chromium"] == std::set<std::string>{"rust"});

  FarmConfig c = make_config({{"a1", "amd64"}});
  Profile p = make_profile();
  p.host_packages = {"git"};
  char tmp[] = "/tmp/hostreq.XXXXXX";
  CHECK(mkdtemp(tmp) != nullptr);
  setenv("FARMCTL_CACHE_DIR", tmp, 1);
  FakeEnv env;
  int queries = 0;
  env.rsh_fn = [&](const Worker&, const std::string& script, const std::string* in) {
    ExecResult r;
    r.rc = 0;
    if (script.find("===HOSTREQ===") == std::string::npos) return r;
    queries++;
    if (in->rfind("attr(", 0) == 0) r.out = std::string("===HOSTREQ===\n") + xml + "===RC 0===\n";
    else r.out = "===HOSTREQ===\n//pkgs/www/chromium:chromium\n//profiles:desktop\n===RC 0===\n";
    return r;
  };
  HostRequirements reqs;
  std::string err;
  CHECK(acquire_host_requirements(env, c, p, "abc", {"//profiles:desktop", "//bin/ls"}, &reqs, &err));
  CHECK(reqs.of({"//profiles:desktop"}) == (std::vector<std::string>{"git", "rust"}));
  CHECK(reqs.of({"//bin/ls:ls"}) == std::vector<std::string>{"git"});
  CHECK_EQ(queries, 2);
  HostRequirements again;
  CHECK(acquire_host_requirements(env, c, p, "abc", {"//profiles:desktop", "//bin/ls"}, &again, &err));
  CHECK_EQ(queries, 2);   // cached
  CHECK(again.of({"//pkgs/www/chromium"}) == (std::vector<std::string>{"git", "rust"}));

  env.rsh_fn = [](const Worker&, const std::string&, const std::string*) { ExecResult r; r.rc = 7; return r; };
  CHECK(!acquire_host_requirements(env, c, p, "def", {"//bin/ls"}, &reqs, &err));   // a query that fails is an error, not "no requirements"
}

namespace {
// A farm whose listed workers refuse every task that carries requirements.
struct Refusing : FakeEnv {
  std::set<std::string> refusers;
  std::map<std::string, std::vector<std::string>> asked;   // task id -> packages
  Submitted submit_requiring(const Worker& w, const std::string& key, long long wall, const std::string& lk, const std::string& lv, const std::string& script, int prio,
                             const std::map<std::string, std::string>& labels, const std::vector<std::string>& packages) override {
    Submitted s = submit_labeled(w, key, wall, lk, lv, script, prio, labels);
    std::lock_guard<std::mutex> l(mu);
    asked[s.id] = packages;
    return s;
  }
  Refusing() {
    state_fn = [this](const Worker& w, const std::string& id) {
      TaskInfo t;
      t.answered = true;
      std::lock_guard<std::mutex> l(mu);
      bool no = refusers.count(w.name) && !asked[id].empty();
      t.state = no ? "cancelled" : "succeeded";
      t.error = no ? "refused: cannot install host packages rust" : "";
      return t;
    };
  }
};

fanout::RunResult build(Refusing& env, const FarmConfig& c, const std::vector<std::string>& targets) {
  fanout::Hooks h;
  h.disk_limit = 0;
  h.requirements = [](const std::vector<std::string>& t) {
    for (const auto& x : t) if (x == "//w:chromium") return std::vector<std::string>{"rust"};
    return std::vector<std::string>();
  };
  return fanout::run(env, c, make_profile(), "0123456789abcdef", targets, {"amd64"}, 10, 0, "fo", 1, 0, &h);
}
}  // namespace

TEST(a_refused_chunk_is_placed_elsewhere_and_is_no_build_failure) {
  Refusing env;
  env.refusers = {"a1"};
  env.room_fn["a1"] = [] { return 9; };   // the refusing worker is the one with the most room
  env.room_fn["a2"] = [] { return 1; };
  FarmConfig c = make_config({{"a1", "amd64"}, {"a2", "amd64"}});
  auto r = build(env, c, {"//w:chromium"});
  CHECK_EQ(r.chunks.size(), 1u);
  CHECK_EQ(r.chunks[0].state, std::string("built"));   // with no retries allowed: a refusal costs none
  CHECK_EQ(r.chunks[0].worker->name, std::string("a2"));
}

TEST(a_chunk_no_worker_accepts_loses_only_what_needs_the_package) {
  Refusing env;
  env.refusers = {"a1", "a2"};
  FarmConfig c = make_config({{"a1", "amd64"}, {"a2", "amd64"}});
  auto r = build(env, c, {"//w:chromium", "//bin:ls"});
  int built = 0, failed = 0;
  for (const auto& ck : r.chunks) {
    if (ck.state == "built") { built++; CHECK(ck.targets == std::vector<std::string>{"//bin:ls"}); }
    if (ck.state == "failed") { failed++; CHECK(ck.error.find("no worker can satisfy") != std::string::npos); }
  }
  CHECK_EQ(built, 1);
  CHECK_EQ(failed, 1);
}

TEST_MAIN()
