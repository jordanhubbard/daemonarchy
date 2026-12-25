// SPDX-License-Identifier: BSD-2-Clause
// make: the thin 1.7 compatibility shim (docs/make-pkg-shims.md).
//
// Translates historical FreeBSD /usr/src and /usr/ports `make` invocations into Bazel builds and staged copies on the single
// Daemonarchy monorepo (/opt/daemonarchy), running each step as a local `farmd` job when `farmd` is active (supporting Ctrl-C
// cancel, Ctrl-] detach and `make attach [ID]`) and falling back to direct execution in single-user/chroot/standalone environments
// where no local farmd socket is present.
//
// Works identically whether invoked inside the monorepo (/opt/daemonarchy/...) or inside the /usr/src and /usr/ports symlink views
// built by tools/mkviews (resolved via .daemonarchy-view without reading Makefiles).
#include <dirent.h>
#include <limits.h>
#include <signal.h>
#include <sys/stat.h>
#include <sys/utsname.h>
#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <regex>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "client.hpp"

using namespace farmd;

namespace {

bool exists(const std::string& p) {
  struct stat st;
  return stat(p.c_str(), &st) == 0;
}

std::string slurp_file(const std::string& p) {
  std::ifstream in(p, std::ios::binary);
  if (!in) return "";
  return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

std::string strip_slashes(std::string s) {
  while (s.size() > 1 && s.back() == '/') s.pop_back();
  return s;
}

std::string join(const std::string& a, const std::string& b) {
  return (a.empty() || a == "/" ? "" : a) + "/" + b;
}

std::string cwd_now() {
  char b[4096];
  return getcwd(b, sizeof b) ? b : ".";
}

std::string flat_name(std::string s) {
  for (char& ch : s) {
    if (ch == '/') ch = '_';
  }
  return s;
}

std::string find_workspace(std::string dir) {
  while (!dir.empty()) {
    if (exists(dir + "/MODULE.bazel") || exists(dir + "/WORKSPACE") || exists(dir + "/WORKSPACE.bazel")) return dir;
    size_t s = dir.rfind('/');
    if (s == std::string::npos) return "";
    if (s == 0) return exists("/MODULE.bazel") ? "/" : "";
    dir = dir.substr(0, s);
  }
  return "";
}

struct Location {
  std::string ws;                        // monorepo root (holds MODULE.bazel)
  std::string exec_dir;                  // directory passed to bazel
  std::string rel;                       // component directory relative to ws ("" at root or category dir)
  std::string view_kind;                 // "", "src", or "ports"
  std::string view_rel;                  // path relative to view root
  std::vector<std::string> sub_pkgs;     // mapped component packages under an intermediate view directory
  std::vector<std::pair<std::string, std::string>> view_entries;  // (view_rel, monorepo_pkg)
};

bool find_view_root(std::string dir, std::string* view_root) {
  while (!dir.empty()) {
    if (exists(dir + "/.daemonarchy-view")) {
      *view_root = dir;
      return true;
    }
    size_t s = dir.rfind('/');
    if (s == std::string::npos) return false;
    if (s == 0) {
      if (exists("/.daemonarchy-view")) {
        *view_root = "/";
        return true;
      }
      return false;
    }
    dir = dir.substr(0, s);
  }
  return false;
}

Location resolve_location(const std::string& cwd) {
  Location loc;
  std::string vroot;
  if (find_view_root(cwd, &vroot)) {
    std::ifstream in(join(vroot, ".daemonarchy-view"));
    std::string line, monorepo;
    while (std::getline(in, line)) {
      if (line.empty() || line[0] == '#') continue;
      if (line.rfind("kind=", 0) == 0) {
        loc.view_kind = line.substr(5);
      } else if (line.rfind("monorepo=", 0) == 0) {
        monorepo = strip_slashes(line.substr(9));
      } else {
        size_t tab = line.find('\t');
        if (tab != std::string::npos) {
          loc.view_entries.emplace_back(line.substr(0, tab), line.substr(tab + 1));
        }
      }
    }
    const char* env_mono = std::getenv("MONOREPO");
    if (env_mono && *env_mono) monorepo = strip_slashes(env_mono);
    loc.ws = monorepo;
    std::string vrel = cwd.size() > vroot.size() ? cwd.substr(vroot.size()) : "";
    while (!vrel.empty() && vrel[0] == '/') vrel.erase(0, 1);
    loc.view_rel = vrel;

    if (vrel.empty()) {
      loc.exec_dir = monorepo.empty() ? cwd : monorepo;
      return loc;
    }
    for (const auto& kv : loc.view_entries) {
      if (kv.first == vrel) {
        loc.rel = kv.second;
        loc.exec_dir = monorepo.empty() ? cwd : join(monorepo, kv.second);
        return loc;
      }
    }
    std::string prefix = vrel + "/";
    std::set<std::string> pkgs;
    for (const auto& kv : loc.view_entries) {
      if (kv.first.rfind(prefix, 0) == 0) pkgs.insert(kv.second);
    }
    // Also inspect direct file symlinks in split directories (e.g. usr.bin/m -> pkgs/x/m, pkgs/y/m).
    if (pkgs.empty() && !monorepo.empty()) {
      if (DIR* d = opendir(cwd.c_str())) {
        char linkbuf[4096];
        while (dirent* e = readdir(d)) {
          std::string full = join(cwd, e->d_name);
          ssize_t n = readlink(full.c_str(), linkbuf, sizeof(linkbuf) - 1);
          if (n > 0) {
            linkbuf[n] = '\0';
            std::string target(linkbuf);
            if (target.rfind(monorepo + "/", 0) == 0) {
              std::string sub = target.substr(monorepo.size() + 1);
              size_t sl = sub.rfind('/');
              if (sl != std::string::npos) {
                std::string pkg_cand = sub.substr(0, sl);
                if (exists(join(monorepo, pkg_cand + "/BUILD.bazel"))) pkgs.insert(pkg_cand);
              }
            }
          }
        }
        closedir(d);
      }
    }
    loc.sub_pkgs.assign(pkgs.begin(), pkgs.end());
    loc.exec_dir = monorepo.empty() ? cwd : monorepo;
    return loc;
  }

  loc.ws = find_workspace(cwd);
  loc.exec_dir = cwd;
  if (!loc.ws.empty() && cwd.size() > loc.ws.size()) {
    loc.rel = cwd.substr(loc.ws.size());
    while (!loc.rel.empty() && loc.rel[0] == '/') loc.rel.erase(0, 1);
  }
  return loc;
}

struct RcHints {
  std::string auto_prefix;   // <ws>/_build when .bazelrc sets --symlink_prefix=/
  std::string auto_config;   // freebsd-amd64 / freebsd-aarch64 on FreeBSD when .bazelrc defines it
};

RcHints inspect_bazelrc(const std::string& ws) {
  RcHints h;
  if (ws.empty() || !exists(ws + "/.bazelrc")) return h;
  std::string rc = slurp_file(ws + "/.bazelrc");
  if (rc.find("--symlink_prefix=/\n") != std::string::npos || rc.find("--symlink_prefix=/\r") != std::string::npos) {
    h.auto_prefix = ws + "/_build";
  }
  const char* env_cfg = std::getenv("DAEMONARCHY_BAZEL_CONFIG");
  if (env_cfg) {
    h.auto_config = env_cfg;   // empty string explicitly disables auto-config
    return h;
  }
#ifdef __FreeBSD__
  struct utsname u{};
  std::string arch = "amd64";
  if (uname(&u) == 0) {
    std::string m = u.machine;
    if (m == "arm64" || m == "aarch64") arch = "aarch64";
  }
  std::string want = "freebsd-" + arch;
  if (rc.find("build:" + want) != std::string::npos) h.auto_config = want;
  else if (rc.find("build:freebsd") != std::string::npos) h.auto_config = "freebsd";
#endif
  return h;
}

struct KernelTarget {
  std::string label;
  std::string out_rel;
};

KernelTarget resolve_kernel(const std::string& ws) {
  if (!ws.empty() && exists(ws + "/pkgs/kernel/core/BUILD.bazel")) {
    return {"//pkgs/kernel/core:kernel", "pkgs/kernel/core/kernel"};
  }
  return {"//sys:kernel", "sys/kernel"};
}

struct ComponentInstall {
  std::string build_target;
  std::string stage_rel;
};

std::string find_world_component(const std::string& ws, const std::string& rel, const std::string& view_rel) {
  std::string world_dir = ws + "/build/nix/world";
  DIR* d = opendir(world_dir.c_str());
  if (!d) return flat_name(view_rel.empty() ? rel : view_rel);
  std::vector<std::string> bzl_files;
  while (dirent* e = readdir(d)) {
    std::string n = e->d_name;
    if (n.rfind("comp_", 0) == 0 && n.size() > 4 && n.substr(n.size() - 4) == ".bzl") bzl_files.push_back(world_dir + "/" + n);
  }
  closedir(d);
  std::sort(bzl_files.begin(), bzl_files.end());

  if (!view_rel.empty()) {
    std::string needle = "\"dir\": \"" + view_rel + "\"";
    for (const auto& f : bzl_files) {
      if (slurp_file(f).find(needle) != std::string::npos) return flat_name(view_rel);
    }
  }
  std::string dir_needle = "\"dir\": \"" + rel + "\"";
  for (const auto& f : bzl_files) {
    if (slurp_file(f).find(dir_needle) != std::string::npos) return flat_name(rel);
  }
  // Reverse-match `"dir": "<old>"` block referencing `"//<rel>:` when run directly in /opt/daemonarchy/pkgs/<cat>/<name>.
  std::string label_needle = "\"//" + rel + ":";
  static const std::regex dir_re("\"dir\"\\s*:\\s*\"([^\"]+)\"");
  for (const auto& f : bzl_files) {
    std::string text = slurp_file(f);
    size_t pos = text.find(label_needle);
    if (pos != std::string::npos) {
      size_t blk = text.rfind("\"dir\"", pos);
      if (blk != std::string::npos) {
        std::string slice = text.substr(blk, pos - blk);
        std::smatch m;
        if (std::regex_search(slice, m, dir_re)) return flat_name(m[1].str());
      }
    }
  }
  return flat_name(rel);
}

ComponentInstall inspect_component(const Location& loc) {
  std::string build_file = loc.ws.empty() ? "" : (loc.ws + "/" + loc.rel + "/BUILD.bazel");
  if (!build_file.empty() && exists(build_file)) {
    std::string body = slurp_file(build_file);
    static const std::regex upstream_re("upstream_build\\s*\\([\\s\\S]*?\\bname\\s*=\\s*\"([^\"]+)\"");
    std::smatch m;
    if (std::regex_search(body, m, upstream_re)) {
      std::string uname = m[1].str();
      return {":" + uname, loc.rel + "/" + uname + ".stage"};
    }
    static const std::regex pkg_re("\\bname\\s*=\\s*\"pkg\"");
    if (std::regex_search(body, pkg_re)) {
      return {":pkg", loc.rel + "/pkg.root"};
    }
  }
  if (!loc.ws.empty() && exists(loc.ws + "/bazel/ports.list")) {
    return {":pkg", loc.rel + "/pkg.root"};
  }
  if (loc.view_kind == "ports") {
    return {":pkg", loc.rel + "/pkg.root"};
  }
  if (!loc.ws.empty() && exists(loc.ws + "/build/nix/world/BUILD.bazel")) {
    std::string comp = find_world_component(loc.ws, loc.rel, loc.view_rel);
    return {"//build/nix/world:" + comp, "build/nix/world/" + comp + "/files"};
  }
  std::string flat = flat_name(loc.rel);
  return {"//nix:" + flat, "nix/" + flat + "/files"};
}

// One step of a target: a job of a kind with arguments (a Bazel verb, a copy, a mkdir).
struct Step {
  std::string kind;
  std::vector<std::string> args;
  std::string kernel_label;
};

struct Options {
  std::string cwd, dest, prefix, jobs, search_key;
  bool keep = false, dry = false, silent = false;
};

Step bz_in(const std::string& exec_dir, const Options& o, const RcHints& rc_hints, const std::string& verb, std::vector<std::string> rest) {
  Step s{"bazel", {exec_dir, verb}, ""};
  if (verb == "build" || verb == "test" || verb == "query") {
    if (!rc_hints.auto_config.empty()) s.args.push_back("--config=" + rc_hints.auto_config);
  }
  if (verb == "build" || verb == "test") {
    if (!o.jobs.empty()) s.args.push_back("--jobs=" + o.jobs);
    if (o.keep) s.args.push_back("--keep_going");
    std::string pfx = o.prefix.empty() ? rc_hints.auto_prefix : o.prefix;
    if (!pfx.empty()) s.args.push_back("--symlink_prefix=" + pfx + "/bazel-");
  }
  for (auto& r : rest) s.args.push_back(r);
  return s;
}

std::vector<Step> copy_tree(const std::string& src, const std::string& dst) {
  return {Step{"mkdir", {"-p", dst}, ""}, Step{"cp", {"-R", src + "/.", dst + "/"}, ""}};
}

bool plan_target(const std::string& t, const Options& o, const Location& loc, const RcHints& rc_hints,
                 std::vector<Step>* out, std::string* msg, int* rc) {
  std::string eff_prefix = o.prefix.empty() ? rc_hints.auto_prefix : o.prefix;
  std::string bindir = (eff_prefix.empty() ? (loc.ws.empty() ? loc.exec_dir : loc.ws) : eff_prefix) + "/bazel-bin";
  std::string dest = o.dest.empty() ? "/" : o.dest;
  *rc = 2;

  auto bz = [&](const std::string& verb, std::vector<std::string> rest) {
    return bz_in(loc.exec_dir, o, rc_hints, verb, std::move(rest));
  };

  // The release builds are farm jobs of their own: `farmctl build world` builds the base manifest on every worker of the farm (docs/release-builds.md).
  if (t == "buildworld" || t == "world") {
    out->push_back(Step{"farmctl", {loc.exec_dir, "build", "world"}, ""});
    return true;
  }
  bool ports_root = loc.view_kind == "ports" && loc.view_rel.empty();
  if (t == "build-all" || (ports_root && (t == "all" || t == "build" || t.empty()))) {   // the poudriere-style "build every port": the everything manifest
    if (t == "build-all" && !ports_root && !(loc.view_kind.empty() && loc.rel.empty())) {
      *msg = "build-all: run it at the top of /usr/ports (or of the monorepo)";
      return false;
    }
    out->push_back(Step{"farmctl", {loc.exec_dir, "build", "ports"}, ""});
    return true;
  }
  if (t == "installworld") {
    *out = copy_tree(bindir + "/world", dest);
    return true;
  }
  if (t == "buildkernel" || t == "installkernel" || t == "kernel") {
    KernelTarget kt = resolve_kernel(loc.ws);
    Step q = bz("query", {kt.label});
    q.kernel_label = kt.label;
    out->push_back(q);
    if (t == "buildkernel" || t == "kernel") {
      out->push_back(bz("build", {kt.label}));
    }
    if (t == "installkernel" || t == "kernel") {
      for (auto& s : copy_tree(bindir + "/" + kt.out_rel, join(dest, "boot/kernel"))) out->push_back(s);
    }
    return true;
  }
  if (t == "obj" || t == "depend" || t == "cleandepend") {
    *msg = t + ": nothing to do under Bazel";
    *rc = 0;
    return true;
  }
  if (t == "clean") {
    out->push_back(bz("clean", {}));
    return true;
  }
  if (t == "cleandir" || t == "distclean") {
    out->push_back(bz("clean", {"--expunge"}));
    return true;
  }
  if (t == "search") {
    if (o.search_key.empty()) {
      *msg = "search: pass key=<pattern> (or run 'pkg search <pattern>')";
      *rc = 1;
      return false;
    }
    std::string q = o.search_key;
    std::transform(q.begin(), q.end(), q.begin(), [](unsigned char c) { return (char)std::tolower(c); });
    size_t hits = 0;
    for (const auto& kv : loc.view_entries) {
      std::string hay = kv.first + " " + kv.second;
      std::string hl = hay;
      std::transform(hl.begin(), hl.end(), hl.begin(), [](unsigned char c) { return (char)std::tolower(c); });
      if (hl.find(q) != std::string::npos) {
        std::printf("%-32s -> //%s\n", kv.first.c_str(), kv.second.c_str());
        hits++;
      }
    }
    *msg = "search: " + std::to_string(hits) + " source entries matched '" + o.search_key + "' (for binary packages: pkg search " + o.search_key + ")";
    *rc = 0;
    return true;
  }
  if (t == "deinstall") {
    *msg = "deinstall: remove installed packages with 'pkg delete <name>' or 'daemonarchy-pkg remove <name>'";
    *rc = 1;
    return false;
  }
  if (t == "all" || t == "build" || t.empty()) {
    if (!loc.sub_pkgs.empty()) {
      std::vector<std::string> labels;
      for (const auto& p : loc.sub_pkgs) labels.push_back("//" + p + ":all");
      out->push_back(bz("build", std::move(labels)));
      return true;
    }
    if (loc.view_kind == "src" && loc.view_rel.empty()) {
      out->push_back(bz("build", {"//:world"}));
      return true;
    }
    out->push_back(bz("build", {":all"}));
    return true;
  }
  if (t == "check" || t == "test") {
    if (!loc.sub_pkgs.empty()) {
      std::vector<std::string> labels;
      for (const auto& p : loc.sub_pkgs) labels.push_back("//" + p + ":all");
      out->push_back(bz("test", std::move(labels)));
      return true;
    }
    out->push_back(bz("test", {":all"}));
    return true;
  }
  if (t == "package" || t == "stage") {
    if (!loc.rel.empty()) {
      ComponentInstall ci = inspect_component(loc);
      if (ci.build_target.rfind(":", 0) == 0) {
        out->push_back(bz("build", {ci.build_target}));
        return true;
      }
    }
    out->push_back(bz("build", {":pkg"}));
    return true;
  }
  if (t == "install" || t == "reinstall") {
    if (loc.ws.empty() || loc.rel.empty()) {
      *msg = t + ": run it in a component or port directory";
      *rc = 1;
      return false;
    }
    if (!dest.empty() && dest[0] == '-') {
      *msg = t + ": invalid DESTDIR " + dest;
      *rc = 2;
      return false;
    }
    ComponentInstall ci = inspect_component(loc);
    out->push_back(bz("build", {ci.build_target}));
    for (auto& s : copy_tree(bindir + "/" + ci.stage_rel, dest)) out->push_back(s);
    return true;
  }
  *msg = t + ": no Bazel equivalent (see docs/make-pkg-shims.md); try 'bazel query' or 'bazel build'";
  return false;
}

int make_exit(int job) { return job == kJobFailed ? 2 : job; }   // make exits 2 when a recipe fails

int run_direct_step(const Step& s) {
  for (const auto& a : s.args) {
    // Preserve cp/mkdir option-injection guard even when running without farmd.
    if ((s.kind == "cp" || s.kind == "mkdir") && !a.empty() && a[0] == '-' && a != "-R" && a != "-p") {
      std::fprintf(stderr, "make: refusing unsafe argument '%s'\n", a.c_str());
      return kJobFailed;
    }
  }
  // farmctl handles Ctrl-C itself (it cancels what it submitted and prints the report): make waits for it.
  void (*old_int)(int) = s.kind == "farmctl" ? signal(SIGINT, SIG_IGN) : SIG_DFL;
  pid_t pid = fork();
  if (pid < 0) return kJobFailed;
  if (pid == 0) {
    std::vector<char*> av;
    std::string prog;
    if (s.kind == "farmctl") {
      signal(SIGINT, SIG_DFL);
      if (chdir(s.args[0].c_str()) != 0) {
        std::perror(("make: cd " + s.args[0]).c_str());
        _exit(126);
      }
      const char* fc = std::getenv("FARMCTL");
      prog = (fc && *fc) ? fc : "farmctl";
      av.push_back(const_cast<char*>(prog.c_str()));
      for (size_t i = 1; i < s.args.size(); i++) av.push_back(const_cast<char*>(s.args[i].c_str()));
    } else if (s.kind == "bazel") {
      if (chdir(s.args[0].c_str()) != 0) {
        std::perror(("make: cd " + s.args[0]).c_str());
        _exit(126);
      }
      const char* bz_env = std::getenv("BAZEL");
      prog = (bz_env && *bz_env) ? bz_env : "bazel";
      av.push_back(const_cast<char*>(prog.c_str()));
      for (size_t i = 1; i < s.args.size(); i++) av.push_back(const_cast<char*>(s.args[i].c_str()));
    } else {
      prog = s.kind == "mkdir" ? "/bin/mkdir" : "/bin/cp";
      av.push_back(const_cast<char*>(prog.c_str()));
      for (const auto& a : s.args) av.push_back(const_cast<char*>(a.c_str()));
    }
    av.push_back(nullptr);
    execvp(prog.c_str(), av.data());
    std::perror(("make: exec " + prog).c_str());
    _exit(127);
  }
  int st = 0;
  while (waitpid(pid, &st, 0) < 0) {}
  if (s.kind == "farmctl") {
    signal(SIGINT, old_int);
    if (WIFEXITED(st) && WEXITSTATUS(st) == 130) return 130;
  }
  if (WIFEXITED(st)) return WEXITSTATUS(st) == 0 ? kJobOk : kJobFailed;
  if (WIFSIGNALED(st) && WTERMSIG(st) == SIGINT) return 130;
  return kJobFailed;
}

}  // namespace

int main(int argc, char** argv) {
  Options o;
  o.cwd = cwd_now();
  std::string detach, attach_id;
  bool attach = false;
  std::vector<std::string> targets;
  for (int i = 1; i < argc; i++) {
    std::string a = argv[i];
    auto say = [&](const std::string& m) { std::fprintf(stderr, "make: %s\n", m.c_str()); };
    if (a == "-C" || (a.rfind("-C", 0) == 0 && a.size() > 2)) {
      std::string d = a == "-C" ? (i + 1 < argc ? argv[++i] : "") : a.substr(2);
      if (d.empty() || chdir(d.c_str()) != 0) { say("cannot change to " + d); return 2; }
      o.cwd = cwd_now();
    } else if (a == "-j") {
      if (i + 1 >= argc) { say("-j needs a number"); return 2; }
      o.jobs = argv[++i];
    } else if (a.rfind("-j", 0) == 0) {
      o.jobs = a.substr(2);
    } else if (a == "-k") {
      o.keep = true;
    } else if (a == "-n") {
      o.dry = true;
    } else if (a == "-s") {
      o.silent = true;
    } else if (a == "-B" || a == "-i") {
      continue;
    } else if (a == "-h" || a == "--help") {
      std::fputs("usage: make [-C dir] [-j N] [-k] [-n] [-s] [DESTDIR=...] [MAKEOBJDIRPREFIX=...] [target...]\n"
                 "  Thin 1.7 shim over Bazel and farmd (works in /opt/daemonarchy, /usr/src, and /usr/ports).\n"
                 "  Targets: all (build), test (check), package (stage), install (reinstall),\n"
                 "           buildworld (world: farmctl build world), build-all (every port: farmctl build ports), installworld, buildkernel, installkernel, kernel,\n"
                 "           clean, cleandir (distclean), search key=<pattern>, attach [ID]\n", stderr);
      return 0;
    } else if (a == "-V" || a == "-v" || a == "-f" || a.rfind("-V", 0) == 0 || a.rfind("-f", 0) == 0) {
      say(a + ": Makefiles are not read and make variables are not evaluated; use bazel directly");
      return 2;
    } else if (a == "--detach-key" && i + 1 < argc) {
      detach = argv[++i];
    } else if (!a.empty() && a[0] == '-') {
      say(a + ": option not supported");
      return 2;
    } else if (a.rfind("DESTDIR=", 0) == 0) {
      o.dest = a.substr(8);
      while (o.dest.size() > 1 && o.dest.back() == '/') o.dest.pop_back();
    } else if (a.rfind("MAKEOBJDIRPREFIX=", 0) == 0) {
      o.prefix = a.substr(17);
    } else if (a.rfind("key=", 0) == 0 || a.rfind("name=", 0) == 0) {
      o.search_key = a.substr(a.find('=') + 1);
    } else if (a.find('=') != std::string::npos) {
      say(a.substr(0, a.find('=')) + ": variable ignored (only DESTDIR and MAKEOBJDIRPREFIX are mapped)");
    } else if (targets.empty() && a == "attach") {
      attach = true;
    } else if (attach && attach_id.empty()) {
      attach_id = a;
    } else {
      targets.push_back(a);
    }
  }

  AttachOptions ao;
  if (!detach.empty() && !parse_detach_key(detach, &ao.detach_key)) {
    std::fprintf(stderr, "make: --detach-key wants ^X, ctrl-X, one character or none\n");
    return 2;
  }

  const char* explicit_ep = std::getenv("FARMD_ENDPOINT");
  const char* force_direct = std::getenv("FARMD_DIRECT");
  const char* custom_bazel = std::getenv("BAZEL");
  bool use_direct = (force_direct && std::string(force_direct) == "1") ||
                    ((!explicit_ep || !*explicit_ep) && ((custom_bazel && *custom_bazel) || !exists("/var/run/farmd/farmd.sock")));

  FarmClient client(default_local_endpoint(), "", 30);

  if (attach) {
    if (attach_id.empty()) attach_id = last_job_id(client, "origin=make");
    if (attach_id.empty()) { std::fprintf(stderr, "make: no make job to attach to\n"); return 2; }
    return make_exit(attach_job(client, attach_id, ao, "make"));
  }

  Location loc = resolve_location(o.cwd);
  RcHints rc_hints = inspect_bazelrc(loc.ws);

  if (targets.empty()) targets.push_back("all");
  for (const auto& t : targets) {
    std::vector<Step> steps;
    std::string msg;
    int rc = 2;
    if (!plan_target(t, o, loc, rc_hints, &steps, &msg, &rc)) {
      std::fprintf(stderr, "make: %s\n", msg.c_str());
      return rc;
    }
    if (!msg.empty()) std::fprintf(stderr, "make: %s\n", msg.c_str());
    for (const auto& s : steps) {
      if (o.dry) {
        std::printf("%s", s.kind.c_str());
        for (size_t k = s.kind == "bazel" || s.kind == "farmctl" ? 1 : 0; k < s.args.size(); k++) std::printf(" %s", s.args[k].c_str());
        std::printf("\n");
        continue;
      }
      if (!o.silent && s.kind == "bazel" && s.kernel_label.empty() && isatty(STDERR_FILENO)) {
        std::fprintf(stderr, "make: shim -> bazel");
        for (size_t k = 1; k < s.args.size(); k++) std::fprintf(stderr, " %s", s.args[k].c_str());
        std::fprintf(stderr, "  (in %s)\n", s.args[0].c_str());
      }
      int jr = kJobOk;
      if (use_direct || s.kind == "farmctl") {
        jr = run_direct_step(s);
      } else {
        Json args = Json::array();
        for (const auto& a : s.args) args.push(a);
        Json spec = Json::object();
        spec["kind"] = s.kind;
        spec["args"] = args;
        Json labels = Json::object();
        labels["origin"] = "make";
        labels["make"] = t;
        labels["cwd"] = o.cwd.substr(0, 250);
        spec["labels"] = labels;
        jr = run_job(client, spec, "", ao, "make");
      }
      if (jr != kJobOk) {
        if (!s.kernel_label.empty() && jr == kJobFailed) {
          std::fprintf(stderr, "make: no kernel target (%s) in this tree yet\n", s.kernel_label.c_str());
          return 1;
        }
        return make_exit(jr);
      }
    }
  }
  return 0;
}
