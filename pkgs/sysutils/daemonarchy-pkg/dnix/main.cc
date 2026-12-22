// dnix: the Nix/DIST-001 package client of Daemonarchy 1.7 (no Python). Reads signed sets from directory sources, installs,
// removes and upgrades them as generations in the installer's system-N-link model, rolls back, and collects garbage.
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "apps.h"
#include "dist.h"
#include "generation.h"
#include "http.h"
#include "layout.h"

using namespace dnix;

namespace {

const char *kUsage =
    "usage: dnix VERB [options]\n"
    "  verify   SET --from SRC... --key K...                      fetch and check everything, write nothing\n"
    "  unpack   SET --from SRC... --store DIR --key K...          rebuild the paths of SET that DIR lacks\n"
    "  install  SET --root R --from SRC... --key K... [--profile P] [--allow-boot]\n"
    "                                                             add a set: new generation = current + SET\n"
    "  remove   SET --root R [--allow-boot]                       new generation without SET\n"
    "  upgrade  OLD NEW --root R --from SRC... --key K...         replace OLD by NEW in one new generation\n"
    "  rollback [--to N] --root R                                 make generation N (default: the previous one) current\n"
    "  list     --root R                                          generations and their sets\n"
    "  info     --root R [--gen N]                                the packages of a generation (default: the current one)\n"
    "  gc       --root R [--keep N]                               drop old generations (default keep 3) and unreferenced store paths\n"
    "  check    --root R                                          verify the install records of R\n"
    "  apps list|search WORDS...|info NAME|install NAME...|remove NAME...|upgrade [NAME...]\n"
    "           [--root R] --from SRC... --key K... [--arch A]    the optional applications of the sources' apps.json\n"
    "A SRC is a directory or an http(s) base URL (https needs a build with TLS; --cafile F names the trust anchors).\n"
    "Keys are public (Nix form name:base64); a set must carry a valid trusted signature\n"
    "(--allow-unsigned-dev accepts an unsigned development set). SET is the 64-hex digest of the set manifest.\n";

struct Args {
  std::string verb, store, root, cafile, arch, profile = "dnix";
  std::vector<std::string> pos, from, keys;
  bool dev = false, boot = false;
  int to = 0, gen = 0, keep = 3;
};

bool parse(int argc, char **argv, Args *a) {
  if (argc < 2) return false;
  a->verb = argv[1];
  for (int i = 2; i < argc; i++) {
    std::string s = argv[i], v;
    auto val = [&]() {
      if (i + 1 >= argc) return false;
      v = argv[++i];
      return true;
    };
    auto num = [&](int *out) {
      if (!val() || v.empty() || v.find_first_not_of("0123456789") != std::string::npos) return false;
      *out = std::stoi(v);
      return true;
    };
    if (s == "--from") { if (!val()) return false; a->from.push_back(v); }
    else if (s == "--key") { if (!val()) return false; a->keys.push_back(v); }
    else if (s == "--store") { if (!val()) return false; a->store = v; }
    else if (s == "--arch") { if (!val()) return false; a->arch = v; }
    else if (s == "--cafile") { if (!val()) return false; a->cafile = v; }
    else if (s == "--root") { if (!val()) return false; a->root = v; }
    else if (s == "--profile") { if (!val()) return false; a->profile = v; }
    else if (s == "--to") { if (!num(&a->to)) return false; }
    else if (s == "--gen") { if (!num(&a->gen)) return false; }
    else if (s == "--keep") { if (!num(&a->keep)) return false; }
    else if (s == "--allow-unsigned-dev") a->dev = true;
    else if (s == "--allow-boot") a->boot = true;
    else if (s.rfind("--", 0) != 0) a->pos.push_back(s);
    else return false;
  }
  return true;
}

int usage() { return fputs(kUsage, stderr), 2; }

int apps(const Args &a, PackageOptions &o, Sources &src) {
  if (a.pos.empty()) return usage();
  std::string sub = a.pos[0];
  std::vector<std::string> names(a.pos.begin() + 1, a.pos.end());
  Catalog c = read_catalog(src, o.keys, a.dev, a.arch.empty() ? native_arch() : a.arch);
  if (sub == "list" || sub == "search" || sub == "info") {
    std::vector<Installed> have = a.root.empty() ? std::vector<Installed>() : installed_apps(a.root);
    auto mark = [&](const App &x) {
      for (auto &i : have) if (i.name == x.name) return i.set == x.set ? std::string("installed") : "installed " + i.version;
      return std::string();
    };
    if (sub == "info") {
      if (names.size() != 1) return usage();
      const App *x = c.find(names[0]);
      if (!x) throw Error(names[0] + ": no such app in the catalog");
      printf("%s %s  (%s)\n  %s\n  set %s\n", x->name.c_str(), x->version.c_str(), x->kind.c_str(), x->comment.c_str(), x->set.c_str());
      if (!x->note.empty()) printf("  %s\n", x->note.c_str());
      for (auto &r : x->requires_) printf("  requires %s\n", r.c_str());
      printf("  download %lld bytes, installed %lld bytes  %s\n", (long long)x->size, (long long)x->installed_size, mark(*x).c_str());
      return 0;
    }
    std::string q;
    for (auto &n : names) q += (q.empty() ? "" : " ") + n;
    std::vector<const App *> list;
    if (sub == "search") list = search_apps(c, q);
    else for (auto &x : c.apps) list.push_back(&x);
    for (auto *x : list) printf("%-28s %-10s %-10s %-10s %s\n", x->name.c_str(), x->version.c_str(), x->kind.c_str(), mark(*x).c_str(), x->comment.c_str());
    return 0;
  }
  if (a.root.empty()) return usage();
  int n = 0;
  if (sub == "install") { if (names.empty()) return usage(); n = install_apps(o, c, names, src); }
  else if (sub == "remove") { if (names.empty()) return usage(); n = remove_apps(o, c, names); }
  else if (sub == "upgrade") n = upgrade_apps(o, c, names, src);
  else return usage();
  if (n) printf("generation %d is current\n", n);
  else puts("nothing to do");
  return 0;
}

int run(const Args &a) {
  auto log = [](const std::string &m) { printf("%s\n", m.c_str()); };
  const std::string &v = a.verb;
  if (v == "check") {
    if (a.root.empty()) return usage();
    auto problems = verify_records(a.root, a.root + "/nix/store");
    for (auto &p : problems) printf("%s\n", p.c_str());
    if (problems.empty()) puts("ok: the install is whole");
    return problems.empty() ? 0 : 1;
  }
  if (v == "list" || v == "info") {
    if (a.root.empty()) return usage();
    int cur = current_generation(a.root);
    if (v == "list") {
      auto nums = generation_numbers(a.root);
      if (nums.empty()) puts("no generations");
      for (int n : nums) {
        Generation g = read_generation(a.root, n);
        printf("%d%s  profile %s  %zu packages  sets:", n, n == cur ? " (current)" : "", g.profile.c_str(), g.paths().size());
        for (auto &s : g.sets) printf(" %s", s.digest.substr(0, 12).c_str());
        puts("");
      }
      return 0;
    }
    int n = a.gen ? a.gen : cur;
    if (!n) throw Error("nothing is installed");
    Generation g = read_generation(a.root, n);
    printf("generation %d%s  profile %s  %s\n", n, n == cur ? " (current)" : "", g.profile.c_str(), g.target.c_str());
    for (auto &s : g.sets) {
      printf("set %s\n", s.digest.c_str());
      for (auto &b : s.bases) printf("  %s\n", b.c_str());
    }
    return 0;
  }
  PackageOptions o;
  o.root = a.root;
  o.profile = a.profile;
  o.allow_boot = a.boot;
  o.allow_unsigned_dev = a.dev;
  o.log = log;
  if (v == "rollback") {
    if (a.root.empty()) return usage();
    printf("generation %d is current\n", rollback(o, a.to));
    return 0;
  }
  if (v == "gc") {
    if (a.root.empty()) return usage();
    collect_garbage(o, a.keep);
    return 0;
  }
  if (v == "remove") {
    if (a.root.empty() || a.pos.size() != 1) return usage();
    printf("generation %d is current\n", remove_set(o, a.pos[0]));
    return 0;
  }
  // the rest read sets from sources
  if (a.from.empty()) return usage();
  o.keys = Keys::parse(a.keys);
  if (!a.cafile.empty()) set_ca_file(a.cafile);
  Sources src(a.from);
  if (v == "apps") return apps(a, o, src);
  if (v == "verify" || v == "unpack") {
    if (a.pos.size() != 1 || (v == "unpack" && a.store.empty())) return usage();
    Json set = src.manifest("sets", a.pos[0]);
    std::string status = set_signature_status(set, a.pos[0], o.keys, a.dev);
    if (status == "unverified") throw Error("the set manifest carries no valid signature from a trusted key");
    UnpackResult r = unpack(a.pos[0], src, v == "verify" ? "" : a.store, status == "unsigned-dev" ? nullptr : &o.keys, log);
    printf("set %s: %d paths unpacked, %d already present, %ld chunks, signature %s\n", r.set_name.c_str(), r.paths, r.skipped, r.chunks, status.c_str());
    return 0;
  }
  if (v == "install") {
    if (a.root.empty() || a.pos.size() != 1) return usage();
    printf("generation %d is current\n", install_set(o, a.pos[0], src));
    return 0;
  }
  if (v == "upgrade") {
    if (a.root.empty() || a.pos.size() != 2) return usage();
    printf("generation %d is current\n", upgrade_set(o, a.pos[0], a.pos[1], src));
    return 0;
  }
  return usage();
}

}  // namespace

int main(int argc, char **argv) {
  Args a;
  if (!parse(argc, argv, &a)) return usage();
  try {
    return run(a);
  } catch (const std::exception &e) {
    fprintf(stderr, "dnix: %s\n", e.what());
    return 1;
  }
}
