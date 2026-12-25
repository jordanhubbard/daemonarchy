// Tests of the package manager commands: repository configuration, search, plan, install, remove, upgrade, rollback, the pkg(8)
// shim, and the privileged helper's contract (identity, events, result), over the signed sets of testdata.
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <sstream>
#include <string>

#include "pkgcmd.h"

namespace fs = std::filesystem;
using namespace dnix;

static int failures = 0, checks = 0;
#define CHECK(cond)                                                       \
  do {                                                                    \
    checks++;                                                             \
    if (!(cond)) {                                                        \
      failures++;                                                         \
      fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond); \
    }                                                                     \
  } while (0)

static bool throws(const std::function<void()> &f, const std::string &needle = "") {
  try {
    f();
  } catch (const std::exception &e) {
    if (needle.empty() || std::string(e.what()).find(needle) != std::string::npos) return true;
    fprintf(stderr, "  threw '%s', wanted '%s'\n", e.what(), needle.c_str());
  }
  return false;
}
static std::string slurp(const std::string &p) {
  std::ifstream f(p, std::ios::binary);
  std::stringstream ss;
  ss << f.rdbuf();
  return ss.str();
}
static std::string trim(std::string s) {
  while (!s.empty() && (s.back() == '\n' || s.back() == '\r')) s.pop_back();
  return s;
}
static bool has(const std::string &hay, const std::string &needle) { return hay.find(needle) != std::string::npos; }
static bool exists(const std::string &p) {
  struct stat st;
  return lstat(p.c_str(), &st) == 0;
}

// Run f with stdout and stderr going to a file; returns what was written (to both).
static std::string capture(const std::function<void()> &f, int *rc_out = nullptr, int *rc = nullptr) {
  (void)rc_out; (void)rc;
  char name[] = "/tmp/pkg-test-cap-XXXXXX";
  int fd = mkstemp(name);
  fflush(stdout); fflush(stderr);
  int o = dup(1), e = dup(2);
  dup2(fd, 1); dup2(fd, 2);
  f();
  fflush(stdout); fflush(stderr);
  dup2(o, 1); dup2(e, 2);
  close(o); close(e); close(fd);
  std::string s = slurp(name);
  unlink(name);
  return s;
}

static int run_main(int (*fn)(int, char **), std::vector<std::string> args, std::string *out) {
  std::vector<char *> argv;
  for (auto &a : args) argv.push_back(const_cast<char *>(a.c_str()));
  argv.push_back(nullptr);
  int rc = 0;
  *out = capture([&] { rc = fn((int)args.size(), argv.data()); });
  return rc;
}

