// apply_test: running a plan (apply.py's tests, ported): signatures, fetch, unpack, layout, generation, boot entry, configuration, accounts,
// rollback and resume, over the signed sets of testdata/inst. The target is a scratch directory; disk commands are recorded, not run.
#include <csignal>
#include <signal.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>

#include "apply.h"
#include "cli.h"
#include "pkgs/sysutils/daemonarchy-pkg/dnix/layout.h"

namespace fs = std::filesystem;
using namespace dinst;

static const int64_t TEST_DISK = 64LL * 1024 * 1024;   // the sparse disk file of the tests: the capacity markers need 16 points of 1 MiB
static int failures = 0, checks = 0;
#define CHECK(c) do { checks++; if (!(c)) { failures++; fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #c); } } while (0)

static std::string slurp(const std::string &p) {
  std::ifstream f(p, std::ios::binary);
  std::stringstream ss;
  ss << f.rdbuf();
  return ss.str();
}
static void spit(const std::string &p, const std::string &d) { std::ofstream(p, std::ios::binary | std::ios::trunc) << d; }
static std::string trim(std::string s) { while (!s.empty() && isspace((unsigned char)s.back())) s.pop_back(); return s; }
static bool has(const std::string &h, const std::string &n) { return h.find(n) != std::string::npos; }
static bool exists(const std::string &p) { struct stat st; return lstat(p.c_str(), &st) == 0; }
static mode_t mode_of(const std::string &p) { struct stat st; return lstat(p.c_str(), &st) == 0 ? (st.st_mode & 07777) : 0; }
static std::string link_of(const std::string &p) { char b[512]; ssize_t n = readlink(p.c_str(), b, sizeof b); return n < 0 ? "" : std::string(b, (size_t)n); }
static std::vector<std::string> ls(const std::string &d) {
  std::vector<std::string> o;
  std::error_code ec;
  for (auto &e : fs::directory_iterator(d, ec)) o.push_back(e.path().filename().string());
  std::sort(o.begin(), o.end());
  return o;
}
static void chmod_all(const std::string &d) {
  std::error_code ec;
  for (auto &e : fs::recursive_directory_iterator(d, fs::directory_options::skip_permission_denied, ec))
    if (fs::is_directory(e.symlink_status(ec))) fs::permissions(e.path(), fs::perms::owner_all, fs::perm_options::add, ec);
}

static const char *HASH = "$6$salt$yyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyy";
static std::string base_dir, tmp_root, KEY;

struct Rec {
  std::vector<std::vector<std::string>> calls;
  std::vector<std::string> inputs;
  std::vector<std::string> fail_prefix;   // fail a command that starts with these words
  ExecFn fn() {
    return [this](const std::vector<std::string> &argv, const std::string *input) {
      calls.push_back(argv);
      inputs.push_back(input ? *input : "");
      if (!fail_prefix.empty() && argv.size() >= fail_prefix.size() && std::equal(fail_prefix.begin(), fail_prefix.end(), argv.begin()))
        throw StepError("simulated failure of " + argv[0]);
      if (argv.size() > 2 && argv[0] == "mkdir" && argv[1] == "-p") fs::create_directories(argv[2]);
      if (argv.size() > 3 && argv[0] == "pw" && argv[1] == "-R" && std::find(argv.begin(), argv.end(), "useradd") != argv.end()) {
        std::string name = argv[std::find(argv.begin(), argv.end(), "-n") - argv.begin() + 1];
        fs::create_directories(argv[2] + "/etc");
        std::ofstream(argv[2] + "/etc/master.passwd", std::ios::app) << name << ":*:" << getuid() << ":" << getgid() << "::0:0:" << name << ":/home/" << name << ":/bin/sh\n";
      }
    };
  }
  std::string flat(size_t i) const { std::string s; for (auto &a : calls[i]) s += (s.empty() ? "" : " ") + a; return s; }
  bool any_prefix(const std::string &p) const { for (size_t i = 0; i < calls.size(); i++) if (flat(i).rfind(p, 0) == 0) return true; return false; }
  int count_has(const std::string &w) const { int n = 0; for (size_t i = 0; i < calls.size(); i++) if (has(flat(i), w)) n++; return n; }
};

