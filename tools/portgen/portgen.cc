// SPDX-License-Identifier: BSD-2-Clause
// portgen: see portgen.h.  Ported from the former Python tool; the generated BUILD.bazel text is byte-identical to what that tool wrote.
// Tree hygiene, distfile fetch, patch rewriting, package conversion, and CLI dispatch.
#include "tools/portgen/portgen_internal.h"

#include <fcntl.h>
#include <limits.h>
#include <stdlib.h>
#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <filesystem>
#include <iostream>
#include <map>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace fs = std::filesystem;

namespace portgen {

// ---- processes and the tree -------------------------------------------------------------------------------------------------------
struct Proc { int rc; std::string out, err; };

static Proc run_proc(const Strs& argv, const std::string& cwd) {
  const char* tmp = getenv("TMPDIR");
  std::string dir = tmp && *tmp ? tmp : "/tmp";
  std::string so = dir + "/portgen-o.XXXXXX", se = dir + "/portgen-e.XXXXXX";
  int fo = mkstemp(so.data()), fe = mkstemp(se.data());
  pid_t pid = fork();
  if (pid == 0) {
    dup2(fo, 1);
    dup2(fe, 2);
    close(fo);
    close(fe);
    if (!cwd.empty() && chdir(cwd.c_str()) != 0) _exit(127);
    std::vector<char*> av;
    for (auto& a : argv) av.push_back(const_cast<char*>(a.c_str()));
    av.push_back(nullptr);
    execvp(av[0], av.data());
    _exit(127);
  }
  int st = 0;
  waitpid(pid, &st, 0);
  close(fo);
  close(fe);
  Proc p{WIFEXITED(st) ? WEXITSTATUS(st) : -1, read_bytes(so), read_bytes(se)};
  unlink(so.c_str());
  unlink(se.c_str());
  return p;
}

static bool is_dir_follow(const fs::path& p) {
  std::error_code ec;
  return fs::is_directory(p, ec);
}

template <class F>
static void walk_entries(const std::string& dir, F&& f) {  // os.walk(dir, followlinks=False): every entry, descending into real directories only
  std::error_code ec;
  for (fs::directory_iterator it(dir, fs::directory_options::skip_permission_denied, ec), end;
       !ec && it != end; it.increment(ec)) {
    f(dir, it->path());
    std::error_code e2;
    if (fs::is_directory(it->symlink_status(e2))) walk_entries(it->path().string(), f);
  }
}

static std::string relpath_(const std::string& p, const std::string& base) {
  return fs::path(p).lexically_relative(base).string();
}

Strs drop_git_metadata(const std::string& src) {
  Strs out;
  walk_entries(src, [&](const std::string&, const fs::path& p) {
    std::string n = p.filename().string();
    if (!is_dir_follow(p) && (n == ".gitignore" || n == ".gitattributes" || n == ".gitmodules"))
      out.push_back(relpath_(p.string(), src));
  });
  for (auto& r : out) fs::remove(pjoin(src, r));
  std::sort(out.begin(), out.end());
  return out;
}

Strs drop_odd_names(const std::string& src) {
  Strs out;
  walk_entries(src, [&](const std::string&, const fs::path& p) {
    std::string n = p.filename().string();
    if (is_dir_follow(p)) return;
    bool odd = n.empty() || ends(n, " ");
    for (unsigned char c : n)
      if (c < 0x20 || c > 0x7e) odd = true;
    if (odd) out.push_back(relpath_(p.string(), src));
  });
  for (auto& r : out) fs::remove(pjoin(src, r));
  std::sort(out.begin(), out.end());
  return out;
}

static std::string realpath_(const std::string& p) {
  char buf[PATH_MAX];
  return realpath(p.c_str(), buf) ? std::string(buf) : p;
}

std::vector<std::pair<std::string, std::string>> drop_symlinks(const std::string& src) {
  std::vector<std::pair<std::string, std::string>> out;
  walk_entries(src, [&](const std::string& dp, const fs::path& pth) {
    std::error_code ec;
    if (!fs::is_symlink(fs::symlink_status(pth, ec))) return;
    std::string f = pth.string(), n = pth.filename().string();
    bool drop = is_dir_follow(pth) || !fs::exists(pth, ec);
    if (!drop) {
      std::string rp = realpath_(f), rdp = realpath_(dp);
      drop = starts(rp, rdp + "/" + n) || rdp == rp || rp == "/" || starts(rdp, rp + "/");
    }
    if (drop) out.emplace_back(relpath_(f, src), fs::read_symlink(pth).string());
  });
  for (auto& p : out) fs::remove(pjoin(src, p.first));
  std::sort(out.begin(), out.end());
  return out;
}

// The srcref tool (build/fetch/srcref.cc, C++): $SRCREF, a built binary, or `bazel run` of the target.
static Strs srcref_argv() {
  const char* e = getenv("SRCREF");
  if (e && *e) return {e};
  return {"bazel", "run", "//build/fetch:srcref", "--"};
}

static std::pair<std::string, std::string> fetch(const std::string& name, const std::string& sha,
                                                 const std::string& url, const std::string& distdir) {
  std::string path = pjoin(distdir, name);
  fs::create_directories(dirname_(path));  // a DIST_SUBDIR makes the name "subdir/file"
  if (!(fs::exists(path) && sha256_hex(read_bytes(path)) == sha)) {
    std::string last;
    Strs srcs;
    if (!url.empty()) srcs.push_back(url);
    srcs.push_back(std::string(kDistCache) + name);
    for (auto& u : srcs) {
      Proc p = run_proc({"curl", "-fsSL", "--max-time", "120", "-o", path, u}, "");
      if (p.rc == 0) {
        if (sha256_hex(read_bytes(path)) == sha) return {path, u};
        last = "sha256 mismatch from " + u;
      } else {
        last = u + ": " + strip(p.err);
      }
    }
    throw std::runtime_error("cannot fetch " + name + ": " + last);
  }
  return {path, url.empty() ? std::string(kDistCache) + name : url};
}

static J res_obj(const std::string& origin, const std::string& status, const std::string& reason) {
  J r = J::obj();
  r.set("origin", J::str(origin));
  r.set("status", J::str(status));
  r.set("reason", J::str(reason));
  return r;
}

// A patch with its file names re-based: `strip` leading components removed, then `prefix` put in front.  The importer applies all patches at the root
// of the tree with one strip: a fetched patch (-p1) is made -p0, and a port with WRKSRC_SUBDIR has its patches moved down into that directory.
static std::string rewrite_patch(const std::string& raw, int strip, const std::string& prefix) {
  std::string out;
  for (size_t at = 0; at < raw.size();) {
    size_t nl = raw.find('\n', at);
    std::string l = raw.substr(at, nl == std::string::npos ? std::string::npos : nl - at);
    at = nl == std::string::npos ? raw.size() : nl + 1;
    if (starts(l, "--- ") || starts(l, "+++ ")) {
      size_t tab = l.find('\t');
      std::string path = l.substr(4, tab == std::string::npos ? std::string::npos : tab - 4);
      std::string rest = tab == std::string::npos ? "" : l.substr(tab);
      if (path != "/dev/null") {
        for (int i = 0; i < strip; i++) {
          size_t sl = path.find('/');
          path = sl == std::string::npos ? path : path.substr(sl + 1);
        }
        path = prefix + path;
      }
      l = l.substr(0, 4) + path + rest;
    }
    out += l + "\n";
  }
  return out;
}

// ---- convert helpers --------------------------------------------------------------------------------------------------------------
static std::optional<J> validate_distfiles(Port& port, const std::string& origin,
                                           const std::vector<Port::Patchfile>& pfs) {
  bool unres = false;
  for (const char* n : {"DISTNAME", "WRKSRC", "DISTFILES"})
    if (port.mk.unresolved.count(n)) unres = true;
  auto is_patchfile = [&](const std::string& n) {
    for (auto& f : pfs)
      if (f.name == n) return true;
    return false;
  };
  size_t main_files = 0;
  for (auto& d : port.distinfo)
    if (!ends(d.first, ".asc") && !ends(d.first, ".sig") && !ends(d.first, ".sign") && !is_patchfile(d.first))
      main_files++;
  Strs dfs;
  for (auto& w : port.mk.words("DISTFILES")) {
    std::string f = w.substr(0, w.find(':'));
    if (!is_patchfile(f) && !ends(f, ".asc") && !ends(f, ".sig") && !ends(f, ".sign")) dfs.push_back(f);
  }
  if (unres || !port.mk.get("EXTRACT_CMD").empty() || dfs.size() > 1 || (dfs.size() == 1 && (main_files != 1)))
    return res_obj(origin, "manual", "WRKSRC/DISTFILES/EXTRACT_CMD customised");
  if (main_files > 1) return res_obj(origin, "manual", std::to_string(main_files) + " distfiles");
  return std::nullopt;
}

static std::optional<J> run_srcref_import(Port& port, const Port::Distfile& df,
                                          const std::vector<Port::Patchfile>& pfs,
                                          const std::string& origin, const std::string& dest,
                                          const std::string& full, const Args& args) {
  auto [path, url] = fetch(df.name, df.sha, df.url, args.distdir);
  Strs cmd = srcref_argv();
  for (const char* a : {"import", "--dest"}) cmd.push_back(a);
  for (const std::string& a : Strs{dest, "--url", url, "--sha256", df.sha, "--from-file", path,
                                   "--version", port.version, "--license", port.mk.get("LICENSE"), "--origin", origin})
    cmd.push_back(a);
  std::string pftmp = pjoin(args.distdir, "patchfiles");
  std::string subdir = port.mk.get("WRKSRC_SUBDIR");
  for (auto& pf : pfs) {  // a fetched patch is rewritten to strip 0 (the importer has one strip for all patches) and goes first
    if (pf.url.empty() || pf.sha.empty())
      return res_obj(origin, "manual", "PATCHFILES " + pf.name + " has no fetchable site");
    auto [ppath, purl] = fetch(pf.name, pf.sha, pf.url, args.distdir);
    (void)purl;
    std::string out = rewrite_patch(read_bytes(ppath), pf.strip, subdir.empty() ? "" : subdir + "/");
    fs::create_directories(pftmp);
    write_file(pjoin(pftmp, pf.name), out);
    cmd.push_back("--patch");
    cmd.push_back(pjoin(pftmp, pf.name));
  }
  for (auto& p : port.patches) {
    if (subdir.empty()) {
      cmd.push_back("--patch");
      cmd.push_back(p);
      continue;
    }
    fs::create_directories(pftmp + "/local/" + port.name);
    std::string q = pftmp + "/local/" + port.name + "/" + basename_(p);
    write_file(q, rewrite_patch(read_bytes(p), 0, subdir + "/"));
    cmd.push_back("--patch");
    cmd.push_back(q);
  }
  fs::create_directories(full);
  Proc p = run_proc(cmd, args.tree);
  if (p.rc != 0) return res_obj(origin, "failed", cp_suffix(strip(!p.err.empty() ? p.err : p.out), 300));
  return std::nullopt;
}

static std::vector<std::pair<std::string, std::string>> clean_and_normalize_src(
    const std::string& dest, const std::string& full, const Args& args) {
  Strs gitmeta = drop_git_metadata(pjoin(full, "src"));
  Strs odd = drop_odd_names(pjoin(full, "src"));
  auto links = drop_symlinks(pjoin(full, "src"));
  if (!gitmeta.empty() || !odd.empty() || !links.empty()) {  // recorded in SOURCE.json (links are recreated by the recipe); the digest is refreshed for the tree without them
    J meta = parse_json(read_text(pjoin(full, "SOURCE.json")));
    if (!odd.empty() || !gitmeta.empty()) {
      Strs all = odd;
      all.insert(all.end(), gitmeta.begin(), gitmeta.end());
      std::sort(all.begin(), all.end());
      J a = J::arr();
      for (auto& x : all) a.a.push_back(J::str(x));
      meta.set("dropped_files", a);
    }
    if (!links.empty()) {
      J a = J::arr();
      for (auto& l : links) {
        J pr = J::arr();
        pr.a.push_back(J::str(l.first));
        pr.a.push_back(J::str(l.second));
        a.a.push_back(pr);
      }
      meta.set("dropped_symlinks", a);
    }
    write_file(pjoin(full, "SOURCE.json"), dumps(meta, 1) + "\n");
    Strs ncmd = srcref_argv();
    for (const std::string& a : Strs{"import", "--normalize", dest}) ncmd.push_back(a);
    Proc n = run_proc(ncmd, args.tree);
    if (n.rc != 0) throw std::runtime_error("srcref import --normalize failed: " + strip(n.err));
  }
  return links;
}

J convert(const std::string& origin, Args& args, const Manifest& manifest) {
  static const std::map<std::string, std::string> not_native = {
      {"devel/gmake", "build/ports/toolchain.bzl names //pkgs/devel/gmake:pkg as the build tool of every make-based port wrapper"}};  // legacy port machinery depends on their :pkg target
  auto nn = not_native.find(origin);
  if (nn != not_native.end()) return res_obj(origin, "manual", nn->second);
  Port port(origin, args.ports);
  auto bs = port.build_system();
  std::string system = bs.first, why = bs.second;
  if (!args.system.empty()) system = args.system;
  if (system == "manual") return res_obj(origin, "manual", why);
  const auto& problems = port.hook_shell().problems;
  if (!problems.empty() && !args.ignore_hooks) return res_obj(origin, "manual", cp_prefix(problems[0], 120));
  auto df = port.distfile();
  if (!df) return res_obj(origin, "skip", "no distinfo");
  // a signature next to the archive (.asc) and a group tag (file:source) do not make a second distfile
  // PATCHFILES are fetched patches applied before the port's own: portgen fetches them too (patchfiles())
  auto pfs = port.patchfiles();
  if (auto err = validate_distfiles(port, origin, pfs)) return *err;

  auto mr = manifest.find(origin);
  std::string dest = mr != manifest.end() ? mr->second.at("monorepo_pkg") : "pkgs/" + origin;
  Strs deps, missing;
  std::string text = build_text(port, system, dest, args.tree, manifest, {}, &deps, &missing);
  if (args.deps && !missing.empty() && !args.dry_run) {
    args.seen.insert(origin);
    for (auto& m : missing) {
      auto it = manifest.find(m);
      if (it != manifest.end() && !args.seen.count(m) && it->second.at("disposition") == "unpack_super_source") {
        J sub = convert(m, args, manifest);
        std::cout << dumps(sub) << std::endl;
      }
    }
    text = build_text(port, system, dest, args.tree, manifest, {}, &deps, &missing);
  }
  J res = J::obj();
  res.set("origin", J::str(origin));
  res.set("status", J::str("ok"));
  res.set("hooks", J::num((long long)port.mk.hooks.size()));
  res.set("system", J::str(system));
  res.set("dest", J::str(dest));
  res.set("deps", J::num((long long)deps.size()));
  res.set("missing", J::num((long long)missing.size()));
  res.set("patches", J::num((long long)port.patches.size()));
  res.set("version", J::str(port.version));
  if (args.dry_run) return res;

  std::string full = pjoin(args.tree, dest);
  std::error_code ec;
  if (fs::exists(pjoin(full, "src"))) {
    std::string b = pjoin(full, "BUILD.bazel");
    if (args.force && fs::exists(b) && read_text(b).find(kGeneratedMark) != std::string::npos) {
      fs::remove_all(pjoin(full, "src"));
      fs::remove_all(pjoin(full, "patches"), ec);
      if (fs::exists(pjoin(full, "SOURCE.json"))) fs::remove(pjoin(full, "SOURCE.json"));
    } else {
      return res_obj(origin, "skip", "src already exists");
    }
  }
  if (auto err = run_srcref_import(port, *df, pfs, origin, dest, full, args)) return *err;

  std::string oldb = pjoin(full, "BUILD.bazel");
  if (fs::exists(oldb) && read_text(oldb).find("port(") != std::string::npos) {  // an old wrapper: its leftovers (distinfo, pkg-plist, ...) go with it
    for (const char* lo : {"distinfo", "pkg-descr", "pkg-plist", "pkg-message", "pkg-install", "pkg-deinstall"})
      if (fs::exists(pjoin(full, lo))) fs::remove(pjoin(full, lo));
    fs::remove_all(pjoin(full, "files"), ec);
  }
  if (port.files_used) {  // the files a hook reads through ${FILESDIR}; the patches are already applied to src/
    fs::create_directories(pjoin(full, "files"));
    for (auto& e : fs::directory_iterator(pjoin(port.dir, "files"))) {
      std::string f = e.path().filename().string();
      if (starts(f, "patch-") || starts(f, "extrapatch-")) continue;
      fs::copy(e.path(), pjoin(pjoin(full, "files"), f),
               fs::copy_options::recursive | fs::copy_options::overwrite_existing, ec);
    }
  }
  auto links = clean_and_normalize_src(dest, full, args);
  if (!links.empty()) {
    text = build_text(port, system, dest, args.tree, manifest, links, &deps, &missing);
    res.set("symlinks", J::num((long long)links.size()));
  }
  write_file(pjoin(full, "BUILD.bazel"), text);
  Proc g = run_proc({"git", "-C", args.tree, "ls-files", "--others", "--ignored", "--exclude-standard", dest}, "");
  Strs ign;
  for (auto& x : split_str(g.out, "\n"))
    if (!x.empty()) ign.push_back(x);
  if (!ign.empty()) {
    res.set("status", J::str("ignored-files"));
    res.set("reason", J::str(std::to_string(ign.size()) + " files a .gitignore rule would leave out of the commit, e.g. " + ign[0]));
  }
  return res;
}

// ---- command line -----------------------------------------------------------------------------------------------------------------
static const char* kUsage =
    "usage: portgen [-h] [--ports PORTS] [--tree TREE] [--manifest MANIFEST] [--distdir DISTDIR] [--dry-run]\n"
    "               [--system {cmake,meson,gnu_configure,make}] [--deps] [--force] [--ignore-hooks]\n"
    "               {plan,gen,show} [origins ...]\n";
static const char* kHelp =
    "Convert a FreeBSD port into a native super-source package of the monorepo (MONO-001, monorepo-supersource-architecture.md).\n\n"
    "    portgen plan [--ports DIR] [--manifest FILE] [--tree .]        what is left to convert, by build system, as TSV\n"
    "    portgen gen  ORIGIN... [--ports DIR] [--tree .] [--dry-run]    create pkgs/<category>/<name>/{BUILD.bazel,SOURCE.json,src,patches}\n"
    "    portgen show ORIGIN [--ports DIR]                              what the generator read from the port, without writing anything\n\n"
    "The port's Makefile is read, not run (no make): plain assignments only, `.if` and `.for` blocks are skipped and counted, the common\n"
    "variable modifiers (:tl :tu :S/x/y/) are expanded, and what cannot be expanded is reported, never guessed.  The distfile comes from\n"
    "the upstream URL when it can be derived (GitHub) or from the FreeBSD distfile cache by file name, and its SHA-256 must equal the\n"
    "port's distinfo.  `srcref import` (build/fetch/srcref.cc) unpacks it, applies files/patch-* and records SOURCE.json.  The recipe is chosen\n"
    "from USES: cmake, meson, GNU configure (with or without autoreconf) and plain make are generated; qmake, cargo, go, python, perl,\n"
    "gnome and other ecosystems are reported as \"manual\" with the reason.  Dependencies that already exist in the monorepo become `deps`;\n"
    "the others are listed in a comment.  A generated package is a first draft: the farm build decides.\n\n"
    "options:\n"
    "  --ports DIR       FreeBSD ports checkout (default ~/Src/daemonarchy-ports)\n"
    "  --tree DIR        monorepo root (default: $BUILD_WORKSPACE_DIRECTORY, else the directory above the current one holding MODULE.bazel)\n"
    "  --manifest FILE   docs/roadmap/monorepo-supersource-manifest.tsv of the tree\n"
    "  --distdir DIR     distfile cache (default ~/.cache/portgen/distfiles)\n"
    "  --dry-run         gen: report, write nothing\n"
    "  --system S        for gen of one origin: use this build system whatever USES says (cmake, meson, gnu_configure, make)\n"
    "  --deps            convert the dependencies that are not in the monorepo yet first (those the generator can convert)\n"
    "  --force           regenerate a package this tool generated before (its src, patches and SOURCE.json are removed first)\n"
    "  --ignore-hooks    carry the hooks that translate and leave out the rest (conditionals on flavors, unknown variables), noting them in BUILD.bazel\n";

static std::string default_tree() {
  const char* b = getenv("BUILD_WORKSPACE_DIRECTORY");
  if (b && *b) return b;
  std::error_code ec;
  fs::path p = fs::current_path(ec);
  for (; !p.empty(); p = p.parent_path()) {
    if (fs::exists(p / "MODULE.bazel")) return p.string();
    if (p == p.parent_path()) break;
  }
  return ".";
}

static std::string tsv_field(const std::string& f) {
  if (f.find_first_of("\t\"\n") == std::string::npos) return f;
  return "\"" + replace_all(f, "\"", "\"\"") + "\"";
}

static std::string json_text(const J* j) {
  if (!j) return "";
  if (j->t == J::Str) return j->s;
  if (j->t == J::Int) return std::to_string(j->i);
  return "";
}

// Returns -1 to continue running, or a process exit code (>= 0) on help/error.
static int parse_cli_args(int argc, char** argv, Args& a) {
  a.ports = expanduser("~/Src/daemonarchy-ports");
  a.tree = default_tree();
  a.distdir = expanduser("~/.cache/portgen/distfiles");
  Strs positional;
  const char* valopts[] = {"--ports", "--tree", "--manifest", "--distdir", "--system"};
  const char* flagopts[] = {"--dry-run", "--deps", "--force", "--ignore-hooks", "--help"};
  auto die = [&](const std::string& m) {
    std::cerr << kUsage << "portgen: error: " << m << "\n";
    return 2;
  };
  for (int i = 1; i < argc; i++) {
    std::string s = argv[i];
    if (s == "--") {
      for (i++; i < argc; i++) positional.push_back(argv[i]);
      break;
    }
    if (s == "-h") { std::cout << kUsage << "\n" << kHelp; return 0; }
    if (!starts(s, "--") || s.size() == 2) { positional.push_back(s); continue; }
    std::string key = s, val;
    bool has = false;
    size_t e = s.find('=');
    if (e != std::string::npos) { key = s.substr(0, e); val = s.substr(e + 1); has = true; }
    Strs cand;  // exact match or unique prefix, as argparse does
    for (const char* o : valopts) { if (key == o) { cand = {o}; break; } if (starts(o, key)) cand.push_back(o); }
    for (const char* o : flagopts) { if (key == o) { cand = {o}; break; } if (starts(o, key)) cand.push_back(o); }
    if (cand.size() != 1) return die(cand.empty() ? "unrecognized arguments: " + s : "ambiguous option: " + key);
    const std::string& o = cand[0];
    if (o == "--help") { std::cout << kUsage << "\n" << kHelp; return 0; }
    if (o == "--dry-run") a.dry_run = true;
    else if (o == "--deps") a.deps = true;
    else if (o == "--force") a.force = true;
    else if (o == "--ignore-hooks") a.ignore_hooks = true;
    else {
      if (!has) {
        if (i + 1 >= argc) return die("argument " + o + ": expected one argument");
        val = argv[++i];
      }
      if (o == "--ports") a.ports = val;
      else if (o == "--tree") a.tree = val;
      else if (o == "--manifest") a.manifest = val;
      else if (o == "--distdir") a.distdir = val;
      else {
        if (val != "cmake" && val != "meson" && val != "gnu_configure" && val != "make")
          return die("argument --system: invalid choice: '" + val + "' (choose from 'cmake', 'meson', 'gnu_configure', 'make')");
        a.system = val;
      }
    }
  }
  if (positional.empty()) return die("the following arguments are required: command");
  a.command = positional[0];
  if (a.command != "plan" && a.command != "gen" && a.command != "show")
    return die("argument command: invalid choice: '" + a.command + "' (choose from 'plan', 'gen', 'show')");
  a.origins.assign(positional.begin() + 1, positional.end());
  return -1;
}

static int cmd_show(const Args& a) {
  if (a.origins.empty()) throw std::runtime_error("show needs an origin");
  Port p(a.origins[0], a.ports);
  auto bs = p.build_system();
  J o = J::obj();
  o.set("name", J::str(p.name));
  o.set("version", J::str(p.version));
  J uses = J::arr();
  for (auto& u : p.uses) uses.a.push_back(J::str(u));
  o.set("uses", uses);
  o.set("build_system", J::str(bs.first));
  o.set("why", J::str(bs.second));
  auto df = p.distfile();
  if (df) {
    J d = J::arr();
    d.a = {J::str(df->name), J::str(df->sha), J::str(df->url)};
    o.set("distfile", d);
  } else {
    o.set("distfile", J());
  }
  J pt = J::arr();
  for (auto& x : p.patches) pt.a.push_back(J::str(basename_(x)));
  o.set("patches", pt);
  J un = J::arr();
  for (auto& x : p.mk.unresolved) un.a.push_back(J::str(x));
  o.set("unresolved", un);
  o.set("conditional_blocks_skipped", J::num(p.mk.skipped));
  J hk = J::arr();
  for (auto& x : p.mk.hooks) hk.a.push_back(J::str(x));
  o.set("hooks", hk);
  for (const char* var : {"LIB_DEPENDS", "BUILD_DEPENDS"}) {
    J l = J::arr();
    for (auto& pr : split_deps(p.mk, var)) {
      J t = J::arr();
      t.a = {J::str(pr.first), J::str(pr.second)};
      l.a.push_back(t);
    }
    o.set(var == std::string("LIB_DEPENDS") ? "lib_depends" : "build_depends", l);
  }
  std::cout << dumps(o, 1) << "\n";
  return 0;
}

static int cmd_plan(const Args& a, const Manifest& manifest) {
  std::cout << "origin\tstatus\tsystem\treason\tdeps\tmissing_deps\tpatches\thooks\n";
  for (auto& [origin, r] : manifest) {
    auto row = [&](const char* k) -> const std::string& {
      auto it = r.find(k);
      if (it == r.end()) throw std::runtime_error(std::string("'") + k + "'");
      return it->second;
    };
    if (row("disposition") != "unpack_super_source") continue;
    std::string d = pjoin(a.tree, row("monorepo_pkg")), b = pjoin(d, "BUILD.bazel");
    if (fs::exists(b) && read_text(b).find("upstream_build(") != std::string::npos && fs::is_directory(pjoin(d, "src")))
      continue;
    if (!fs::exists(pjoin(pjoin(a.ports, origin), "Makefile"))) {
      std::cout << tsv_field(origin) << "\tno-port\t\tno Makefile in the ports tree\t\t\t\n";
      continue;
    }
    Args a2 = a;
    a2.dry_run = true;
    J res;
    try { res = convert(origin, a2, manifest); }
    catch (std::exception& e) { res = res_obj(origin, "error", cp_prefix(e.what(), 80)); }
    std::cout << tsv_field(origin) << "\t" << tsv_field(json_text(res.find("status"))) << "\t"
              << tsv_field(json_text(res.find("system"))) << "\t" << tsv_field(json_text(res.find("reason"))) << "\t"
              << json_text(res.find("deps")) << "\t" << json_text(res.find("missing")) << "\t"
              << json_text(res.find("patches")) << "\t" << json_text(res.find("hooks")) << "\n";
  }
  return 0;
}

static int cmd_gen(Args& a, const Manifest& manifest) {
  int rc = 0;
  for (auto& origin : a.origins) {
    J res;
    try { res = convert(origin, a, manifest); }
    catch (std::exception& e) { res = res_obj(origin, "error", e.what()); }
    std::cout << dumps(res) << std::endl;
    std::string st = res.get_str("status");
    if (st == "failed" || st == "error" || st == "ignored-files") rc = 1;
  }
  return rc;
}

int run_main(int argc, char** argv) {
  Args a;
  int early = parse_cli_args(argc, argv, a);
  if (early >= 0) return early;
  try {
    Manifest manifest = load_manifest(
        a.manifest.empty() ? pjoin(a.tree, "docs/roadmap/monorepo-supersource-manifest.tsv") : a.manifest);
    if (a.command == "show") return cmd_show(a);
    if (a.command == "plan") return cmd_plan(a, manifest);
    return cmd_gen(a, manifest);
  } catch (std::exception& e) {
    std::cerr << "portgen: " << e.what() << "\n";
    return 1;
  }
}

}  // namespace portgen
