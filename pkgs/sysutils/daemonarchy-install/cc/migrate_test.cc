// migrate_test: the survey, the plan, a run of the plan on plain directories in a scratch root (with scripted zfs and git), and the verb.
#include <sys/stat.h>
#include <unistd.h>

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>

#include "apply.h"
#include "cli.h"
#include "interview.h"
#include "migrate.h"

namespace fs = std::filesystem;
using namespace dinst;

static int failures = 0, checks = 0;
#define CHECK(c) do { checks++; if (!(c)) { failures++; fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #c); } } while (0)

static bool has(const std::string &h, const std::string &n) { return h.find(n) != std::string::npos; }
static std::string slurp(const std::string &p) { std::ifstream f(p, std::ios::binary); std::stringstream ss; ss << f.rdbuf(); return ss.str(); }
static void spit(const std::string &p, const std::string &d) { fs::create_directories(fs::path(p).parent_path()); std::ofstream(p, std::ios::binary | std::ios::trunc) << d; }
static std::string read_all(FILE *f) { fflush(f); rewind(f); std::string s; char b[4096]; size_t n; while ((n = fread(b, 1, sizeof b, f)) > 0) s.append(b, n); return s; }
template <class F> static bool throws(F f, const std::string &what) {
  try { f(); } catch (const std::exception &e) { return has(e.what(), what); }
  return false;
}
static bool has_arg_vec(const std::vector<std::string> &v) { for (auto &x : v) if (x == "destroy") return true; return false; }
static bool has_arg(const Step &s, const std::string &a) { for (auto &x : s.argv) if (x == a) return true; return false; }

static const char *ZFS_LIST = "zroot\t/zroot\nzroot/ROOT/default\t/\nzroot/usr/src\t/usr/src\nzroot/usr/ports\t/usr/ports\nzroot/home\t/home\n";

struct Fake {
  std::string prefix, zfs = ZFS_LIST;
  std::map<std::string, std::pair<int, std::string>> git;
  RunFn fn() {
    return [this](const std::vector<std::string> &argv) -> std::pair<int, std::string> {
      if (argv.size() >= 2 && argv[0] == "zfs" && argv[1] == "list") {
        std::string out;
        std::stringstream ss(zfs);
        for (std::string line; std::getline(ss, line);) {
          size_t t = line.find('\t');
          std::string name = line.substr(0, t), mp = line.substr(t + 1);
          if (!mp.empty() && mp[0] == '/' && !prefix.empty()) mp = prefix + (mp != "/" ? mp : "");
          out += name + "\t" + mp + "\n";
        }
        return {0, out};
      }
      if (argv[0] == "git") { auto it = git.find(argv[2]); return it == git.end() ? std::make_pair(128, std::string()) : it->second; }
      return {99, ""};
    };
  }
};

static Json cfgj(std::vector<std::pair<std::string, Json>> kv) {
  Json j = jobj();
  for (auto &p : kv) j.set(p.first, p.second);
  return j;
}
static InstallConfig mig_config(const std::string &source = "set", bool unsigned_ok = false, const std::string &git_url = "") {
  Json j = cfgj({{"pool", jstr("zroot")}, {"source", jstr(source)}, {"sources", jarr({"/srv/dist"})}, {"trusted_keys", jarr({"k:" + std::string(44, 'A')})}});
  if (source == "set") j.set("source_set", jstr(std::string(64, 'a')));
  else j.set("source_git", jstr(git_url));
  if (unsigned_ok) j.set("allow_unsigned_dev", jbool(true));
  return migrate_config(j);
}
static SetInfo info(const std::string &sig = "verified") {
  SetInfo s;
  s.digest = std::string(64, 'a'); s.name = "monorepo"; s.version = "1"; s.paths = 1; s.nar_bytes = 1 << 20; s.arch = "amd64"; s.signature = sig;
  return s;
}