struct World {
  std::string dir, dist_dir, digest, root, dev, medium;
  SetInfo info;
  InstallConfig config;
  Plan plan;
  Rec rec;
  std::string events;
  std::vector<std::string> logs;
  FILE *ev = nullptr;
  std::string variant;

  explicit World(const std::string &name, const std::string &var, bool allow_unsigned = false) : variant(var) {
    dir = tmp_root + "/" + name;
    fs::create_directories(dir);
    dist_dir = dir + "/dist";
    fs::copy(base_dir + "/" + var + "/dist", dist_dir, fs::copy_options::recursive);
    digest = trim(slurp(base_dir + "/" + var + "/DIGEST"));
    root = dir + "/target";
    dev = dir + "/dev";
    medium = dir + "/medium";
    fs::create_directories(root);
    fs::create_directories(dev);
    fs::create_directories(medium + "/boot");
    {
      std::ofstream f(dev + "/nda0", std::ios::binary);
      f.seekp(TEST_DISK - 1);
      f.put('\0');                                   // a small sparse file: the capacity step is scaled down to it below, so a farmd task (4 GiB file limit by default) can run the test
    }
    spit(medium + "/boot/loader.efi", "MZ-interim-loader");
    Json c = jobj();
    c.set("disk", jstr("nda0")); c.set("profile", jstr("base")); c.set("confirm_erase", jstr("nda0")); c.set("hostname", jstr("testbox"));
    c.set("timezone", jstr("UTC")); c.set("root_password_hash", jstr(HASH)); c.set("sources", jarr({dist_dir})); c.set("trusted_keys", jarr({KEY}));
    c.set("allow_unsigned_dev", jbool(allow_unsigned));
    Json a = jobj();
    a.set("name", jstr("alice")); a.set("password_hash", jstr(HASH)); a.set("ssh_keys", jarr({"ssh-ed25519 AAAAexample alice"}));
    Json accts; accts.type = Json::Array; accts.a.push_back(a);
    c.set("accounts", accts);
    Json cr = jobj(); cr.set("install_failures", jbool(true));
    c.set("crash_reporting", cr);
    config = parse_config(c);
    info = set_info_from_json(Json::parse(slurp(base_dir + "/" + var + "/info.json")));
    Json cat = jobj();
    cat.set("format", jstr("daemonarchy-profiles/1"));
    Json pr = jobj();
    pr.set("id", jstr("base")); pr.set("title", jstr("Base")); pr.set("arch", jstr("amd64")); pr.set("set", jstr(digest)); pr.set("abi", jstr(info.abi));
    pr.set("min_disk_gib", jint(16));
    Json ps; ps.type = Json::Array; ps.a.push_back(pr);
    cat.set("profiles", ps);
    Disk d;
    d.name = "nda0";
    d.size = 17 * GIB;
    plan = build_plan(config, d, parse_catalog(cat), info, "amd64", 8 * GIB, root);   // planned for the stated 17 GiB disk: production thresholds unchanged
    for (auto &st : plan.steps) if (st.id == "capacity") st.params.set("size", jint(TEST_DISK));   // only the test's capacity check works on the small file
    ev = tmpfile();
  }
  ~World() { if (ev) fclose(ev); std::error_code ec; fs::remove_all(dir, ec); }   // the sparse disk counts against a farmd task's disk quota: one at a time
  std::string events_text() { fflush(ev); rewind(ev); std::string s; char b[4096]; size_t n; while ((n = fread(b, 1, sizeof b, ev)) > 0) s.append(b, n); fseek(ev, 0, SEEK_END); return s; }
  Context ctx(const std::string &machine = "amd64") {
    Context c;
    c.config = &config;
    c.exec = rec.fn();
    c.events = ev;
    c.dev_root = dev;
    c.medium_root = medium;
    c.machine = machine;
    c.log = [this](const std::string &m) { logs.push_back(m); };
    return c;
  }
};

