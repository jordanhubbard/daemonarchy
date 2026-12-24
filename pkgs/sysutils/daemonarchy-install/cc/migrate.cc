#include "migrate.h"

#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <fstream>
#include <map>
#include <memory>
#include <set>
#include <sstream>

#include "pkgs/sysutils/daemonarchy-pkg/dnix/hash.h"
#include "apply.h"
#include "frontend.h"
#include "interview.h"
#include "plan.h"

namespace dinst {
namespace {

struct TreeSpec { const char *kind, *path, *pre, *old; };
const TreeSpec TREES[] = {{"src", "/usr/src", "usr-src.pre-mono", "/usr/old/src"}, {"ports", "/usr/ports", "usr-ports.pre-mono", "/usr/old/ports"}};
const char *const REPORT_DIR = "var/db/daemonarchy/migration";
const char *const SNAP = "pre-mono";
constexpr size_t LIST_LIMIT = 200;

std::string rstrip_slash(std::string s) {
  while (!s.empty() && s.back() == '/') s.pop_back();
  return s;
}
bool is_dir(const std::string &p) { struct stat st; return stat(p.c_str(), &st) == 0 && S_ISDIR(st.st_mode); }
std::vector<std::string> list_dir(const std::string &p) {
  std::vector<std::string> out;
  if (DIR *d = opendir(p.c_str())) {
    while (dirent *e = readdir(d)) {
      std::string n = e->d_name;
      if (n != "." && n != "..") out.push_back(n);
    }
    closedir(d);
  }
  std::sort(out.begin(), out.end());
  return out;
}
std::string shell_join(const std::vector<std::string> &argv) {
  std::string out;
  for (auto &a : argv) {
    bool plain = !a.empty() && a.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789@%+=:,./-_") == std::string::npos;
    std::string q = plain ? a : "'";
    if (!plain) {
      for (char c : a) q += c == '\'' ? std::string("'\"'\"'") : std::string(1, c);
      q += "'";
    }
    out += (out.empty() ? "" : " ") + q;
  }
  return out;
}
std::string pad(const std::string &s, size_t n) { return s.size() >= n ? s : s + std::string(n - s.size(), ' '); }
std::string pre_of(const std::string &kind) { for (auto &t : TREES) if (kind == t.kind) return t.pre; return ""; }

// Mount unless mounted: `zfs set mountpoint` and `zfs rename` may already have mounted the dataset (they do on FreeBSD).
std::vector<std::string> mount_if_needed(const std::string &ds) {
  return {"sh", "-c", "if [ \"$(zfs get -H -o value mounted \"$1\")\" != yes ]; then zfs mount \"$1\"; fi", "mount-if-needed", ds};
}

Json tree_json(const Tree &t) {
  Json j = jobj();
  j.set("kind", jstr(t.kind)); j.set("path", jstr(t.path)); j.set("exists", jbool(t.exists)); j.set("dataset", jstr(t.dataset));
  j.set("method", jstr(t.method));
  auto cut = [](const std::vector<std::string> &v) { return jarr(std::vector<std::string>(v.begin(), v.begin() + (long)std::min(v.size(), LIST_LIMIT))); };
  j.set("modified", cut(t.modified)); j.set("untracked", cut(t.untracked));
  j.set("files", jint(t.files)); j.set("digest", jstr(t.digest)); j.set("note", jstr(t.note));
  return j;
}

void scan(const std::string &base, const std::string &dir, dnix::Sha256 &h, int64_t &n) {
  std::vector<std::string> files, dirs;
  for (auto &name : list_dir(dir)) {
    std::string p = dir + "/" + name;
    struct stat st;
    if (stat(p.c_str(), &st) == 0 && S_ISDIR(st.st_mode)) dirs.push_back(name);       // like os.walk: a symbolic link to a directory is listed with the directories
    else files.push_back(name);
  }
  for (auto &f : files) {                                                              // files first, then the sub-directories, as os.walk does
    std::string p = dir + "/" + f, rel = p.substr(base.size() + 1), d;
    struct stat ls;
    if (lstat(p.c_str(), &ls) == 0 && S_ISLNK(ls.st_mode)) {
      char buf[4096];
      ssize_t k = readlink(p.c_str(), buf, sizeof buf);
      d = "link:" + std::string(buf, k < 0 ? 0 : (size_t)k);
    } else {
      FILE *fp = S_ISREG(ls.st_mode) ? fopen(p.c_str(), "rb") : nullptr;
      if (!fp) d = std::string("unreadable:") + (errno == EACCES || errno == EPERM ? "PermissionError" : errno == ENOENT ? "FileNotFoundError" : "OSError");
      else {
        dnix::Sha256 fh;
        char buf[1 << 16];
        size_t k;
        while ((k = fread(buf, 1, sizeof buf, fp)) > 0) fh.update(buf, k);
        fclose(fp);
        d = dnix::hex(fh.finish());
      }
    }
    std::string line = rel + "\t" + d + "\n";
    h.update(line.data(), line.size());
    n++;
  }
  for (auto &d : dirs) {
    std::string p = dir + "/" + d;
    struct stat ls;
    if (lstat(p.c_str(), &ls) == 0 && S_ISLNK(ls.st_mode)) continue;                  // not followed
    scan(base, p, h, n);
  }
}

std::string write_text(const std::string &path, const std::string &data) {
  std::ofstream f(path, std::ios::binary | std::ios::trunc);
  f << data;
  return f ? "" : "cannot write " + path;
}
}  // namespace

std::pair<int, std::string> default_run(const std::vector<std::string> &argv) {
  std::string out;
  int rc = run_capture(argv, nullptr, &out);
  return {rc, out};
}

std::vector<std::pair<std::string, std::string>> zfs_datasets(const RunFn &run) {
  auto r = run({"zfs", "list", "-H", "-t", "filesystem", "-o", "name,mountpoint"});
  if (r.first) throw MigrateError("zfs list failed: is this a ZFS system?");
  std::vector<std::pair<std::string, std::string>> out;
  std::stringstream ss(r.second);
  std::string line;
  while (std::getline(ss, line)) {
    size_t t = line.find('\t');
    if (t == std::string::npos) continue;
    std::string mp = line.substr(t + 1);
    size_t t2 = mp.find('\t');
    if (t2 != std::string::npos) mp = mp.substr(0, t2);
    out.push_back({line.substr(0, t), mp});
  }
  return out;
}

std::pair<std::vector<std::string>, std::vector<std::string>> parse_porcelain(const std::string &text) {
  std::vector<std::string> mod, unt;
  std::stringstream ss(text);
  std::string line;
  while (std::getline(ss, line)) {
    if (line.size() < 4) continue;
    (line.compare(0, 2, "??") == 0 ? unt : mod).push_back(line.substr(3));
  }
  return {mod, unt};
}

std::pair<int64_t, std::string> checksum_scan(const std::string &path) {
  dnix::Sha256 h;
  int64_t n = 0;
  scan(rstrip_slash(path), rstrip_slash(path), h, n);
  return {n, dnix::hex(h.finish())};
}

Survey survey(const std::string &root, const std::string &pool_in, const RunFn &run_in) {
  RunFn run = run_in ? run_in : RunFn(default_run);
  auto ds_all = zfs_datasets(run);
  std::string pre = rstrip_slash(root), pool = pool_in;       // with an altroot, zfs shows every mountpoint under it
  if (pool.empty()) {                  // a live system: the pool that holds the root file system, and only that one
    std::set<std::string> roots;
    for (auto &kv : ds_all) if (kv.second == (pre.empty() ? "/" : pre)) roots.insert(kv.first.substr(0, kv.first.find('/')));
    if (roots.size() != 1) {
      std::string l;
      for (auto &r : roots) l += (l.empty() ? "" : ", ") + r;
      throw MigrateError("cannot tell which pool holds the root file system (" + (l.empty() ? std::string("none") : l) + "): name it in the configuration");
    }
    pool = *roots.begin();
  }
  std::map<std::string, std::string> ds;       // only this pool's datasets are ever considered
  for (auto &kv : ds_all) if (kv.first == pool || kv.first.rfind(pool + "/", 0) == 0) ds[kv.first] = kv.second;
  Survey sv;
  sv.pool = pool;
  for (auto &spec : TREES) {
    Tree t;
    t.kind = spec.kind;
    t.path = spec.path;
    std::string real = pre + spec.path;
    t.exists = is_dir(real) && !list_dir(real).empty();
    for (auto &kv : ds) if (kv.second == pre + spec.path) { t.dataset = kv.first; t.mountpoint = spec.path; }
    if (!t.dataset.empty()) t.exists = true;
    sv.trees.push_back(t);
  }
  for (size_t i = 0; i < sv.trees.size(); i++) {
    Tree &t = sv.trees[i];
    t.already = ds.count(pool + "/" + TREES[i].pre) > 0;
    if (!t.exists) continue;
    std::string real = pre + t.path;
    if (is_dir(real + "/.git")) {
      auto r = run({"git", "-C", real, "status", "--porcelain=v1", "--untracked-files=all"});
      if (r.first == 0) {
        t.method = "git status";
        auto mu = parse_porcelain(r.second);
        t.modified = mu.first;
        t.untracked = mu.second;
        continue;
      }
      t.note = "git status failed; fell back to a checksum scan";
    }
    t.method = "checksum scan";
    auto fs = checksum_scan(real);
    t.files = fs.first;
    t.digest = fs.second;
    t.note = (t.note.empty() ? "" : t.note + "; ") + "no pristine source to compare with: local modifications cannot be told apart; treat the tree as possibly modified";
  }
  sv.has_monorepo_dataset = ds.count(pool + "/" + SOURCE_DATASET) > 0;
  return sv;
}

std::string report_text(const Survey &sv) {
  std::string out = "Old source trees (survey; nothing has been changed):\n";
  for (auto &t : sv.trees) {
    if (!t.exists) { out += "  " + pad(t.path, 10) + " not present\n"; continue; }
    std::string where = t.dataset.empty() ? "plain directory" : "dataset " + t.dataset;
    if (t.already) out += "  " + pad(t.path, 10) + " " + where + ": a pre-mono copy already exists\n";
    if (t.method == "git status") {
      out += "  " + pad(t.path, 10) + " " + where + ": " + std::to_string(t.modified.size()) + " modified, " + std::to_string(t.untracked.size()) + " untracked (git status)\n";
      for (int w = 0; w < 2; w++) {
        const auto &items = w == 0 ? t.modified : t.untracked;
        const char *tag = w == 0 ? "modified" : "untracked";
        for (size_t i = 0; i < items.size() && i < LIST_LIMIT; i++) out += std::string("      ") + tag + " " + items[i] + "\n";
        if (items.size() > LIST_LIMIT) out += "      ... and " + std::to_string(items.size() - LIST_LIMIT) + " more " + tag + "\n";
      }
    } else {
      out += "  " + pad(t.path, 10) + " " + where + ": " + std::to_string(t.files) + " files, checksum " + t.digest.substr(0, 16) + " (" + t.note + ")\n";
    }
  }
  out += "The old trees are kept: snapshot, rename, read-only under /usr/old. Destroying them is a separate, explicit action.\n";
  return out;
}

InstallConfig migrate_config(const Json &data) {
  static const std::set<std::string> allowed = {"format", "pool", "sources", "trusted_keys", "allow_unsigned_dev", "source", "source_set", "source_git"};
  std::vector<std::string> extra;
  for (auto &kv : data.o) if (!allowed.count(kv.first)) extra.push_back(kv.first);
  if (!extra.empty()) throw ConfigError(extra[0] + ": unknown field for a migration");
  Json d = data;
  std::string pool;
  Json rest = jobj();
  for (auto &kv : d.o) {
    if (kv.first == "format") continue;
    if (kv.first == "pool") { pool = kv.second.is(Json::String) ? kv.second.s : ""; continue; }
    rest.set(kv.first, kv.second);
  }
  const Json *src = rest.find("source");
  std::string s = src && src->is(Json::String) ? src->s : "none";
  if (s != "set" && s != "git") throw ConfigError("source: a migration needs source set or git");
  rest.set("disk", jstr("none0"));        // stands in for the disk the install configuration requires; a migration never reads it
  rest.set("profile", jstr("migrate-source"));
  InstallConfig c = parse_config(rest);
  c.pool = pool;
  return c;
}

Plan migrate_plan(const InstallConfig &config, const Survey &sv, const SetInfo *source_info, const std::string &arch, const std::string &root) {
  const std::string &pool = sv.pool;
  if (sv.has_monorepo_dataset) throw MigrateError(pool + "/" + SOURCE_DATASET + " already exists: the machine looks migrated; nothing to do");
  if (config.source == "set" && !source_info) throw MigrateError("source set requested but no source set was resolved");
  if (config.source == "set" && source_info->signature != "verified" && !(source_info->signature == "unsigned-dev" && config.allow_unsigned_dev))
    throw MigrateError("the source set's signature was not verified (" + source_info->signature + ")");
  Plan plan;
  std::vector<std::string> &warnings = plan.warnings;
  if (config.source == "git") warnings.push_back("the monorepo is cloned from " + config.source_git + ": git content is NOT signature-checked");
  if (config.source == "set" && source_info->signature == "unsigned-dev")
    warnings.push_back("DEVELOPMENT: the source set is not signed; accepted only because allow_unsigned_dev is set");
  for (auto &t : sv.trees) {
    if (t.already && t.exists)
      throw MigrateError(t.path + " is still present and " + pool + "/" + pre_of(t.kind) + " exists: resolve this by hand (never overwritten)");
    if (t.exists && t.dirty())
      warnings.push_back(t.path + " has " + std::to_string(t.modified.size()) + " modified and " + std::to_string(t.untracked.size()) +
                         " untracked paths: kept under /usr/old/" + t.kind + ", never destroyed");
    else if (t.exists && t.method == "checksum scan")
      warnings.push_back(t.path + " could not be compared with a pristine source: kept under /usr/old/" + t.kind + ", never destroyed");
  }
  std::vector<Step> &steps = plan.steps;
  auto add = [&](const std::string &id, const std::string &title, const std::string &phase, const std::string &stage) -> Step & {
    steps.emplace_back();
    Step &s = steps.back();
    s.id = id; s.title = title; s.phase = phase; s.stage = stage;
    return s;
  };
  std::string r = rstrip_slash(root);
  {
    Json p = jobj();
    p.set("target", jstr(root)); p.set("text", jstr(report_text(sv)));
    Json arr; arr.type = Json::Array;
    for (auto &t : sv.trees) arr.a.push_back(tree_json(t));
    p.set("survey", arr);
    Step &s = add("report", "Write the survey of the old trees", "disk", "partition");
    s.kind = "action"; s.name = "write-migration-report"; s.params = p;
  }
  for (size_t i = 0; i < sv.trees.size(); i++) {
    const Tree &t = sv.trees[i];
    std::string kind = TREES[i].kind, path = TREES[i].path, old = TREES[i].old;
    if (!t.exists) continue;
    if (!t.dataset.empty()) {
      std::string nw = pool + "/" + TREES[i].pre, snap = t.dataset + "@" + SNAP;
      Step *s = &add("snapshot-" + kind, "Snapshot " + t.dataset + " as @" + SNAP, "disk", "partition");
      s->argv = {"zfs", "snapshot", "-r", snap};
      s->undo = {{"zfs", "destroy", "-r", snap}};
      s = &add("unmount-" + kind, "Unmount " + t.dataset, "disk", "partition");
      s->argv = {"zfs", "unmount", t.dataset};
      s->undo = {mount_if_needed(t.dataset)};
      s->destructive = true;
      s = &add("rename-" + kind, "Rename " + t.dataset + " to " + nw + " (kept, not destroyed)", "disk", "partition");
      s->argv = {"zfs", "rename", "-u", t.dataset, nw};
      s->undo = {{"zfs", "rename", "-u", nw, t.dataset}};
      s->destructive = true;
      s = &add("readonly-" + kind, "Make " + nw + " read-only", "disk", "partition");
      s->argv = {"zfs", "set", "readonly=on", nw};
      s->undo = {{"zfs", "inherit", "readonly", nw}};
      s = &add("mountpoint-" + kind, "Mount " + nw + " at " + old, "disk", "partition");
      s->argv = {"zfs", "set", std::string("mountpoint=") + old, nw};
      s->undo = {{"zfs", "set", "mountpoint=" + t.mountpoint, nw}};
      s = &add("mount-old-" + kind, "Mount " + nw, "disk", "partition");
      s->argv = mount_if_needed(nw);
      s->undo = {{"zfs", "unmount", nw}};
    } else {
      add("mkdir-old-" + kind, "Make /usr/old", "disk", "partition").argv = {"mkdir", "-p", r + "/usr/old"};
      Step &s = add("move-" + kind, "Move " + path + " to " + old + " (kept, not destroyed)", "disk", "partition");
      s.argv = {"mv", r + path, r + old};
      s.undo = {{"mv", r + old, r + path}};
      s.destructive = true;
    }
  }
  std::string mono = pool + "/" + SOURCE_DATASET;
  {
    Step &o = add("create-opt", "Create " + pool + "/" + SOURCE_PARENT + " (the /opt mountpoint, like usr; holds nothing itself)", "disk", "pool");
    o.argv = {"zfs", "create", "-u", "-o", "mountpoint=/opt", "-o", "canmount=off", pool + "/" + SOURCE_PARENT};
    o.undo = {{"zfs", "destroy", pool + "/" + SOURCE_PARENT}};
    Step &s = add("create-monorepo", "Create " + mono + " (mounted at " + SOURCE_MOUNT + ")", "disk", "pool");
    s.argv = {"zfs", "create", "-u", "-o", std::string("mountpoint=") + SOURCE_MOUNT, "-o", "canmount=on", "-o", "setuid=off", mono};
    s.undo = {{"zfs", "destroy", mono}};     // undo of this run's own, still empty dataset
    Step &m = add("mount-monorepo", "Mount " + mono, "disk", "pool");
    m.argv = {"zfs", "mount", mono};
    m.undo = {{"zfs", "unmount", mono}};
  }
  source_steps(config, pool, root, source_info, add);
  {
    std::vector<std::string> kept;
    for (size_t i = 0; i < sv.trees.size(); i++) if (sv.trees[i].exists) kept.push_back(TREES[i].old);
    Json p = jobj();
    p.set("target", jstr(root)); p.set("kept", jarr(kept)); p.set("map", jstr(MAP_PATH));
    Step &s = add("verify-migration", "Check the new tree and the kept trees", "finish", "finish");
    s.kind = "action"; s.name = "verify-migration"; s.params = p;
  }
  Json kept = jobj();
  for (auto &t : sv.trees) if (t.exists) kept.set(t.kind, jstr(t.dataset.empty() ? "/usr/old/" + t.kind : pool + "/" + pre_of(t.kind)));
  plan.summary.set("pool", jstr(pool)); plan.summary.set("source", jstr(config.source)); plan.summary.set("monorepo", jstr(mono));
  plan.summary.set("kept", kept); plan.summary.set("destroys", jint(0)); plan.summary.set("steps", jint((int64_t)steps.size()));
  plan.arch = arch;
  plan.profile.id = "migrate-source";
  plan.profile.title = "Migrate the source trees to the monorepo";
  plan.profile.arch = arch;
  plan.profile.set_digest = std::string(64, '0');
  plan.disk = "(no disk)";
  return plan;
}

std::string migrate_plan_text(const Plan &plan, const Survey &sv) {
  std::string out = report_text(sv) + "\nMigration plan (dry run: nothing has been changed)\n\n";
  for (auto &w : plan.warnings) out += "WARNING: " + w + "\n";
  int n = 0;
  for (auto &s : plan.steps) {
    n++;
    char num[16];
    snprintf(num, sizeof num, "%2d", n);
    out += std::string("  ") + (s.destructive ? "!" : " ") + " " + num + ". " + s.title + "\n";
    out += "         " + (s.kind == "exec" ? shell_join(s.argv) : s.name) + "\n";
  }
  out += "\n! marks a step that renames or moves something that exists now. No step destroys anything.\n";
  return out;
}

int migrate_main(const std::vector<std::string> &args, FILE *out, FILE *err) {
  std::string config_path, root = "/", arch = machine_arch(), events = "-", state = "/tmp/daemonarchy-install-state.json";
  std::vector<std::string> sources, trusted_keys;
  bool interactive = false, bsddialog = false, dry_run = false, resume = false, keep = false;
  for (size_t i = 0; i < args.size(); i++) {
    const std::string &f = args[i];
    auto value = [&]() -> std::string {
      if (i + 1 >= args.size()) throw std::runtime_error(f + " needs a value");
      return args[++i];
    };
    try {
      if (f == "--config") config_path = value();
      else if (f == "--interactive") interactive = true;
      else if (f == "--source") sources.push_back(value());
      else if (f == "--trusted-key") trusted_keys.push_back(value());
      else if (f == "--bsddialog") bsddialog = true;
      else if (f == "--root") root = value();
      else if (f == "--arch") arch = value();
      else if (f == "--events") events = value();
      else if (f == "--state") state = value();
      else if (f == "--dry-run") dry_run = true;
      else if (f == "--resume") resume = true;
      else if (f == "--keep-on-failure") keep = true;
      else { fprintf(err, "migrate-source: unknown argument %s\n", f.c_str()); return 64; }
    } catch (const std::exception &e) {
      fprintf(err, "migrate-source: %s\n", e.what());
      return 64;
    }
  }
  if (arch != "amd64" && arch != "aarch64") { fputs("migrate-source: --arch must be amd64 or aarch64\n", err); return 64; }
  std::unique_ptr<Prompter> prompter;
  try {
    if (interactive == !config_path.empty()) throw ConfigError("give either --config or --interactive");
    Json data;
    if (interactive) {
      if (bsddialog) prompter = std::make_unique<DialogPrompter>();
      else prompter = std::make_unique<PlainPrompter>();
      Survey sv0 = survey(root, "");
      prompter->say(report_text(sv0));
      data = migrate_interview(*prompter, sources, trusted_keys);
      data.set("pool", jstr(sv0.pool));
    } else {
      std::ifstream f(config_path, std::ios::binary);
      if (!f) throw std::runtime_error("cannot read " + config_path);
      std::stringstream ss;
      ss << f.rdbuf();
      data = Json::parse(ss.str());
    }
    InstallConfig config = migrate_config(data);
    const Json *pj = data.find("pool");
    Survey sv = survey(root, pj && pj->is(Json::String) ? pj->s : "");
    config.pool = sv.pool;
    SetInfo info;
    bool have = false;
    if (config.source == "set") {
      Profile p;
      p.id = "migrate-source";
      have = source_info_for(config, p, arch, &info);
    }
    Plan plan = migrate_plan(config, sv, have ? &info : nullptr, arch, root);
    if (dry_run) {
      std::string t = migrate_plan_text(plan, sv);
      fwrite(t.data(), 1, t.size(), out);
      return 0;
    }
    if (prompter) {
      prompter->say(migrate_plan_text(plan, sv));
      if (!prompter->yesno("Rename the old trees aside (nothing is destroyed), put the monorepo at /opt/daemonarchy and make /usr/src and /usr/ports views of it", false)) {
        fputs("migration cancelled: not confirmed; nothing was changed\n", err);
        return 3;
      }
    }
    FILE *ev = events == "-" ? out : fopen(events.c_str(), "a");
    if (!ev) throw std::runtime_error("cannot open " + events);
    Context ctx;
    ctx.config = &config;
    ctx.events = ev;
    ctx.state_path = state;
    ctx.keep_on_failure = keep;
    ctx.log = [err](const std::string &m) { fprintf(err, "%s\n", m.c_str()); };
    int rc = 0;
    try {
      Runner(ctx).run(plan, resume);
    } catch (const InstallFailed &e) {
      fprintf(err, "migration failed: %s\n", e.what());
      if (!e.undo_errors.empty()) {
        std::string l;
        for (size_t i = 0; i < e.undo_errors.size(); i++) l += (i ? "; " : "") + e.undo_errors[i];
        fprintf(err, "could not be undone: %s\n", l.c_str());
      }
      rc = 1;
    }
    if (ev != out) fclose(ev);
    if (rc == 0) {
      std::string k;
      for (auto &kv : plan.summary.at("kept").o) k += (k.empty() ? "" : ", ") + kv.second.s;
      fprintf(err, "migrated: the old trees are kept at %s\n", k.empty() ? "nowhere" : k.c_str());
    }
    return rc;
  } catch (const Cancelled &e) {
    fprintf(err, "migration cancelled: %s\n", e.what());
    return 3;
  } catch (const std::exception &e) {
    fprintf(err, "migration refused: %s\n", e.what());
    return 2;
  }
}

}  // namespace dinst