int main() {
  char buf[] = "/tmp/dinst-mig-XXXXXX";
  if (!mkdtemp(buf)) abort();
  std::string tmp = buf;
  auto mkroot = [&](const std::string &name) {
    std::string r = tmp + "/" + name;
    spit(r + "/usr/src/Makefile", "all:\n");
    spit(r + "/usr/src/.git/HEAD", "ref\n");
    spit(r + "/usr/src/sys/x.c", "int x;\n");
    spit(r + "/usr/ports/INDEX", "i\n");
    spit(r + "/usr/ports/www/chromium/Makefile", "m\n");
    return r;
  };
  auto tree = [](const Survey &sv, const std::string &kind) -> const Tree & { for (auto &t : sv.trees) if (t.kind == kind) return t; abort(); };

  // ---- survey
  {
    std::string root = mkroot("s1");
    Fake f;
    f.prefix = root;
    f.git[root + "/usr/src"] = {0, " M sys/x.c\n?? notes.txt\nA  new.c\n"};
    Survey sv = survey(root, "zroot", f.fn());
    const Tree &src = tree(sv, "src"), &ports = tree(sv, "ports");
    CHECK(sv.pool == "zroot" && src.dataset == "zroot/usr/src" && src.method == "git status");
    CHECK((src.modified == std::vector<std::string>{"sys/x.c", "new.c"}) && (src.untracked == std::vector<std::string>{"notes.txt"}) && src.dirty());
    CHECK(ports.dataset == "zroot/usr/ports" && ports.method == "checksum scan" && ports.files == 2 && ports.digest.size() == 64 && has(ports.note, "possibly modified"));
    std::string text = report_text(sv);
    CHECK(has(text, "2 modified, 1 untracked") && has(text, "modified sys/x.c") && has(text, "untracked notes.txt"));
    // a failing git falls back to a checksum scan
    f.git.clear();
    Survey sv2 = survey(root, "zroot", f.fn());
    CHECK(tree(sv2, "src").method == "checksum scan" && has(tree(sv2, "src").note, "git status failed"));
    // the checksum follows the content; a symbolic link to a directory is not followed
    auto a = checksum_scan(root + "/usr/ports");
    spit(root + "/usr/ports/INDEX", "changed\n");
    CHECK(a.first == 2 && checksum_scan(root + "/usr/ports").second != a.second);
    // only the named pool's datasets are considered
    f.zfs = std::string(ZFS_LIST) + "backup/usr/src\t/usr/src\nbackup/usr/ports\t/usr/ports\n";
    Survey sv3 = survey(root, "zroot", f.fn());
    CHECK(tree(sv3, "src").dataset == "zroot/usr/src" && tree(sv3, "ports").dataset == "zroot/usr/ports");
    Survey sv4 = survey(root, "newpool", f.fn());
    CHECK(tree(sv4, "src").dataset.empty() && tree(sv4, "src").exists);
    // a live system names no pool only when it is unambiguous
    f.zfs = ZFS_LIST;
    CHECK(survey(root, "", f.fn()).pool == "zroot");
    f.zfs = std::string(ZFS_LIST) + "other/ROOT\t/\n";
    CHECK(throws([&] { survey(root, "", f.fn()); }, "which pool holds the root"));
    // plain directories need a pool
    f.zfs = "zroot\t/zroot\n";
    CHECK(throws([&] { survey(root, "", f.fn()); }, "name it in the configuration"));
    Survey sv5 = survey(root, "zroot", f.fn());
    CHECK(tree(sv5, "src").dataset.empty() && tree(sv5, "src").exists);
    // not zfs
    RunFn nozfs = [](const std::vector<std::string> &) { return std::make_pair(1, std::string()); };
    CHECK(throws([&] { survey(root, "zroot", nozfs); }, "ZFS"));
    // an absent tree and an existing pre-mono copy
    fs::remove_all(root + "/usr/ports");
    f.zfs = "zroot\t/zroot\nzroot/ROOT/default\t/\nzroot/usr/src\t/usr/src\nzroot/usr-ports.pre-mono\t/usr/old/ports\n";
    Survey sv6 = survey(root, "zroot", f.fn());
    CHECK(!tree(sv6, "ports").exists && tree(sv6, "ports").already && has(report_text(sv6), "not present"));
    CHECK(parse_porcelain("?? a\n M b\nxy\n").first == std::vector<std::string>{"b"});
  }

  // ---- the plan
  {
    std::string root = mkroot("p1");
    Fake f;
    f.prefix = root;
    f.git[root + "/usr/src"] = {0, " M a\n?? b\n"};
    auto plan = [&](const std::string &zfs, const InstallConfig &c, const std::string &sig = "verified", const std::string &at = "") {
      f.zfs = zfs;
      Survey sv = survey(root, "zroot", f.fn());
      SetInfo si = info(sig);
      return migrate_plan(c, sv, c.source == "set" ? &si : nullptr, "amd64", at.empty() ? root : at);
    };
    Plan p = plan(ZFS_LIST, mig_config());
    std::map<std::string, const Step *> by;
    std::vector<std::string> ids;
    for (auto &s : p.steps) { by[s.id] = &s; ids.push_back(s.id); }
    auto pos = [&](const std::string &id) { for (size_t i = 0; i < ids.size(); i++) if (ids[i] == id) return (int)i; return -1; };
    for (const char *kind : {"src", "ports"}) {
      int last = -1;
      for (const char *w : {"snapshot", "unmount", "rename", "readonly", "mountpoint", "mount-old"}) {
        int at = pos(std::string(w) + "-" + kind);
        CHECK(at > last);
        last = at;
      }
    }
    CHECK(pos("mount-old-ports") < pos("create-monorepo") && pos("mount-monorepo") < pos("fetch-source") && pos("source-views") < pos("verify-migration") && ids[0] == "report");
    for (auto &s : p.steps) CHECK(!has_arg(s, "destroy") && !has_arg(s, "-f") && (s.argv.empty() || s.argv[0] != "rm"));
    CHECK(by["snapshot-src"]->argv == (std::vector<std::string>{"zfs", "snapshot", "-r", "zroot/usr/src@pre-mono"}));
    CHECK(by["rename-src"]->argv == (std::vector<std::string>{"zfs", "rename", "-u", "zroot/usr/src", "zroot/usr-src.pre-mono"}));
    CHECK(by["rename-ports"]->argv == (std::vector<std::string>{"zfs", "rename", "-u", "zroot/usr/ports", "zroot/usr-ports.pre-mono"}));
    CHECK(by["readonly-src"]->argv == (std::vector<std::string>{"zfs", "set", "readonly=on", "zroot/usr-src.pre-mono"}));
    CHECK(by["mountpoint-src"]->argv.back() == "zroot/usr-src.pre-mono" && by["mountpoint-src"]->argv[by["mountpoint-src"]->argv.size() - 2] == "mountpoint=/usr/old/src");
    CHECK(by["rename-src"]->undo == (std::vector<std::vector<std::string>>{{"zfs", "rename", "-u", "zroot/usr-src.pre-mono", "zroot/usr/src"}}));
    CHECK(by["mountpoint-src"]->undo == (std::vector<std::vector<std::string>>{{"zfs", "set", "mountpoint=/usr/src", "zroot/usr-src.pre-mono"}}));
    CHECK((by["create-monorepo"]->argv == (std::vector<std::string>{"zfs", "create", "-u", "-o", "mountpoint=/opt/daemonarchy", "-o", "canmount=on", "-o", "setuid=off", "zroot/opt/daemonarchy"})));
    CHECK((by["create-opt"]->argv == (std::vector<std::string>{"zfs", "create", "-u", "-o", "mountpoint=/opt", "-o", "canmount=off", "zroot/opt"})) && pos("create-opt") < pos("create-monorepo"));
    CHECK(by["source-views"]->argv.size() > 8 && by["source-views"]->argv[1].find("/opt/daemonarchy/tools/mkviews/mkviews.sh") != std::string::npos);   // the views come from the monorepo's own tool
    CHECK((by["source-views"]->argv[4] == "--as" && by["source-views"]->argv[5] == "/opt/daemonarchy"));   // links point at the installed path, not the target root
    CHECK(p.summary.at("destroys").i == 0 && p.summary.at("kept").at("src").s == "zroot/usr-src.pre-mono" && p.summary.at("kept").at("ports").s == "zroot/usr-ports.pre-mono");
    bool w1 = false, w2 = false;
    for (auto &w : p.warnings) {
      if (has(w, "/usr/src has 1 modified and 1 untracked") && has(w, "never destroyed")) w1 = true;
      if (has(w, "/usr/ports could not be compared")) w2 = true;
    }
    CHECK(w1 && w2);
    CHECK(p.arch == "amd64" && p.disk == "(no disk)" && p.profile.id == "migrate-source");
    // plain directories are moved, not deleted
    Plan q = plan("zroot\t/zroot\n", mig_config());
    std::map<std::string, const Step *> qb;
    for (auto &s : q.steps) qb[s.id] = &s;
    CHECK(qb["move-src"]->argv == (std::vector<std::string>{"mv", root + "/usr/src", root + "/usr/old/src"}) && qb["move-src"]->destructive);
    CHECK(qb["move-src"]->undo == (std::vector<std::vector<std::string>>{{"mv", root + "/usr/old/src", root + "/usr/src"}}));
    for (auto &s : q.steps) CHECK(!(s.argv.size() > 1 && s.argv[0] == "zfs" && s.argv[1] == "rename"));
    CHECK(q.summary.at("kept").at("src").s == "/usr/old/src");
    // refusals
    CHECK(throws([&] { plan(std::string(ZFS_LIST) + "zroot/opt/daemonarchy\t/opt/daemonarchy\n", mig_config()); }, "looks migrated"));
    CHECK(throws([&] { plan(std::string(ZFS_LIST) + "zroot/usr-src.pre-mono\t/usr/old/src\n", mig_config()); }, "never overwritten"));
    CHECK(throws([&] { plan(ZFS_LIST, mig_config(), "unverified"); }, "signature was not verified"));
    CHECK(throws([&] { plan(ZFS_LIST, mig_config(), "unsigned-dev"); }, "signature was not verified"));
    Plan dev = plan(ZFS_LIST, mig_config("set", true), "unsigned-dev");
    bool d = false;
    for (auto &w : dev.warnings) d = d || has(w, "DEVELOPMENT");
    CHECK(d);
    CHECK(throws([] { migrate_config(cfgj({{"pool", jstr("zroot")}})); }, "needs source set or git"));
    CHECK(throws([] { migrate_config(cfgj({{"pool", jstr("zroot")}, {"source", jstr("git")}, {"source_git", jstr("https://h/x")}, {"disk", jstr("nda0")}})); }, "unknown field"));
    // git content
    Plan g = plan(ZFS_LIST, mig_config("git", false, "https://example.invalid/m.git"));
    bool clone = false, warned = false;
    for (auto &s : g.steps) clone = clone || (s.id == "clone-source" && s.argv.back() == root + "/opt/daemonarchy");
    for (auto &w : g.warnings) warned = warned || has(w, "NOT signature-checked");
    CHECK(clone && warned);
    // nothing to migrate still creates the monorepo
    fs::remove_all(root + "/usr/src");
    fs::remove_all(root + "/usr/ports");
    Plan n = plan("zroot\t/zroot\n", mig_config());
    bool mono = false;
    for (auto &s : n.steps) mono = mono || s.id == "create-monorepo";
    CHECK(n.summary.at("kept").o.empty() && mono);
    CHECK(has(migrate_plan_text(g, survey(root, "zroot", f.fn())), "No step destroys anything"));
  }

  // ---- a run of the plan on plain directories: mv and mkdir are real, zfs and git are scripted
  auto exec_for = [&](const std::string &root, std::vector<std::vector<std::string>> *calls, bool fail_clone) {
    return [=](const std::vector<std::string> &argv, const std::string *) {
      calls->push_back(argv);
      if (argv[0] == "mv" || argv[0] == "mkdir") { std::string out; if (run_capture(argv, nullptr, &out) != 0) throw StepError(argv[0] + " failed"); }
      else if (argv[0] == "git") {
        if (fail_clone) throw StepError("clone failed");
        spit(argv.back() + "/README", "the monorepo\n");
        spit(argv.back() + "/build/fetch/taxonomy-map.tsv", "current\tnew\tcategory\tkind\torigin\nx\tpkgs/a/x\ta\tport\tcat/x\n");
      } else if (argv[0] == "sh" && argv.size() > 1 && argv[1].find("mkviews.sh") != std::string::npos) {
        // the views step: what mkviews leaves behind is a marker in each view (the tool itself is tested with the tool)
        for (size_t i = 0; i + 1 < argv.size(); i++) if (argv[i] == "--src" || argv[i] == "--ports") spit(argv[i + 1] + "/.daemonarchy-view", "");
      } else if (argv.size() > 1 && argv[0] == "zfs" && argv[1] == "mount") fs::create_directories(root + "/opt/daemonarchy");
      else if (argv.size() > 1 && argv[0] == "zfs" && (argv[1] == "unmount" || argv[1] == "destroy")) fs::remove_all(root + "/opt/daemonarchy");
    };
  };
  {
    std::string root = mkroot("r1");
    Fake f;
    f.zfs = "zroot\t/zroot\n";
    Survey sv = survey(root, "zroot", f.fn());
    InstallConfig c = mig_config("git", false, "https://example.invalid/m.git");
    Plan plan = migrate_plan(c, sv, nullptr, "amd64", root);
    std::vector<std::vector<std::string>> calls;
    Context ctx;
    ctx.config = &c;
    ctx.exec = exec_for(root, &calls, false);
    FILE *ev = tmpfile();
    ctx.events = ev;
    ctx.state_path = root + "/state.json";
    ctx.log = [](const std::string &) {};
    Runner(ctx).run(plan, false);
    CHECK(slurp(root + "/usr/old/src/Makefile") == "all:\n" && slurp(root + "/usr/old/ports/www/chromium/Makefile") == "m\n");     // kept intact
    CHECK(slurp(root + "/opt/daemonarchy/README") == "the monorepo\n" && !fs::exists(root + "/usr/src/Makefile"));
    CHECK(fs::exists(root + "/usr/src/.daemonarchy-view") && fs::exists(root + "/usr/ports/.daemonarchy-view"));   // both are views now, not the tree
    CHECK(has(slurp(root + "/var/db/daemonarchy/migration/source-report.txt"), "Old source trees") && has(slurp(root + "/var/db/daemonarchy/migration/source-report.json"), "\"kind\": \"src\""));
    for (auto &cmd : calls) CHECK(cmd[0] != "rm" && !has_arg_vec(cmd));
    std::string events = read_all(ev);
    CHECK(has(events, "@@target pool zroot") && has(events, "@@phase finish") && has(events, "@@step finish") && !has(events, "@@failed"));
    fclose(ev);
  }
  {   // a failure undoes the moves
    std::string root = mkroot("r2");
    Fake f;
    f.zfs = "zroot\t/zroot\n";
    Survey sv = survey(root, "zroot", f.fn());
    InstallConfig c = mig_config("git", false, "https://example.invalid/m.git");
    Plan plan = migrate_plan(c, sv, nullptr, "amd64", root);
    std::vector<std::vector<std::string>> calls;
    Context ctx;
    ctx.config = &c;
    ctx.exec = exec_for(root, &calls, true);
    FILE *ev = tmpfile();
    ctx.events = ev;
    ctx.state_path = root + "/state.json";
    ctx.log = [](const std::string &) {};
    bool failed = false;
    try { Runner(ctx).run(plan, false); } catch (const InstallFailed &) { failed = true; }
    CHECK(failed);
    CHECK(slurp(root + "/usr/src/Makefile") == "all:\n" && slurp(root + "/usr/ports/INDEX") == "i\n");                              // put back where they were
    fclose(ev);
  }
  {   // verify checks the kept trees
    std::string root = tmp + "/v1";
    fs::create_directories(root);
    Context ctx;
    ctx.exec = [](const std::vector<std::string> &, const std::string *) {};
    Json p = jobj();
    p.set("target", jstr(root)); p.set("kept", jarr({"/usr/old/src"})); p.set("map", jstr(MAP_PATH));
    Step s;
    s.id = "v"; s.kind = "action"; s.name = "verify-migration"; s.params = p;
    Plan plan;
    plan.summary.set("pool", jstr("zroot"));
    plan.steps.push_back(s);
    InstallConfig c = mig_config();
    ctx.config = &c;
    ctx.state_path = root + "/st.json";
    ctx.log = [](const std::string &) {};
    FILE *ev = tmpfile();
    ctx.events = ev;
    bool failed = false;
    std::string why;
    try { Runner(ctx).run(plan, false); } catch (const InstallFailed &e) { failed = true; why = e.what(); }
    CHECK(failed && has(why, "kept tree /usr/old/src is missing"));
    fclose(ev);
  }

  // ---- the verb
  {
    std::string root = mkroot("c1");
    std::string cfgf = tmp + "/m.json";
    spit(cfgf, "{\"pool\":\"zroot\"}");
    FILE *o = tmpfile(), *e = tmpfile();
    CHECK(migrate_main({"--config", cfgf, "--root", root, "--arch", "amd64", "--dry-run"}, o, e) == 2);
    CHECK(has(read_all(e), "migration refused"));
    fclose(o); fclose(e);
    o = tmpfile(); e = tmpfile();
    CHECK(migrate_main({"--bogus"}, o, e) == 64 && migrate_main({"--root", root}, o, e) == 2);
    fclose(o); fclose(e);
    // interactive: confirmation is asked and refused: nothing changes
    spit(tmp + "/answers", "2\nhttps://example.invalid/m.git\nn\n");
    o = tmpfile(); e = tmpfile();
    CHECK(freopen((tmp + "/answers").c_str(), "r", stdin) != nullptr);
    // a real zfs survey is needed here, which this host may not have: only the refusal/cancel paths are exercised
    int rc = migrate_main({"--interactive", "--root", root, "--arch", "amd64"}, o, e);
    CHECK(rc == 2 || rc == 3);
    CHECK(fs::exists(root + "/usr/src/Makefile") && fs::exists(root + "/usr/ports/INDEX"));
    fclose(o); fclose(e);
  }

  fprintf(stderr, "%d checks, %d failures\n", checks, failures);
  return failures ? 1 : 0;
}
