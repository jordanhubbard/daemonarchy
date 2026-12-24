// daemonarchy-pkg: the command line, the pkg(8) compatible subset (when run as "pkg"), and the privileged helper.
#include <regex>
#include <string.h>
#include <unistd.h>

#include <cstdlib>
#include <string>

#include "pkgcmd.h"

namespace dnix {

namespace {
JobHooks g_hooks;
// Whether a mutating verb goes to farmd: only the running system (no --root) and only when the binary can reach farmd.
bool as_job(const PkgOptions &o) { return g_hooks.submit && (o.root.empty() || g_hooks.any_root); }
int run_job_verb(std::vector<std::string> args) { return g_hooks.submit(args); }

const char *kUsageText =
    "usage: daemonarchy-pkg VERB [options]\n"
    "  search WORDS...          applications matching, best first\n"
    "  list [--installed]       what the sources offer (or what is installed)\n"
    "  info NAME                one application\n"
    "  plan install|remove|upgrade [NAME...]   what a run would do, with its identity\n"
    "  install NAME... | remove NAME... | upgrade [NAME...]   [-y] [-n]\n"
    "  rollback [--to N]        make an earlier generation current again\n"
    "  generations              the generations and their sets\n"
    "  verify                   check the install records\n"
    "  gc [--keep N]            drop old generations and unreferenced store paths (default keep 3)\n"
    "  repos                    the configured sources and trusted keys\n"
    "  attach [ID]              rejoin a running or finished install job (the newest when no ID)\n"
    "  gui                      the window\n"
    "options: --root R  --config FILE  --from SRC (repeatable)  --key K (repeatable)  --arch A  --cafile F\n"
    "         --allow-unsigned-dev  --json  -y  -n\n"
    "Sources and keys default to /etc/daemonarchy/repos.json (keys: the installer's trusted-public-keys). Changing the system needs root.\n";

struct Cli {
  PkgOptions o;
  std::string verb;
  std::vector<std::string> pos;
  int to = 0, keep = 3;
};

bool number(const std::string &s, int *out) {
  if (s.empty() || s.find_first_not_of("0123456789") != std::string::npos || s.size() > 9) return false;
  *out = atoi(s.c_str());
  return true;
}

// returns false on a usage error
bool parse(int argc, char **argv, int first, Cli *c, bool allow_root_opts) {
  for (int i = first; i < argc; i++) {
    std::string a = argv[i], v;
    auto val = [&]() { if (i + 1 >= argc) return false; v = argv[++i]; return true; };
    if (a == "--root") { if (!val() || !allow_root_opts) return false; c->o.root = v; }
    else if (a == "--config") { if (!val() || !allow_root_opts) return false; c->o.config = v; }
    else if (a == "--from") { if (!val()) return false; c->o.sources.push_back(v); }
    else if (a == "--key") { if (!val()) return false; c->o.keys.push_back(v); }
    else if (a == "--arch") { if (!val()) return false; c->o.arch = v; }
    else if (a == "--cafile") { if (!val()) return false; c->o.cafile = v; }
    else if (a == "--to") { if (!val() || !number(v, &c->to)) return false; }
    else if (a == "--keep") { if (!val() || !number(v, &c->keep)) return false; }
    else if (a == "--allow-unsigned-dev") c->o.dev = true;
    else if (a == "--json") c->o.json = true;
    else if (a == "--installed") c->o.installed_only = true;
    else if (a == "-y" || a == "--yes") c->o.yes = true;
    else if (a == "-n" || a == "--dry-run") c->o.dry_run = true;
    else if (a == "--events") c->o.events = true;
    else if (a.size() > 1 && a[0] == '-') return false;
    else c->pos.push_back(a);
  }
  return true;
}

int usage() { return fputs(kUsageText, stderr), kUsage; }

int dispatch(Cli &c) {
  const std::string &v = c.verb;
  auto &p = c.pos;
  try {
    if (v == "search") return pkg_search(c.o, p);
    if (v == "list") return pkg_list(c.o);
    if (v == "info") return p.size() == 1 ? pkg_info(c.o, p[0]) : usage();
    if (v == "repos") return pkg_repos(c.o);
    if (v == "generations") return pkg_generations(c.o);
    if (v == "verify") return pkg_verify(c.o);
    if (v == "attach" && g_hooks.attach) return g_hooks.attach(p.empty() ? "" : p[0]);
    if (v == "rollback") {
      if (as_job(c.o) && !c.o.dry_run) return run_job_verb(c.to > 0 ? std::vector<std::string>{"rollback", std::to_string(c.to)} : std::vector<std::string>{"rollback"});
      return pkg_rollback(c.o, c.to);
    }
    if (v == "gc") {
      if (as_job(c.o) && !c.o.dry_run) return run_job_verb({"gc", std::to_string(c.keep)});
      return pkg_gc(c.o, c.keep);
    }
    if (v == "plan") {
      if (p.empty()) return usage();
      std::string action = p[0];
      p.erase(p.begin());
      return pkg_plan(c.o, action, p);
    }
    if (v == "install" || v == "remove" || v == "upgrade") {
      if (v != "upgrade" && p.empty()) return usage();
      if (as_job(c.o)) {
        std::string id;
        int rc = pkg_approve(c.o, v, p, &id);
        if (rc >= 0) return rc;
        std::vector<std::string> args{v, "--identity", id};
        args.insert(args.end(), p.begin(), p.end());
        return run_job_verb(args);
      }
      return pkg_run(c.o, v, p, "");
    }
    if (v == "gui") {
      execlp("daemonarchy-pkg-gui", "daemonarchy-pkg-gui", (char *)nullptr);
      fputs("daemonarchy-pkg: the window is not installed (daemonarchy-pkg-gui)\n", stderr);
      return kUsage;
    }
  } catch (const std::exception &e) {
    fprintf(stderr, "daemonarchy-pkg: %s\n", e.what());
    return kFailed;
  }
  return usage();
}

// ---- pkg(8) compatibility: the verbs people and scripts type; anything else fails with a clear message
int shim(int argc, char **argv) {
  Cli c;
  bool quiet = false;
  int vflag = 0;
  int i = 1;
  for (; i < argc && argv[i][0] == '-' && argv[i][1]; i++) {   // global options: -r ROOT, -y, -o X=Y, -q, -N, -v/-vv and friends
    std::string a = argv[i];
    if (a == "-r" && i + 1 < argc) c.o.root = argv[++i];
    else if (a == "-o" && i + 1 < argc) i++;                  // pkg options (ABI, REPOS_DIR, ...) mean nothing here
    else if (a == "--arch" && i + 1 < argc) c.o.arch = argv[++i];
    else if (a == "-y") c.o.yes = true;
    else if (a == "-n") c.o.dry_run = true;
    else if (a == "-q") quiet = true;
    else if (a == "-vv") vflag = 2;
    else if (a == "-N" || a == "-4" || a == "-6" || a == "-v") {
      if (a == "-v") vflag = std::max(vflag, 1);
    }
    else if (a == "-h" || a == "--help") {
      fputs("usage: pkg [-r root] [-y] [-n] [-q] <command> [args]\n"
            "  Supported pkg(8) shim commands (backed by daemonarchy-pkg / dnix):\n"
            "    install, delete (remove), upgrade, search, list, info [-e|-l], which,\n"
            "    query, check (verify), autoremove/clean (gc), repos, stats, update, version,\n"
            "    generations, rollback, attach\n"
            "  Native CLI: run `daemonarchy-pkg --help` for declarative plans & generations.\n", stderr);
      return kOk;
    }
    else { fprintf(stderr, "pkg: option %s is not supported by the dnix shim\n", a.c_str()); return kFailed; }
  }
  if (i >= argc) {
    if (vflag >= 2) { c.verb = "repos"; return dispatch(c); }
    if (vflag == 1) { puts("daemonarchy-pkg (dnix) 1"); return kOk; }
    fputs("pkg: a verb is needed (install, delete, upgrade, search, list, info, which, query, check, clean, autoremove, repos, stats, update, version)\n", stderr);
    return kUsage;
  }
  std::string verb = argv[i++];
  std::vector<std::string> rest;
  bool existence = false, list_files = false;
  for (; i < argc; i++) {
    std::string a = argv[i];
    if (a == "-y" || a == "--yes") c.o.yes = true;
    else if (a == "-n" || a == "--dry-run") c.o.dry_run = true;
    else if (a == "-e") existence = true;
    else if (a == "-l") list_files = true;
    else if (a == "-q") quiet = true;
    else if (a == "--json") c.o.json = true;
    else if (a == "-f" || a == "-U" || a == "-a" || a == "-x" || a == "-g" || a == "-i" || a == "-R" || a == "-F" || a == "-d" || a == "-s") continue;
    else if (a == "-r" && i + 1 < argc) c.o.root = argv[++i];
    else if (a == "-o" && i + 1 < argc) i++;
    else rest.push_back(a);
  }
  c.pos = rest;
  if (verb == "help") {
    fputs("pkg is a thin compatibility shim over daemonarchy-pkg (dnix).\n"
          "Try: daemonarchy-pkg search|list|info|plan|install|remove|upgrade|generations|rollback|verify|gc|repos\n", stderr);
    return kOk;
  }
  if (verb == "install") { c.verb = "install"; if (rest.empty()) return usage(); return dispatch(c); }
  if (verb == "delete" || verb == "remove") { c.verb = "remove"; if (rest.empty()) return usage(); return dispatch(c); }
  if (verb == "upgrade") { c.verb = "upgrade"; return dispatch(c); }
  if (verb == "search") { c.verb = "search"; return dispatch(c); }
  if (verb == "list") { c.o.installed_only = true; c.verb = "list"; return dispatch(c); }
  if (verb == "repos") { c.verb = "repos"; return dispatch(c); }
  if (verb == "stats") {
    try { return pkg_stats(c.o); }
    catch (const std::exception &e) { fprintf(stderr, "pkg: %s\n", e.what()); return kFailed; }
  }
  if (verb == "check") { c.verb = "verify"; return dispatch(c); }
  if (verb == "autoremove" || verb == "clean") {
    if (!quiet) fputs("pkg: mapping to `daemonarchy-pkg gc` (drop old generations and unreferenced /nix/store paths)\n", stderr);
    c.verb = "gc";
    return dispatch(c);
  }
  if (verb == "which") {
    if (rest.size() != 1) return usage();
    try { return pkg_which(c.o, rest[0], quiet); }
    catch (const std::exception &e) { fprintf(stderr, "pkg: %s\n", e.what()); return kFailed; }
  }
  if (verb == "gc" || verb == "rollback" || verb == "generations" || verb == "verify") {     // the generation verbs, as the usage text says
    c.verb = verb;
    for (size_t k = 0; k < rest.size(); k++) {
      char *end = nullptr;
      long n = k + 1 < rest.size() ? strtol(rest[k + 1].c_str(), &end, 10) : -1;
      if ((rest[k] == "--keep" && verb == "gc") || (rest[k] == "--to" && verb == "rollback")) {
        if (n < 0 || !end || *end) return usage();
        (verb == "gc" ? c.keep : c.to) = static_cast<int>(n);
        k++;
      } else {
        return usage();
      }
    }
    return dispatch(c);
  }
  if (verb == "attach" && g_hooks.attach) return g_hooks.attach(rest.empty() ? "" : rest[0]);
  if (verb == "update") { fputs("pkg update: nothing to refresh: the catalog is read from the sources each time\n", stderr); return kOk; }
  if (verb == "version") { puts("daemonarchy-pkg (dnix) 1"); return kOk; }
  if (verb == "info") {
    c.o.installed_only = true;
    if (existence) {                                           // pkg info -e NAME: installed or not, by exit status
      if (rest.size() != 1) return usage();
      try {
        for (auto &i2 : installed_apps(c.o.root == "/" ? std::string() : c.o.root)) if (i2.name == rest[0]) return kOk;
      } catch (const std::exception &) {}
      return kFailed;
    }
    if (list_files) {                                          // pkg info -l NAME: installed files of NAME
      if (rest.size() != 1) return usage();
      try { return pkg_files(c.o, rest[0], quiet); }
      catch (const std::exception &e) { fprintf(stderr, "pkg: %s\n", e.what()); return kFailed; }
    }
    if (rest.empty()) { c.verb = "list"; return dispatch(c); }
    c.verb = "info";
    return dispatch(c);
  }
  if (verb == "query") {                                       // pkg query FORMAT NAME: %n %v %n-%v of an installed application
    if (rest.size() != 2) return usage();
    const std::string &fmt = rest[0];
    std::string out;
    for (size_t k = 0; k < fmt.size(); k++) {
      if (fmt[k] == '%' && k + 1 < fmt.size() && (fmt[k + 1] == 'n' || fmt[k + 1] == 'v')) { out += fmt[k + 1] == 'n' ? "\x01" : "\x02"; k++; }
      else if (fmt[k] == '%') { fprintf(stderr, "pkg query: format %s is not supported by the dnix shim (only %%n and %%v)\n", fmt.c_str()); return kFailed; }
      else out += fmt[k];
    }
    try {
      for (auto &i2 : installed_apps(c.o.root == "/" ? std::string() : c.o.root))
        if (i2.name == rest[1]) {
          std::string line;
          for (char ch : out) { if (ch == 1) line += i2.name; else if (ch == 2) line += i2.version; else line += ch; }
          puts(line.c_str());
          return kOk;
        }
    } catch (const std::exception &) {}
    return kFailed;
  }
  fprintf(stderr, "pkg: '%s' is not supported by the dnix shim; daemonarchy-pkg has: search list info install remove upgrade rollback generations verify gc repos\n", verb.c_str());
  return kFailed;
}
}  // namespace

void set_job_hooks(JobHooks h) { g_hooks = std::move(h); }

int pkg_main(int argc, char **argv) {
  std::string self = argv[0];
  self = self.substr(self.find_last_of('/') + 1);
  if (self == "pkg") return shim(argc, argv);
  if (argc < 2 || std::string(argv[1]) == "-h" || std::string(argv[1]) == "--help" || std::string(argv[1]) == "help") return usage();
  Cli c;
  c.verb = argv[1];
  if (!parse(argc, argv, 2, &c, true)) return usage();
  return dispatch(c);
}

int helper_main(int argc, char **argv) {
  Cli c;
  c.o.events = true;
  c.o.yes = true;
  // Only an unprivileged helper (a test) may be pointed at another root or configuration: root never reads what a user names.
  bool privileged = geteuid() == 0;
  c.o.strict_config = privileged;   // root reads only a configuration that root owns
  if (argc < 2) return usage();
  std::string action = argv[1];
  std::string identity;
  std::vector<std::string> names;
  static const std::regex safe("^[A-Za-z0-9][A-Za-z0-9_.+,~-]{0,199}$"), id64("^[0-9a-f]{64}$");
  for (int i = 2; i < argc; i++) {
    std::string a = argv[i];
    if (a == "--identity" && i + 1 < argc) identity = argv[++i];
    else if (a == "--root" && i + 1 < argc && !privileged) c.o.root = argv[++i];
    else if (a == "--config" && i + 1 < argc && !privileged) c.o.config = argv[++i];
    else if (a == "--arch" && i + 1 < argc && !privileged) c.o.arch = argv[++i];
    else if (!a.empty() && a[0] == '-') return usage();
    else if (std::regex_match(a, safe)) names.push_back(a);
    else { fprintf(stderr, "daemonarchy-pkg-helper: refusing the name '%s'\n", a.c_str()); return kUsage; }
  }
  if (action == "refresh") {   // nothing to refresh: the catalog is read from the sources on every run
    Json j; j.type = Json::Object;
    Json s; s.type = Json::String; s.s = kResultSchema;
    j.set("schema", s);
    Json st; st.type = Json::String; st.s = "ok";
    j.set("status", st);
    Json ex; ex.type = Json::Int; ex.i = 0;
    j.set("exit", ex);
    printf("@@result %s\n", j.canonical().c_str());
    return kOk;
  }
  if (action == "rollback" || action == "gc") {   // one optional number: the generation to go back to, or how many to keep
    int n = 0;
    if (names.size() > 1 || (names.size() == 1 && (names[0].size() > 9 || names[0].find_first_not_of("0123456789") != std::string::npos))) return usage();
    if (!names.empty()) n = atoi(names[0].c_str());
    try {
      return action == "rollback" ? pkg_rollback(c.o, n) : pkg_gc(c.o, names.empty() ? 3 : n);
    } catch (const std::exception &e) {
      fprintf(stderr, "daemonarchy-pkg-helper: %s\n", e.what());
      return kFailed;
    }
  }
  if ((action != "install" && action != "remove" && action != "upgrade") || !std::regex_match(identity, id64)) return usage();
  try {
    return pkg_run(c.o, action, names, identity);
  } catch (const std::exception &e) {
    PkgOptions o = c.o;
    Json j; j.type = Json::Object;
    Json s; s.type = Json::String; s.s = kResultSchema; j.set("schema", s);
    Json st; st.type = Json::String; st.s = "failed"; j.set("status", st);
    Json ex; ex.type = Json::Int; ex.i = kFailed; j.set("exit", ex);
    Json d; d.type = Json::String; d.s = e.what(); j.set("detail", d);
    printf("@@result %s\n", j.canonical().c_str());
    return kFailed;
  }
}

}  // namespace dnix
