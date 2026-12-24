#include "pkgcmd.h"

#include <unistd.h>

#include <algorithm>
#include <cstring>
#include <set>

#include "hash.h"
#include "http.h"
#include "layout.h"

namespace dnix {

namespace {
FILE *out_of(const PkgOptions &o) { return o.out ? o.out : stdout; }
FILE *err_of(const PkgOptions &o) { return o.err ? o.err : stderr; }

std::string norm_root(std::string r) {
  while (r.size() > 1 && r.back() == '/') r.pop_back();
  return r == "/" ? std::string() : r;
}

Json jstr(const std::string &s) { Json j; j.type = Json::String; j.s = s; return j; }
Json jnum(int64_t n) { Json j; j.type = Json::Int; j.i = n; return j; }

std::string size_text(int64_t n) {
  const char *u[] = {"B", "KiB", "MiB", "GiB"};
  double v = (double)n;
  int k = 0;
  while (v >= 1024 && k < 3) { v /= 1024; k++; }
  char b[48];
  snprintf(b, sizeof b, k ? "%.1f %s" : "%.0f %s", v, u[k]);
  return b;
}

struct Ctx {
  const PkgOptions &o;
  std::string root;
  RepoConfig cfg;
  Keys keys;
  bool dev = false;
  std::string arch;
  explicit Ctx(const PkgOptions &opt) : o(opt), root(norm_root(opt.root)), cfg(effective_config(opt)) {
    keys = Keys::parse(cfg.keys);
    dev = cfg.allow_unsigned_dev;
    arch = o.arch.empty() ? native_arch() : o.arch;
    if (!cfg.cafile.empty()) set_ca_file(cfg.cafile);
  }
  Catalog catalog(Sources &src) { return read_catalog(src, keys, dev, arch); }
};

void require_privilege(const PkgOptions &o) {
  if (o.root.empty() && geteuid() != 0) throw Error("changing the system needs root (try: doas daemonarchy-pkg ...), or name another --root");
}

PackageOptions package_options(Ctx &c, const std::function<void(const std::string &)> &log) {
  PackageOptions po;
  po.root = c.root;
  po.keys = c.keys;
  po.allow_unsigned_dev = c.dev;
  po.log = log;
  return po;
}

void print_row(FILE *f, const App &a, const std::string &mark) {
  fprintf(f, "%-28s %-10s %-10s %-10s %s\n", a.name.c_str(), a.version.c_str(), a.kind.c_str(), mark.c_str(), a.comment.c_str());
}

std::string mark_of(const std::vector<Installed> &have, const App &a) {
  for (auto &i : have) if (i.name == a.name) return i.set == a.set ? "installed" : "installed " + i.version;
  return "";
}

Json app_json(const App &a, const std::string &mark) {
  Json j; j.type = Json::Object;
  j.set("name", jstr(a.name)); j.set("title", jstr(a.title)); j.set("comment", jstr(a.comment)); j.set("category", jstr(a.category));
  j.set("kind", jstr(a.kind)); j.set("version", jstr(a.version)); j.set("set", jstr(a.set)); j.set("note", jstr(a.note));
  j.set("size", jnum(a.size)); j.set("installed_size", jnum(a.installed_size)); j.set("installed", jstr(mark));
  Json r; r.type = Json::Array;
  for (auto &x : a.requires_) r.a.push_back(jstr(x));
  j.set("requires", r);
  return j;
}

std::vector<Installed> installed_in(const std::string &root) {
  try { return installed_apps(root); } catch (const Error &) { return {}; }
}

void list_out(const PkgOptions &o, const std::vector<const App *> &list, const std::vector<Installed> &have) {
  if (o.json) {
    Json a; a.type = Json::Array;
    for (auto *x : list) a.a.push_back(app_json(*x, mark_of(have, *x)));
    fprintf(out_of(o), "%s\n", a.canonical().c_str());
    return;
  }
  for (auto *x : list) print_row(out_of(o), *x, mark_of(have, *x));
}

// ---- results and events

void event(const PkgOptions &o, const std::string &line) {
  if (!o.events) return;
  fprintf(out_of(o), "%s\n", line.c_str());
  fflush(out_of(o));
}

int result(const PkgOptions &o, const char *status, int code, const std::string &reason, const std::string &detail, const std::string &identity,
           const Plan *plan = nullptr, int generation = 0) {
  Json j; j.type = Json::Object;
  j.set("schema", jstr(kResultSchema)); j.set("status", jstr(status)); j.set("exit", jnum(code));
  if (!reason.empty()) j.set("reason", jstr(reason));
  if (!detail.empty()) j.set("detail", jstr(detail));
  if (!identity.empty()) j.set("identity", jstr(identity));
  if (generation) j.set("generation", jnum(generation));
  if (plan) {
    Json ch; ch.type = Json::Object;
    for (const char *k : {"install", "upgrade", "remove"}) {
      int n = 0;
      for (auto &it : plan->items) if (it.kind == k) n++;
      if (n) ch.set(k, jnum(n));
    }
    j.set("changed", ch);
  }
  if (o.events) event(o, "@@result " + j.canonical());
  else if (code) fprintf(err_of(o), "daemonarchy-pkg: %s\n", detail.empty() ? reason.c_str() : detail.c_str());
  return code;
}

int classify(const std::string &what) {
  if (what.find("no valid signature") != std::string::npos || what.find("signature") != std::string::npos) return kRefusedUnsigned;
  if (what.find("no source delivered") != std::string::npos) return kSourcesFailed;
  return kFailed;
}
}  // namespace

RepoConfig effective_config(const PkgOptions &o) {
  std::string root = norm_root(o.root);
  RepoConfig c = RepoConfig::load(root, o.config, o.strict_config);
  if (!o.sources.empty()) c.sources = o.sources;           // what was named on the command line wins
  for (auto &k : o.keys) c.keys.push_back(k);
  if (o.dev) c.allow_unsigned_dev = true;
  if (!o.cafile.empty()) c.cafile = o.cafile;
  return c;
}

int pkg_search(const PkgOptions &o, const std::vector<std::string> &words) {
  Ctx c(o);
  if (c.cfg.sources.empty()) throw Error("no sources: name one with --from or list them in " + std::string("/") + kReposPath);
  Sources src(c.cfg.sources);
  Catalog cat = c.catalog(src);
  std::string q;
  for (auto &w : words) q += (q.empty() ? "" : " ") + w;
  list_out(o, search_apps(cat, q), installed_in(c.root));
  return kOk;
}

int pkg_list(const PkgOptions &o) {
  Ctx c(o);
  std::vector<Installed> have = installed_in(c.root);
  if (o.installed_only) {
    if (o.json) {
      Json a; a.type = Json::Array;
      for (auto &i : have) { Json x; x.type = Json::Object; x.set("name", jstr(i.name)); x.set("version", jstr(i.version)); x.set("set", jstr(i.set)); a.a.push_back(x); }
      fprintf(out_of(o), "%s\n", a.canonical().c_str());
    } else {
      for (auto &i : have) fprintf(out_of(o), "%-28s %s\n", i.name.c_str(), i.version.c_str());
    }
    return kOk;
  }
  if (c.cfg.sources.empty()) throw Error("no sources: name one with --from or list them in /" + std::string(kReposPath));
  Sources src(c.cfg.sources);
  Catalog cat = c.catalog(src);
  std::vector<const App *> all;
  for (auto &a : cat.apps) all.push_back(&a);
  list_out(o, all, have);
  return kOk;
}

int pkg_info(const PkgOptions &o, const std::string &name) {
  Ctx c(o);
  std::vector<Installed> have = installed_in(c.root);
  const Installed *inst = nullptr;
  for (auto &i : have) if (i.name == name) inst = &i;
  const App *app = nullptr;
  Catalog cat;
  if (!c.cfg.sources.empty()) {
    try {
      Sources src(c.cfg.sources);
      cat = c.catalog(src);
      app = cat.find(name);
    } catch (const Error &e) {
      if (!inst) throw;
      fprintf(err_of(o), "daemonarchy-pkg: the catalog could not be read: %s\n", e.what());
    }
  }
  if (!app && !inst) { fprintf(err_of(o), "daemonarchy-pkg: %s: no such app\n", name.c_str()); return kFailed; }
  if (o.json) {
    Json j = app ? app_json(*app, mark_of(have, *app)) : Json();
    if (!app) { j.type = Json::Object; j.set("name", jstr(name)); j.set("installed", jstr("installed")); }
    if (inst) j.set("installed_version", jstr(inst->version));
    fprintf(out_of(o), "%s\n", j.canonical().c_str());
    return kOk;
  }
  FILE *f = out_of(o);
  fprintf(f, "%s %s  (%s)\n", name.c_str(), app ? app->version.c_str() : inst->version.c_str(), app ? app->kind.c_str() : "installed");
  if (app) {
    if (!app->comment.empty()) fprintf(f, "  %s\n", app->comment.c_str());
    if (!app->note.empty()) fprintf(f, "  %s\n", app->note.c_str());
    for (auto &r : app->requires_) fprintf(f, "  requires %s\n", r.c_str());
    fprintf(f, "  download %s, installed %s\n", size_text(app->size).c_str(), size_text(app->installed_size).c_str());
  }
  if (inst) fprintf(f, "  installed %s%s\n", inst->version.c_str(), app && app->set != inst->set ? " (the catalog has another version)" : "");
  return kOk;
}

int pkg_files(const PkgOptions &o, const std::string &name, bool quiet) {
  std::string root = norm_root(o.root);
  int cur = current_generation(root);
  if (cur <= 0) { fprintf(err_of(o), "pkg: %s: no generation installed\n", name.c_str()); return kFailed; }
  Generation g = read_generation(root, cur);
  const GenSet *found = nullptr;
  std::set<std::string> base_owned;
  for (size_t idx = 0; idx < g.sets.size(); idx++) {
    const auto &s = g.sets[idx];
    std::string nv = s.version.empty() ? s.name : (s.name + "-" + s.version);
    if (s.name == name || nv == name) {
      found = &s;
      break;
    }
    if (idx == 0) {
      for (const auto &b : s.bases) base_owned.insert(b);
    }
  }
  if (!found) { fprintf(err_of(o), "pkg: No package(s) matching %s\n", name.c_str()); return kFailed; }
  std::string store_dir = (root.empty() ? "" : root) + "/nix/store";
  std::set<std::string> paths;
  for (const auto &b : found->bases) {
    if (found != &g.sets[0] && base_owned.count(b)) continue;
    for (const auto &e : package_entries(store_dir, b)) {
      if (e.kind == 'f' || e.kind == 'h' || e.kind == 's') paths.insert("/" + e.dest);
    }
  }
  FILE *f = out_of(o);
  if (!quiet) {
    std::string label = found->version.empty() ? found->name : (found->name + "-" + found->version);
    fprintf(f, "%s:\n", label.c_str());
  }
  for (const auto &p : paths) fprintf(f, quiet ? "%s\n" : "\t%s\n", p.c_str());
  return kOk;
}

int pkg_which(const PkgOptions &o, const std::string &query_path, bool quiet) {
  std::string root = norm_root(o.root);
  std::string rel = query_path;
  if (!root.empty() && rel.rfind(root + "/", 0) == 0) rel.erase(0, root.size() + 1);
  while (!rel.empty() && rel[0] == '/') rel.erase(0, 1);
  if (rel.empty()) return kUsage;

  std::map<std::string, std::string> base_to_pkg;
  int cur = current_generation(root);
  Generation g;
  if (cur > 0) {
    g = read_generation(root, cur);
    for (const auto &s : g.sets) {
      std::string label = s.name.empty() ? "" : (s.version.empty() ? s.name : s.name + "-" + s.version);
      if (label.empty()) continue;
      for (const auto &b : s.bases) base_to_pkg[b] = label;
    }
  }

  std::string owner_base;
  Records rec = read_records(root);
  for (const auto &r : rec.files) {
    if (r.dest == rel) { owner_base = r.base; break; }
  }
  if (owner_base.empty() && cur > 0) {
    std::string store_dir = (root.empty() ? "" : root) + "/nix/store";
    for (const auto &b : g.paths()) {
      try {
        for (const auto &e : package_entries(store_dir, b)) {
          if ((e.kind == 'f' || e.kind == 'h' || e.kind == 's') && e.dest == rel) { owner_base = b; break; }
        }
      } catch (const std::exception &) {}
      if (!owner_base.empty()) break;
    }
  }
  if (owner_base.empty()) {
    if (!quiet) fprintf(err_of(o), "/%s was not found in the database\n", rel.c_str());
    return kFailed;
  }
  std::string pkg = base_to_pkg.count(owner_base) ? base_to_pkg[owner_base]
                    : (is_store_name(owner_base) ? owner_base.substr(33) : owner_base);
  if (quiet) fprintf(out_of(o), "%s\n", pkg.c_str());
  else fprintf(out_of(o), "/%s was installed by package %s\n", rel.c_str(), pkg.c_str());
  return kOk;
}

int pkg_stats(const PkgOptions &o) {
  std::string root = norm_root(o.root);
  int cur = current_generation(root);
  std::vector<int> nums = generation_numbers(root);
  std::vector<Installed> have = installed_in(root);
  Records rec = read_records(root);
  size_t store_paths = 0;
  if (cur > 0) store_paths = read_generation(root, cur).paths().size();
  if (o.json) {
    Json j; j.type = Json::Object;
    j.set("current_generation", jnum(cur));
    j.set("generations", jnum((int64_t)nums.size()));
    j.set("store_paths", jnum((int64_t)store_paths));
    j.set("installed_apps", jnum((int64_t)have.size()));
    j.set("tracked_files", jnum((int64_t)rec.files.size()));
    fprintf(out_of(o), "%s\n", j.canonical().c_str());
    return kOk;
  }
  FILE *f = out_of(o);
  fprintf(f, "Current generation:      %d (of %zu)\n", cur, nums.size());
  fprintf(f, "Active Nix store paths:  %zu\n", store_paths);
  fprintf(f, "Installed applications:  %zu\n", have.size());
  fprintf(f, "Tracked system files:    %zu\n", rec.files.size());
  return kOk;
}

int pkg_repos(const PkgOptions &o) {
  RepoConfig c = effective_config(o);
  if (o.json) {
    fputs(c.text().c_str(), out_of(o));
    return kOk;
  }
  FILE *f = out_of(o);
  for (auto &s : c.sources) fprintf(f, "source %s\n", s.c_str());
  for (auto &k : c.keys) fprintf(f, "key    %s\n", k.substr(0, k.find(':')).c_str());   // the name; the key itself is public but long
  fprintf(f, "unsigned development sets: %s\n", c.allow_unsigned_dev ? "accepted" : "refused");
  if (!c.cafile.empty()) fprintf(f, "trust anchors: %s\n", c.cafile.c_str());
  if (c.sources.empty()) fprintf(f, "no sources are configured\n");
  for (auto &n : c.notes) fprintf(f, "note: %s\n", n.c_str());
  return kOk;
}

int pkg_generations(const PkgOptions &o) {
  std::string root = norm_root(o.root);
  int cur = current_generation(root);
  std::vector<int> nums = generation_numbers(root);
  if (o.json) {
    Json a; a.type = Json::Array;
    for (int n : nums) {
      Generation g = read_generation(root, n);
      Json x; x.type = Json::Object;
      x.set("number", jnum(n)); x.set("current", jnum(n == cur)); x.set("profile", jstr(g.profile));
      Json sets; sets.type = Json::Array;
      for (auto &s : g.sets) { Json y; y.type = Json::Object; y.set("digest", jstr(s.digest)); y.set("name", jstr(s.name)); y.set("version", jstr(s.version)); sets.a.push_back(y); }
      x.set("sets", sets);
      a.a.push_back(x);
    }
    fprintf(out_of(o), "%s\n", a.canonical().c_str());
    return kOk;
  }
  if (nums.empty()) fputs("no generations\n", out_of(o));
  for (int n : nums) {
    Generation g = read_generation(root, n);
    fprintf(out_of(o), "%d%s  %s:", n, n == cur ? " (current)" : "", g.profile.c_str());
    for (auto &s : g.sets) fprintf(out_of(o), " %s", s.name.empty() ? s.digest.substr(0, 12).c_str() : (s.name + "-" + s.version).c_str());
    fputc('\n', out_of(o));
  }
  return kOk;
}

namespace {
// the catalog when the sources can be read; null (with the reason in why) when not
std::unique_ptr<Catalog> try_catalog(Ctx &c, std::unique_ptr<Sources> &src, std::string *why) {
  if (c.cfg.sources.empty()) { *why = "no sources are configured"; return nullptr; }
  try {
    src = std::make_unique<Sources>(c.cfg.sources);
    return std::make_unique<Catalog>(c.catalog(*src));
  } catch (const std::exception &e) {
    *why = e.what();
    return nullptr;
  }
}
}  // namespace

int pkg_plan(const PkgOptions &o, const std::string &action, const std::vector<std::string> &names) {
  Ctx c(o);
  std::unique_ptr<Sources> src;
  std::string why;
  auto cat = try_catalog(c, src, &why);
  if (!cat && action != "remove") { fprintf(err_of(o), "daemonarchy-pkg: %s\n", why.c_str()); return kSourcesFailed; }
  Plan p = make_plan(action, names, cat.get(), c.root);
  if (o.json) fprintf(out_of(o), "%s\n", p.describe().canonical().c_str());
  else fputs(p.text().c_str(), out_of(o));
  return p.problems.empty() || !p.items.empty() ? kOk : kFailed;
}

int pkg_run(const PkgOptions &o, const std::string &action, const std::vector<std::string> &names, const std::string &identity) {
  Ctx c(o);
  require_privilege(o);
  std::unique_ptr<Sources> src;
  std::string why;
  auto cat = try_catalog(c, src, &why);
  if (!cat && action != "remove") return result(o, "failed", kSourcesFailed, "sources", why, "");
  Plan p = make_plan(action, names, cat.get(), c.root);
  if (!identity.empty() && p.identity != identity)
    return result(o, "refused", kRefusedPlan, "plan-changed", "the plan is not the one that was approved; review it again", p.identity);
  if (p.items.empty())
    return identity.empty() && p.problems.empty() ? (fputs("nothing to do\n", out_of(o)), kOk)
                                                  : result(o, "refused", identity.empty() ? kFailed : kRefusedPlan, "nothing-to-do",
                                                           p.problems.empty() ? "nothing to do" : p.problems[0], p.identity);
  if (!o.events) fputs(p.text().c_str(), out_of(o));
  if (o.dry_run) return kOk;
  if (!o.events && !o.yes) {
    if (!isatty(0)) return result(o, "refused", kFailed, "not-confirmed", "not a terminal: say -y to run the plan", p.identity);
    fputs("Proceed? [y/N] ", out_of(o));
    fflush(out_of(o));
    char b[16] = {0};
    if (!fgets(b, sizeof b, stdin) || (b[0] != 'y' && b[0] != 'Y')) return result(o, "refused", kFailed, "not-confirmed", "cancelled", p.identity);
  }
  if (o.events) {
    event(o, "@@phase install");
    int sets = 0;
    for (auto &it : p.items) if (it.kind != "remove") sets++;
    if (sets) {
      Json j; j.type = Json::Object;
      j.set("schema", jstr("daemonarchy/install-plan@1")); j.set("packages", jnum(sets)); j.set("archives", jnum(sets));
      j.set("download_bytes", jnum(p.download_bytes)); j.set("installed_bytes", jnum(std::max<int64_t>(p.installed_bytes, 0)));
      event(o, "@@plan " + j.canonical());
    }
  }
  PackageOptions po = package_options(c, [&](const std::string &m) { fprintf(out_of(o), "%s\n", m.c_str()); fflush(out_of(o)); });
  try {
    if (!src) src = std::make_unique<Sources>(std::vector<std::string>{});   // a removal needs none
    int g = run_plan(po, p, cat.get(), *src);
    if (!o.events) fprintf(out_of(o), "generation %d is current\n", g);
    return result(o, "ok", kOk, "", "", p.identity, &p, g);
  } catch (const std::exception &e) {
    return result(o, classify(e.what()) == kFailed ? "failed" : "refused", classify(e.what()), "run", e.what(), p.identity);
  }
}

int pkg_approve(const PkgOptions &o, const std::string &action, const std::vector<std::string> &names, std::string *identity) {
  Ctx c(o);
  std::unique_ptr<Sources> src;
  std::string why;
  auto cat = try_catalog(c, src, &why);
  if (!cat && action != "remove") { fprintf(err_of(o), "daemonarchy-pkg: %s\n", why.c_str()); return kSourcesFailed; }
  Plan p = make_plan(action, names, cat.get(), c.root);
  if (p.items.empty()) {
    if (p.problems.empty()) { fputs("nothing to do\n", out_of(o)); return kOk; }
    fprintf(err_of(o), "daemonarchy-pkg: %s\n", p.problems[0].c_str());
    return kFailed;
  }
  fputs(p.text().c_str(), out_of(o));
  if (o.dry_run) return kOk;
  if (!o.yes) {
    if (!isatty(0)) { fputs("daemonarchy-pkg: not a terminal: say -y to run the plan\n", err_of(o)); return kFailed; }
    fputs("Proceed? [y/N] ", out_of(o));
    fflush(out_of(o));
    char b[16] = {0};
    if (!fgets(b, sizeof b, stdin) || (b[0] != 'y' && b[0] != 'Y')) { fputs("cancelled\n", err_of(o)); return kFailed; }
  }
  *identity = p.identity;
  return -1;
}

int pkg_rollback(const PkgOptions &o, int to) {
  Ctx c(o);
  require_privilege(o);
  PackageOptions po = package_options(c, [&](const std::string &m) { fprintf(out_of(o), "%s\n", m.c_str()); });
  int g = rollback(po, to);
  fprintf(out_of(o), "generation %d is current\n", g);
  return kOk;
}

int pkg_verify(const PkgOptions &o) {
  std::string root = norm_root(o.root);
  auto problems = verify_records(root, root + "/nix/store");
  for (auto &p : problems) fprintf(out_of(o), "%s\n", p.c_str());
  if (problems.empty()) fputs("ok: the install is whole\n", out_of(o));
  return problems.empty() ? kOk : kFailed;
}

int pkg_gc(const PkgOptions &o, int keep) {
  Ctx c(o);
  require_privilege(o);
  PackageOptions po = package_options(c, [&](const std::string &m) { fprintf(out_of(o), "%s\n", m.c_str()); });
  GcResult r = collect_garbage(po, keep);
  fprintf(out_of(o), "%d generations and %d store paths removed\n", r.generations_removed, r.paths_removed);
  return kOk;
}

}  // namespace dnix