static std::string chunk_of(const std::string &dist) {
  for (auto &e : fs::recursive_directory_iterator(dist + "/chunks")) if (e.is_regular_file()) return e.path().string();
  return "";
}
static bool step_failed(const std::function<void()> &f, const std::string &step, const std::string &needle = "", bool *rolled = nullptr) {
  try { f(); } catch (const InstallFailed &e) {
    if (rolled) *rolled = e.rolled_back;
    return e.step == step && has(e.reason, needle);
  }
  return false;
}

int main() {
  const char *srcdir = getenv("TEST_SRCDIR");
  base_dir = (srcdir ? std::string(srcdir) + "/_main/pkgs/sysutils/daemonarchy-install/cc" : ".") + "/testdata/inst";
  KEY = trim(slurp(base_dir + "/KEY"));
  tmp_root = (fs::temp_directory_path() / "dinst-apply-XXXXXX").string();
  std::vector<char> buf(tmp_root.begin(), tmp_root.end());
  buf.push_back(0);
  if (!mkdtemp(buf.data())) abort();
  tmp_root = buf.data();
  signal(SIGXFSZ, SIG_IGN);

  // ---- the full install
  {
    World w("full", "good");
    Context c = w.ctx();
    Runner r(c);
    CHECK(r.run(w.plan) == (int)w.plan.steps.size());
    const std::string &t = w.root;
    CHECK(mode_of(t + "/usr/bin/foo") == 04755);
    CHECK(mode_of(t + "/etc/secret") == 0600);
    CHECK(link_of(t + "/usr/bin/foo-link") == "foo");
    CHECK(ls(t + "/nix/store").size() == 4);   // the set's three paths and the system path
    CHECK(link_of(t + "/nix/var/nix/profiles/system") == "system-1-link");
    std::string target = link_of(t + "/nix/var/nix/profiles/system-1-link");
    CHECK(target.rfind("/nix/store/", 0) == 0 && target.size() > 24 && target.substr(target.size() - 24) == "-daemonarchy-system-base");
    CHECK(trim(slurp(t + target + "/nix-support/set-digest")) == w.digest);
    std::string esp = t + "/boot/efi";
    BootEntry e = parse_boot_entry(slurp(esp + "/EFI/daemonarchy/entries/base-1.conf"));
    CHECK(e.generation == 1 && e.interim && e.root == "zroot/ROOT/default");
    CHECK(e.modules == std::vector<std::string>({"nix/gen-1/opensolaris.ko", "nix/gen-1/zfs.ko"}));
    CHECK(trim(slurp(esp + "/EFI/daemonarchy/default")) == "base-1.conf");
    CHECK(slurp(esp + "/nix/gen-1/kernel") == slurp(t + "/boot/kernel/kernel"));
    CHECK(slurp(esp + "/EFI/BOOT/BOOTX64.EFI") == "MZ-interim-loader");
    CHECK(has(slurp(t + "/etc/rc.conf.local"), "hostname=\"testbox\"") && has(slurp(t + "/etc/rc.conf.local"), "ifconfig_DEFAULT"));
    CHECK(has(slurp(t + "/etc/nix/nix.conf"), "rel-1:"));
    CHECK(has(slurp(t + "/etc/fstab"), "/dev/gpt/daemonarchy-swap"));
    Json crash = Json::parse(slurp(t + "/var/db/daemonarchy/crash-reporting.json"));
    CHECK(crash.at("install_failures").b && !crash.at("platform_success").b);
    CHECK(mode_of(t + "/var/db/daemonarchy/crash-queue") == 0700);
    CHECK(mode_of(t + "/home/alice/.ssh/authorized_keys") == 0600);
    CHECK(dnix::verify_records(t, t + "/nix/store").empty());

    // commands, secrets and events
    CHECK(w.rec.count_has("gpart-destroy nda0") >= 1 && w.rec.any_prefix("zpool create") && w.rec.any_prefix("pw -R"));
    bool leaked = false, passed = false;
    for (size_t i = 0; i < w.rec.calls.size(); i++) { if (has(w.rec.flat(i), HASH)) leaked = true; if (w.rec.inputs[i] == HASH) passed = true; }
    CHECK(!leaked && passed);   // a password hash goes on standard input only
    std::string logs;
    for (auto &l : w.logs) logs += l + "\n";
    CHECK(!has(plan_json(w.plan) + plan_text(w.plan) + logs, HASH));
    std::string ev = w.events_text();
    std::vector<std::string> phases;
    std::istringstream in(ev);
    std::string line;
    bool step_packages = false, plan_event = false, progress = false;
    while (std::getline(in, line)) {
      if (line.rfind("@@phase ", 0) == 0) phases.push_back(line.substr(8));
      if (line.rfind("@@step packages ", 0) == 0) step_packages = true;
      if (line.rfind("@@plan ", 0) == 0) plan_event = has(line, "daemonarchy/install-plan@1");
      if (line.rfind("@@progress ", 0) == 0) progress = has(line, "daemonarchy/installer-progress@1") && has(line, "\"unit\":\"B\"");
    }
    CHECK(phases == std::vector<std::string>({"start", "disk", "fetch", "install", "loader", "config", "user", "finish"}));
    CHECK(step_packages && plan_event && progress);
    CHECK(ev.rfind("@@target disk nda0\n@@target pool zroot\n", 0) == 0);

    // install twice: no new generation
    Runner r2(c);
    r2.run(w.plan);
    std::vector<std::string> links;
    for (auto &n : ls(t + "/nix/var/nix/profiles")) if (n.size() > 5 && n.substr(n.size() - 5) == "-link") links.push_back(n);
    CHECK(links == std::vector<std::string>({"system-1-link"}));

    // a package added after the install, through the same verified path; one signed by an untrusted key adds nothing
    World x("later", "extra");
    auto before = ls(t + "/nix/store");
    Json params = jobj();
    params.set("set", jstr(x.digest)); params.set("sources", jarr({x.dist_dir})); params.set("trusted_keys", jarr({KEY})); params.set("allow_unsigned_dev", jbool(false));
    params.set("target", jstr(t));
    run_action(c, "fetch-set", params);
    Json up = params;
    run_action(c, "unpack-set", up);
    run_action(c, "layout-files", params);
    auto after = ls(t + "/nix/store");
    CHECK(after.size() == before.size() + 1);
    CHECK(slurp(t + "/usr/bin/extra") == "#!/bin/sh\necho extra\n");
    bool present = false;
    for (auto &l : w.logs) if (has(l, "3 already present")) present = true;
    CHECK(present);
    CHECK(dnix::verify_records(t, t + "/nix/store").empty());
    World ev2("evil", "evil");
    Json bad = params;
    bad.set("set", jstr(ev2.digest)); bad.set("sources", jarr({ev2.dist_dir}));
    bool threw = false;
    try { run_action(c, "fetch-set", bad); } catch (const StepError &) { threw = true; }
    CHECK(threw && !exists(t + "/usr/bin/evil"));
  }

  // ---- refusals and rollback
  {
    World w("unsigned", "unsigned-set");
    Context c = w.ctx();
    bool rolled = false;
    CHECK(step_failed([&] { Runner(c).run(w.plan); }, "fetch-set", "no valid signature", &rolled) && rolled);
    size_t n = w.rec.calls.size();
    CHECK(n > 5 && w.rec.flat(n - 1) == "gpart destroy -F nda0");
    int umount = -1, destroy = -1;
    for (size_t i = 0; i < n; i++) { if (w.rec.flat(i) == "umount " + w.root + "/boot/efi") umount = (int)i; if (w.rec.flat(i) == "zpool destroy -f zroot") destroy = (int)i; }
    CHECK(umount >= 0 && destroy > umount);
    CHECK(!exists(w.root + "/nix/store"));
  }
  for (const char *v : {"untrusted-paths", "unsigned-paths"}) {
    World w(std::string("path-") + v, v);
    Context c = w.ctx();
    CHECK(step_failed([&] { Runner(c).run(w.plan); }, "fetch-set"));
  }
  {
    World w("dev", "dev", true);
    Context c = w.ctx();
    Runner(c).run(w.plan);
    CHECK(exists(w.root + "/boot/efi/EFI/daemonarchy/default"));
  }
  {
    World w("corrupt", "good");
    std::string chunk = chunk_of(w.dist_dir);
    std::string saved = slurp(chunk);
    chmod(chunk.c_str(), 0644);
    spit(chunk, saved.substr(0, saved.size() - 3) + "xyz");
    Context c = w.ctx();
    CHECK(step_failed([&] { Runner(c).run(w.plan); }, "unpack-set"));
    bool partial = false;
    for (auto &n : ls(w.root + "/nix/store")) if (n.rfind(".dist-", 0) == 0) partial = true;
    CHECK(!partial);
  }
  {   // resume after a failed fetch of a chunk
    World w("resume", "good");
    std::string chunk = chunk_of(w.dist_dir), saved = slurp(chunk), state = w.dir + "/state.json";
    chmod(chunk.c_str(), 0644);
    spit(chunk, saved.substr(0, saved.size() - 3) + "xyz");
    Context c = w.ctx();
    c.state_path = state;
    c.keep_on_failure = true;
    bool rolled = true;
    CHECK(step_failed([&] { Runner(c).run(w.plan); }, "unpack-set", "", &rolled) && !rolled);
    CHECK(w.rec.count_has("gpart-destroy") == 1 && exists(state));
    spit(chunk, saved);   // the source is repaired
    c.keep_on_failure = false;
    Runner(c).run(w.plan, true);
    CHECK(w.rec.count_has("gpart-destroy") == 1);   // the disk was not erased again
    CHECK(!exists(state) && exists(w.root + "/boot/efi/EFI/daemonarchy/default"));
  }
  {   // cancel (SIGTERM from farmd): the running step ends, the journal keeps what was done and the step that ran; resume undoes it and goes on
    World w("cancel", "good");
    std::string state = w.dir + "/state.json";
    Context c = w.ctx();
    c.state_path = state;
    ExecFn inner = c.exec;
    c.exec = [&](const std::vector<std::string> &argv, const std::string *in) {
      if (argv.size() > 1 && argv[0] == "zpool" && argv[1] == "create") { request_cancel(); throw StepError("terminated"); }   // the signal arrives during the step
      inner(argv, in);
    };
    bool cancelled = false;
    std::string step;
    try { Runner(c).run(w.plan); } catch (const InstallCancelled &e) { cancelled = true; step = e.step; }
    reset_cancel();
    std::string ev = w.events_text();
    CHECK(cancelled && !step.empty() && has(ev, "@@cancelled " + step) && !has(ev, "@@failed"));
    CHECK(exists(state));
    Json st = Json::parse(slurp(state));
    CHECK(st.find("current") && st.at("current").s == step && st.at("done").a.size() > 2);
    size_t undone_before = w.rec.calls.size();
    c.exec = inner;
    Runner(c).run(w.plan, true);
    CHECK(!exists(state) && exists(w.root + "/boot/efi/EFI/daemonarchy/default"));
    CHECK(w.rec.calls.size() > undone_before);
  }
  {   // cancel between steps, and a rollback of a cancelled install
    World w("rollback", "good");
    std::string state = w.dir + "/state.json";
    Context c = w.ctx();
    c.state_path = state;
    request_cancel();
    bool cancelled = false;
    try { Runner(c).run(w.plan); } catch (const InstallCancelled &) { cancelled = true; }
    reset_cancel();
    CHECK(cancelled && w.rec.calls.empty());
    ExecFn inner = c.exec;
    c.exec = [&](const std::vector<std::string> &argv, const std::string *in) {
      if (!argv.empty() && argv[0] == "pw") { request_cancel(); throw StepError("terminated"); }
      inner(argv, in);
    };
    cancelled = false;
    try { Runner(c).run(w.plan); } catch (const InstallCancelled &) { cancelled = true; }
    reset_cancel();
    CHECK(cancelled && exists(state));
    c.exec = inner;
    int n = Runner(c).rollback(w.plan);
    CHECK(n > 5 && !exists(state) && has(w.events_text(), "@@rolledback"));
    CHECK(w.rec.flat(w.rec.calls.size() - 1) == "gpart destroy -F nda0");
    CHECK(Runner(c).rollback(w.plan) == 0);   // nothing left to undo
  }
  {   // the real signals set the flag
    reset_cancel();
    install_cancel_handlers();
    CHECK(!cancel_requested());
    raise(SIGTERM);
    CHECK(cancel_requested());
    reset_cancel();
    raise(SIGINT);
    CHECK(cancel_requested());
    reset_cancel();
    signal(SIGTERM, SIG_DFL);
    signal(SIGINT, SIG_DFL);
  }
  {   // a state of another plan is not trusted
    World w("other", "good");
    std::string state = w.dir + "/state.json";
    spit(state, "{\"plan\":\"" + std::string(64, '0') + "\",\"done\":[\"preflight\",\"capacity\",\"gpart-destroy\"]}");
    Context c = w.ctx();
    c.state_path = state;
    Runner(c).run(w.plan, true);
    CHECK(w.rec.count_has("gpart-destroy") == 1);   // ran everything
  }
  {
    World w("nokernel", "nokernel");
    Context c = w.ctx();
    CHECK(step_failed([&] { Runner(c).run(w.plan); }, "boot-entry", "no kernel"));
  }
  {
    World w("noloader", "good");
    unlink((w.medium + "/boot/loader.efi").c_str());
    Context c = w.ctx();
    CHECK(step_failed([&] { Runner(c).run(w.plan); }, "interim-loader"));
  }
  {
    World w("machine", "good");
    Context c = w.ctx("aarch64");
    CHECK(step_failed([&] { Runner(c).run(w.plan); }, "preflight"));
    unlink((w.dev + "/nda0").c_str());
    Context c2 = w.ctx();
    bool failed = false;
    try { Runner(c2).run(w.plan); } catch (const InstallFailed &) { failed = true; }
    CHECK(failed);
  }
  {   // a failed undo is reported, not hidden
    World w("undo", "unsigned-set");
    w.rec.fail_prefix = {"zpool", "destroy"};
    Context c = w.ctx();
    bool rolled = true;
    std::vector<std::string> errs;
    try { Runner(c).run(w.plan); } catch (const InstallFailed &e) { rolled = e.rolled_back; errs = e.undo_errors; }
    CHECK(!rolled);
    bool busy = false;
    for (auto &e : errs) if (has(e, "simulated failure")) busy = true;
    CHECK(busy);
  }

  // ---- the capacity check: a good disk passes, one that cannot hold what it reports does not
  {
    std::string disk = tmp_root + "/disk";
    {
      std::ofstream f(disk, std::ios::binary);
      f.seekp(64 * MIB - 1);
      f.put('\0');
    }
    capacity_check(disk, 64 * MIB);
    CHECK(true);
    struct rlimit old, lim = {40 * MIB, 40 * MIB};
    getrlimit(RLIMIT_FSIZE, &old);
    setrlimit(RLIMIT_FSIZE, &lim);            // a "disk" that stops at 40 MiB
    bool threw = false;
    try { capacity_check(disk, 64 * MIB); } catch (const StepError &) { threw = true; }
    setrlimit(RLIMIT_FSIZE, &old);
    CHECK(threw);
    threw = false;
    try { capacity_check(disk, MIB); } catch (const StepError &) { threw = true; }
    CHECK(threw);
  }

  chmod_all(tmp_root);
  std::error_code ec;
  fs::remove_all(tmp_root, ec);
  printf("%d checks, %d failures\n", checks, failures);
  return failures ? 1 : 0;
}