int main() {
  const char *srcdir = getenv("TEST_SRCDIR");
  std::string testdata = srcdir ? std::string(srcdir) + "/_main/pkgs/sysutils/daemonarchy-pkg/dnix/testdata" : "testdata";
  std::string dist_dir = testdata + "/dist", key = trim(slurp(testdata + "/KEY")), badkey = trim(slurp(testdata + "/BADKEY"));
  std::string S1 = trim(slurp(testdata + "/SET"));
  std::string t = (fs::temp_directory_path() / "dnix-pkg-XXXXXX").string();
  std::vector<char> buf(t.begin(), t.end());
  buf.push_back(0);
  if (!mkdtemp(buf.data())) abort();
  std::string tmp = buf.data(), root = tmp + "/root";
  fs::create_directories(root);

  // ---- the repository configuration
  {
    RepoConfig c = RepoConfig::load(root);                      // nothing yet: no sources, no keys
    CHECK(c.sources.empty() && c.keys.empty() && !c.allow_unsigned_dev);
    fs::create_directories(root + "/etc/nix");
    std::ofstream(root + "/etc/nix/nix.conf") << "# the installer's record\ntrusted-public-keys = " << key << " other:AAAA # why\nsubstituters = x\n";
    c = RepoConfig::load(root);
    CHECK(c.keys.size() == 2 && c.keys[0] == key && c.sources.empty());   // the installer's keys are the default
    c.sources = {"https://example.org/dist", "/mnt/dist"};
    c.keys = {key};
    c.cafile = "/etc/ssl/cert.pem";
    c.write(root);
    CHECK(slurp(root + "/etc/daemonarchy/repos.json") == c.text());
    RepoConfig d = RepoConfig::load(root);
    CHECK(d.sources == c.sources && d.keys == c.keys && d.cafile == c.cafile && !d.allow_unsigned_dev);
    CHECK(d.text() == c.text());
    if (geteuid() != 0) CHECK(throws([&] { RepoConfig::load(root, "", true); }, "owned by root"));   // a privileged reader wants root's file
    std::ofstream(tmp + "/bad.json") << "{\"format\":\"other\"}";
    CHECK(throws([&] { RepoConfig::load(root, tmp + "/bad.json"); }, "not a daemonarchy-repos/1"));
    std::ofstream(tmp + "/bad2.json") << "{\"format\":\"daemonarchy-repos/1\",\"sources\":[\"ftp://x\"]}";
    CHECK(throws([&] { RepoConfig::load(root, tmp + "/bad2.json"); }, "not a directory or an http(s) URL"));
    std::ofstream(tmp + "/disc.json") << "{\"format\":\"daemonarchy-repos/1\",\"sources\":[\"discover\",\"/x\"]}";
    RepoConfig e = RepoConfig::load(root, tmp + "/disc.json");
    CHECK(e.sources == std::vector<std::string>{"/x"} && e.notes.size() == 1);
    // the configuration this test uses from here on
    RepoConfig use;
    use.sources = {dist_dir};
    use.keys = {key};
    use.write(root);
  }

  // the system (the first set) goes in as the installer would
  {
    PackageOptions po;
    po.root = root;
    po.keys = Keys::parse({key});
    po.profile = "base";
    Sources s({dist_dir});
    CHECK(install_set(po, S1, s) == 1);
  }

  PkgOptions o;
  o.root = root;
  o.arch = "amd64";   // the test catalog is for amd64, whatever machine this runs on
  auto run = [&](const std::function<int(const PkgOptions &)> &f, PkgOptions opt, std::string *text) {
    FILE *f1 = tmpfile();
    opt.out = f1;
    opt.err = f1;
    int rc = f(opt);
    fflush(f1);
    rewind(f1);
    std::string s;
    char b[4096];
    size_t n;
    while ((n = fread(b, 1, sizeof b, f1)) > 0) s.append(b, n);
    fclose(f1);
    *text = s;
    return rc;
  };
  std::string text;

  // ---- read-only commands
  CHECK(run([](const PkgOptions &x) { return pkg_search(x, {"app"}); }, o, &text) == 0);
  CHECK(has(text, "app ") && has(text, "app-ui") && text.find("app ") < text.find("app-ui"));
  CHECK(run([](const PkgOptions &x) { return pkg_list(x); }, o, &text) == 0 && has(text, "clash") && has(text, "bootpkg"));
  PkgOptions j = o;
  j.json = true;
  CHECK(run([](const PkgOptions &x) { return pkg_list(x); }, j, &text) == 0 && text[0] == '[' && has(text, "\"name\":\"app-ui\""));
  CHECK(run([](const PkgOptions &x) { return pkg_info(x, "app-ui"); }, o, &text) == 0 && has(text, "requires app") && has(text, "component"));
  CHECK(run([](const PkgOptions &x) { return pkg_info(x, "nothing"); }, o, &text) == 1 && has(text, "no such app"));
  CHECK(run([](const PkgOptions &x) { return pkg_repos(x); }, o, &text) == 0 && has(text, "source " + dist_dir) && has(text, "key    rel-1") && !has(text, key));
  CHECK(run([](const PkgOptions &x) { return pkg_generations(x); }, o, &text) == 0 && has(text, "1 (current)  base: base-1.7.0"));
  PkgOptions inst = o;
  inst.installed_only = true;
  CHECK(run([](const PkgOptions &x) { return pkg_list(x); }, inst, &text) == 0 && text.empty());   // no app yet
  PkgOptions nosrc = o;
  nosrc.config = tmp + "/disc.json";                                          // sources: just "/x", which has no catalog
  CHECK(throws([&] { std::string t2; run([](const PkgOptions &x) { return pkg_search(x, {"app"}); }, nosrc, &t2); }, "no source delivered"));
  PkgOptions wrongkey = o;
  wrongkey.config = tmp + "/wk.json";
  RepoConfig wk;
  wk.sources = {dist_dir};
  wk.keys = {badkey};
  std::ofstream(wrongkey.config) << wk.text();
  CHECK(throws([&] { std::string t2; run([](const PkgOptions &x) { return pkg_search(x, {"app"}); }, wrongkey, &t2); }, "no source delivered"));

  // ---- plan and run
  CHECK(run([](const PkgOptions &x) { return pkg_plan(x, "install", {"app-ui"}); }, o, &text) == 0);
  CHECK(has(text, "install  app 1.0") && has(text, "install  app-ui 1.0") && text.find("app 1.0") < text.find("app-ui 1.0") && has(text, "identity "));
  std::string id1 = text.substr(text.find("identity ") + 9, 64);
  CHECK(run([](const PkgOptions &x) { return pkg_plan(x, "install", {"app-ui"}); }, o, &text) == 0 && has(text, id1));   // the same plan, the same identity
  CHECK(run([](const PkgOptions &x) { return pkg_plan(x, "install", {"app"}); }, o, &text) == 0 && !has(text, id1));
  CHECK(run([](const PkgOptions &x) { return pkg_plan(x, "install", {"nothing"}); }, o, &text) == 1 && has(text, "no such app"));
  CHECK(run([](const PkgOptions &x) { return pkg_plan(x, "remove", {"app"}); }, o, &text) == 1 && has(text, "is not installed"));
  CHECK(run([](const PkgOptions &x) { return pkg_plan(x, "install", {"app-ui"}); }, j, &text) == 0 && text[0] == '{' && has(text, "\"identity\":\"" + id1));

  // the command line asks first; -n only shows; -y runs
  PkgOptions dry = o;
  dry.dry_run = true;
  CHECK(run([](const PkgOptions &x) { return pkg_run(x, "install", {"app-ui"}, ""); }, dry, &text) == 0 && has(text, "app-ui") && !exists(root + "/usr/bin/app"));
  CHECK(run([](const PkgOptions &x) { return pkg_run(x, "install", {"app-ui"}, ""); }, o, &text) == 1 && has(text, "say -y") && !exists(root + "/usr/bin/app"));

  // the helper's contract: an identity that no longer matches runs nothing
  std::string out;
  std::string cfg = root + "/etc/daemonarchy/repos.json";
  int rc = run_main(helper_main, {"daemonarchy-pkg-helper", "install", "--identity", std::string(64, '0'), "app-ui", "--root", root, "--arch", "amd64"}, &out);
  CHECK(rc == kRefusedPlan && has(out, "@@result ") && has(out, "\"reason\":\"plan-changed\"") && has(out, "\"exit\":3") && !exists(root + "/usr/bin/app"));
  CHECK(run_main(helper_main, {"daemonarchy-pkg-helper", "install", "--identity", "xyz", "app-ui"}, &out) == kUsage);
  CHECK(run_main(helper_main, {"daemonarchy-pkg-helper", "install", "--identity", id1, "-rf"}, &out) == kUsage);          // no option injection
  CHECK(run_main(helper_main, {"daemonarchy-pkg-helper", "install", "--identity", id1, "a;b"}, &out) == kUsage);
  rc = run_main(helper_main, {"daemonarchy-pkg-helper", "install", "--identity", id1, "app-ui", "--root", root, "--arch", "amd64"}, &out);
  CHECK(rc == kOk);
  CHECK(has(out, "@@phase install") && has(out, "@@plan {") && has(out, "daemonarchy/install-plan@1") && has(out, "\"archives\":2"));
  CHECK(has(out, "@@result ") && has(out, "\"status\":\"ok\"") && has(out, "\"changed\":{\"install\":2}") && has(out, "\"generation\":3"));
  CHECK(out.rfind("@@result ") > out.find("@@plan"));                               // the result is last
  CHECK(exists(root + "/usr/bin/app") && exists(root + "/usr/bin/app-ui") && current_generation(root) == 3);
  CHECK(run_main(helper_main, {"daemonarchy-pkg-helper", "install", "--identity", id1, "app-ui", "--root", root, "--arch", "amd64"}, &out) == kRefusedPlan);   // done: nothing to do now
  CHECK(has(out, "nothing-to-do") || has(out, "plan-changed"));
  CHECK(run_main(helper_main, {"daemonarchy-pkg-helper", "refresh"}, &out) == kOk && has(out, "@@result"));

  // changing the running system is a farmd job: with hooks installed the command line submits dinst-pkg arguments and runs nothing itself
  {
    std::vector<std::vector<std::string>> jobs;
    std::string attached = "unset";
    JobHooks hk;
    hk.submit = [&](const std::vector<std::string> &a) { jobs.push_back(a); return 0; };
    hk.any_root = true;                                                          // the plan below reads the test root, not the host
    hk.attach = [&](const std::string &id) { attached = id; return 0; };
    set_job_hooks(hk);
    std::vector<std::string> base = {"daemonarchy-pkg"}, tail = {"--root", root, "--arch", "amd64"};
    auto cmd = [&](std::vector<std::string> verb) {
      std::vector<std::string> a = base;
      a.insert(a.end(), verb.begin(), verb.end());
      a.insert(a.end(), tail.begin(), tail.end());
      return a;
    };
    int r = run_main(pkg_main, cmd({"remove", "-y", "app-ui"}), &out);
    CHECK(r == 0 && jobs.size() == 1 && jobs[0].size() == 4 && jobs[0][0] == "remove" && jobs[0][1] == "--identity" &&
          jobs[0][2].size() == 64 && jobs[0][3] == "app-ui");
    CHECK(has(out, "identity "));                                                // the plan was shown before the job
    r = run_main(pkg_main, cmd({"remove", "app-ui"}), &out);                    // no terminal, no -y: nothing is submitted
    CHECK(r == 1 && jobs.size() == 1 && has(out, "say -y"));
    r = run_main(pkg_main, cmd({"remove", "-n", "app-ui"}), &out);              // a dry run submits nothing either
    CHECK(r == 0 && jobs.size() == 1);
    r = run_main(pkg_main, cmd({"rollback", "--to", "2"}), &out);
    CHECK(r == 0 && jobs.size() == 2 && jobs[1] == std::vector<std::string>({"rollback", "2"}));
    r = run_main(pkg_main, cmd({"gc", "--keep", "5"}), &out);
    CHECK(r == 0 && jobs.size() == 3 && jobs[2] == std::vector<std::string>({"gc", "5"}));
    r = run_main(pkg_main, cmd({"attach", "abc"}), &out);
    CHECK(r == 0 && attached == "abc");
    r = run_main(pkg_main, {"daemonarchy-pkg", "attach"}, &out);
    CHECK(r == 0 && attached.empty());                                           // the newest job
    // without hooks (the helper, the tests, another binary) and for --root R in a real binary the verbs run in-process
    set_job_hooks(JobHooks{});
    r = run_main(pkg_main, {"daemonarchy-pkg", "remove", "-n", "app-ui", "--root", root, "--arch", "amd64"}, &out);
    CHECK(r == 0 && jobs.size() == 3 && has(out, "app-ui"));
    // the helper runs the same two verbs with one number
    CHECK(run_main(helper_main, {"daemonarchy-pkg-helper", "gc", "x1"}, &out) == kUsage);
    CHECK(run_main(helper_main, {"daemonarchy-pkg-helper", "rollback", "1", "2"}, &out) == kUsage);
  }

  CHECK(run([](const PkgOptions &x) { return pkg_list(x); }, inst, &text) == 0 && has(text, "app ") && has(text, "app-ui"));
  CHECK(run([](const PkgOptions &x) { return pkg_verify(x); }, o, &text) == 0 && has(text, "ok:"));
  CHECK(run([](const PkgOptions &x) { return pkg_search(x, {"app"}); }, o, &text) == 0 && has(text, "installed"));
  CHECK(run([](const PkgOptions &x) { return pkg_generations(x); }, o, &text) == 0 && has(text, "3 (current)  base: base-1.7.0 app-1.0 app-ui-1.0"));

  // ---- the pkg(8) shim, as `pkg` would be run
  std::string r = "--root-unused";
  auto pkg = [&](std::vector<std::string> a) {
    a.insert(a.begin(), "/usr/local/bin/pkg");
    a.insert(a.begin() + 1, root);
    a.insert(a.begin() + 1, "-r");
    a.insert(a.begin() + 3, "amd64");
    a.insert(a.begin() + 3, "--arch");
    return run_main(pkg_main, a, &out);
  };
  CHECK(pkg({"info", "-e", "app"}) == 0 && pkg({"info", "-e", "clash"}) == 1);
  CHECK(pkg({"query", "%n-%v", "app"}) == 0 && trim(out) == "app-1.0");
  CHECK(pkg({"query", "%v", "app-ui"}) == 0 && trim(out) == "1.0");
  CHECK(pkg({"query", "%o", "app"}) == 1 && has(out, "not supported"));
  CHECK(pkg({"info"}) == 0 && has(out, "app-ui"));
  CHECK(pkg({"list"}) == 0 && has(out, "app-ui"));
  CHECK(pkg({"info", "-l", "app-ui"}) == 0 && has(out, "/usr/bin/app-ui") && !has(out, "/usr/bin/app\n"));
  CHECK(pkg({"info", "-l", "-q", "app"}) == 0 && trim(out) == "/usr/bin/app\n/usr/share/app/data");
  CHECK(pkg({"which", "/usr/bin/app-ui"}) == 0 && has(out, "app-ui-1.0"));
  CHECK(pkg({"which", "-q", "/usr/bin/app"}) == 0 && trim(out) == "app-1.0");
  CHECK(pkg({"which", "/usr/bin/nonexistent"}) == 1 && has(out, "not found"));
  CHECK(pkg({"check"}) == 0 && has(out, "ok:"));
  CHECK(pkg({"stats"}) == 0 && has(out, "Current generation:") && has(out, "Installed applications:"));
  CHECK(pkg({"repos"}) == 0 && has(out, "source "));
  CHECK(pkg({"-vv"}) == 0 && has(out, "source "));
  CHECK(pkg({"autoremove", "-n"}) == 0);
  CHECK(pkg({"clean", "-n"}) == 0);
  CHECK(pkg({"update", "-f"}) == 0);
  CHECK(pkg({"fetch", "-y", "x"}) == 1 && has(out, "not supported by the dnix shim"));
  CHECK(pkg({"delete", "-n", "app"}) == 1 && has(out, "requires app"));
  CHECK(pkg({"version"}) == 0 && has(out, "dnix"));
  CHECK(pkg({"generations"}) == 0 && has(out, "(current)"));        // the generation verbs work through the shim too
  CHECK(pkg({"gc", "-n", "--keep", "5"}) == 0);
  CHECK(pkg({"gc", "--keep", "x"}) == kUsage && pkg({"gc", "extra"}) == kUsage);

  // ---- remove, upgrade through a newer catalog, rollback: the command line
  PkgOptions yes = o;
  yes.yes = true;
  CHECK(run([](const PkgOptions &x) { return pkg_run(x, "remove", {"app"}, ""); }, yes, &text) == 1 && has(text, "requires app"));
  CHECK(run([](const PkgOptions &x) { return pkg_run(x, "remove", {"app-ui"}, ""); }, yes, &text) == 0 && has(text, "generation 2 is current"));
  CHECK(!exists(root + "/usr/bin/app-ui") && exists(root + "/usr/bin/app"));
  CHECK(run([](const PkgOptions &x) { return pkg_run(x, "install", {"app-ui"}, ""); }, yes, &text) == 0 && has(text, "generation 3 is current"));
  CHECK(run([](const PkgOptions &x) { return pkg_run(x, "upgrade", {}, ""); }, yes, &text) == 0 && has(text, "nothing to do"));
  {   // a newer catalog: app 2.0 (apps2.json served as apps.json)
    std::string d2 = tmp + "/dist2";
    fs::copy(dist_dir, d2, fs::copy_options::recursive);
    fs::copy_file(dist_dir + "/apps2.json", d2 + "/apps.json", fs::copy_options::overwrite_existing);
    PkgOptions up = yes;
    up.sources = {d2};
    CHECK(run([](const PkgOptions &x) { return pkg_plan(x, "upgrade", {}); }, up, &text) == 0 && has(text, "upgrade  app 1.0 -> 2.0"));
    CHECK(run([](const PkgOptions &x) { return pkg_run(x, "upgrade", {}, ""); }, up, &text) == 0 && has(text, "generation 4 is current"));
    CHECK(slurp(root + "/usr/bin/app") == "#!/bin/sh\necho app two\n");
    force_remove(d2);
  }
  CHECK(run([](const PkgOptions &x) { return pkg_rollback(x, 0); }, yes, &text) == 0 && has(text, "generation 3 is current"));
  CHECK(slurp(root + "/usr/bin/app") == "#!/bin/sh\necho app one\n");
  CHECK(run([](const PkgOptions &x) { return pkg_gc(x, 1); }, yes, &text) == 0 && has(text, "store paths removed"));
  CHECK(run([](const PkgOptions &x) { return pkg_verify(x); }, o, &text) == 0);
  if (geteuid() != 0) {   // the real system needs root
    PkgOptions sys;
    CHECK(throws([&] { std::string t2; run([](const PkgOptions &x) { return pkg_run(x, "install", {"app"}, ""); }, sys, &t2); }, "needs root"));
  }

  force_remove(tmp);
  printf("%d checks, %d failures\n", checks, failures);
  return failures ? 1 : 0;
}
