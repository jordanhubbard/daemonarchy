// SPDX-License-Identifier: BSD-2-Clause
#include "hcc.hpp"

#include <fcntl.h>
#include <errno.h>
#include <limits.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <set>

namespace hcc {

std::vector<std::string> default_deny() {
  return {"/usr/local", "/usr/include", "/usr/lib", "/usr/lib32", "/usr/libdata", "/usr/libexec", "/usr/share", "/usr/X11R6",
          "/usr/pkg", "/lib", "/libexec", "/opt", "/sw", "/nix", "/home/linuxbrew"};
}

std::string normalize(const std::string& path) {
  bool abs = !path.empty() && path[0] == '/';
  std::vector<std::string> parts;
  size_t i = 0;
  while (i <= path.size()) {
    size_t j = path.find('/', i);
    if (j == std::string::npos) j = path.size();
    std::string c = path.substr(i, j - i);
    if (c.empty() || c == ".") {
    } else if (c == "..") {
      if (!parts.empty() && parts.back() != "..") parts.pop_back();
      else if (!abs) parts.push_back(c);
    } else {
      parts.push_back(c);
    }
    i = j + 1;
  }
  std::string out = abs ? "/" : "";
  for (size_t k = 0; k < parts.size(); k++) out += (k ? "/" : "") + parts[k];
  if (out.empty()) out = ".";
  return out;
}

static bool under(const std::string& path, const std::string& prefix) {
  if (path == prefix) return true;
  if (prefix == "/") return !path.empty() && path[0] == '/';
  return path.size() > prefix.size() && path.compare(0, prefix.size(), prefix) == 0 && path[prefix.size()] == '/';
}

bool is_host_path(const Config& cfg, const std::string& path) {
  if (path.empty() || path[0] != '/') return false;
  std::string p = normalize(path);
  // What the rule declared is never the worker's, even if the build tree itself lives below a denied prefix.
  for (const auto* list : {&cfg.isystem, &cfg.cxx_isystem, &cfg.idirafter})
    for (const auto& d : *list)
      if (under(p, normalize(d))) return false;
  if (!cfg.link_sysroot.empty() && under(p, normalize(cfg.link_sysroot))) return false;
  for (const auto& d : cfg.deny)
    if (under(p, normalize(d))) return true;
  return false;
}

std::vector<std::string> split(const std::string& s, char sep) {
  std::vector<std::string> out;
  size_t i = 0;
  while (i <= s.size()) {
    size_t j = s.find(sep, i);
    if (j == std::string::npos) j = s.size();
    if (j > i) out.push_back(s.substr(i, j - i));
    i = j + 1;
  }
  return out;
}

Config config_from_env(const std::function<const char*(const char*)>& get) {
  auto val = [&](const char* k) { const char* v = get(k); return std::string(v ? v : ""); };
  Config c;
  if (!val("DA_HCC_REAL").empty()) c.real = val("DA_HCC_REAL");
  c.real_cxx = val("DA_HCC_REAL_CXX");
  c.pre_args = split(val("DA_HCC_PREARGS"), ':');
  c.isystem = split(val("DA_HCC_ISYSTEM"), ':');
  c.cxx_isystem = split(val("DA_HCC_CXX_ISYSTEM"), ':');
  c.idirafter = split(val("DA_HCC_IDIRAFTER"), ':');
  c.link_sysroot = val("DA_HCC_LINK_SYSROOT");
  c.libpath = val("DA_HCC_LIBPATH");
  c.deny = val("DA_HCC_DENY").empty() ? default_deny() : split(val("DA_HCC_DENY"), ':');
  // DA_HCC_DENY_EXTRA adds to either list: the regression probe (build/tests/hermetic_probe) makes its own stale tree and declares it the worker's.
  for (const auto& d : split(val("DA_HCC_DENY_EXTRA"), ':')) c.deny.push_back(d);
  c.log = val("DA_HCC_LOG");
  return c;
}

namespace {

bool has_suffix(const std::string& s, const char* suf) {
  size_t n = strlen(suf);
  return s.size() >= n && s.compare(s.size() - n, n, suf) == 0;
}

// An operand that names a library or object file: the only kind of absolute path whose removal would change what is linked
// silently, so it is refused instead.
bool is_link_operand(const std::string& a) {
  if (a.empty() || a[0] != '/') return false;
  return has_suffix(a, ".a") || has_suffix(a, ".o") || has_suffix(a, ".lo") || a.find(".so") != std::string::npos ||
         has_suffix(a, ".dylib") || has_suffix(a, ".tbd");
}

// "/usr/lib/libssl.so", "/lib/libm.so.5", "/usr/lib/libz.a" -> "ssl", "m", "z"; empty for anything else (another directory, not a library).
std::string base_lib_name(const std::string& path) {
  size_t slash = path.rfind('/');
  std::string dir = path.substr(0, slash == 0 ? 1 : slash), base = path.substr(slash + 1);
  if (dir != "/usr/lib" && dir != "/lib") return "";
  if (base.compare(0, 3, "lib") != 0) return "";
  size_t so = base.find(".so"), a = base.rfind(".a");
  size_t end = so != std::string::npos ? so : (a != std::string::npos && a + 2 == base.size() ? a : std::string::npos);
  if (end == std::string::npos || end <= 3) return "";
  return base.substr(3, end - 3);
}

// Options whose value is the next argument. Those that name a directory the compiler searches are checked.
const std::set<std::string>& dir_opts() {
  static const std::set<std::string> s = {"-I", "-isystem", "-idirafter", "-iquote", "-L", "-B", "-F", "-iframework", "-isysroot",
                                          "--sysroot", "-cxx-isystem", "-internal-isystem", "-iprefix", "-iwithprefix", "-rpath", "-rpath-link"};
  return s;
}
const std::set<std::string>& file_opts() {
  static const std::set<std::string> s = {"-include", "-imacros", "-include-pch"};
  return s;
}
const std::set<std::string>& value_opts() {
  static const std::set<std::string> s = {"-o", "-MF", "-MT", "-MQ", "-x", "-Xclang", "-Xlinker", "-Xpreprocessor", "-Xassembler", "-z",
                                          "-T", "-target", "-arch", "-D", "-U", "-l", "-mllvm", "-working-directory", "-MJ",
                                          "--target", "-soname", "-version-script", "--version-script",
                                          "-dynamic-linker", "-e", "-u", "-Map", "-fuse-ld"};
  return s;
}

// Prefixes of the attached forms (-I/usr/local/include).
const char* const kAttached[] = {"-isystem", "-idirafter", "-iquote", "-cxx-isystem", "-iframework", "-isysroot", "-I", "-L", "-B", "-F"};

bool compile_only(const std::vector<std::string>& args) {
  for (const auto& a : args)
    if (a == "-c" || a == "-S" || a == "-E" || a == "-M" || a == "-MM" || a == "-fsyntax-only" || a == "-emit-llvm" ||
        a == "-precompile" || a == "-print-search-dirs" || a == "--version" || a == "-dumpmachine" || a == "-###")
      return true;
  return false;
}

// Whether the command line names an input (a file or "-"). /usr/bin/cpp reads standard input without one; clang -E does not.
bool has_input(const std::vector<std::string>& args) {
  for (size_t i = 0; i < args.size(); i++) {
    const std::string& a = args[i];
    if (a == "-") return true;
    if (a.empty() || a[0] == '-') {
      if (dir_opts().count(a) || file_opts().count(a) || value_opts().count(a)) i++;
      continue;
    }
    return true;
  }
  return false;
}

bool is_cxx_prog(const std::string& prog) {
  return prog == "c++" || prog == "g++" || prog == "clang++" || prog.find("++") != std::string::npos;
}

bool wants_cxx(const std::string& prog, const std::vector<std::string>& args) {
  if (is_cxx_prog(prog)) return true;
  for (size_t i = 0; i < args.size(); i++) {
    const std::string& a = args[i];
    if (a == "-x" && i + 1 < args.size() && args[i + 1].compare(0, 3, "c++") == 0) return true;
    if (a.compare(0, 4, "-xc+") == 0) return true;
    if (!a.empty() && a[0] != '-' && (has_suffix(a, ".cc") || has_suffix(a, ".cpp") || has_suffix(a, ".cxx") || has_suffix(a, ".C") ||
                                       has_suffix(a, ".c++") || has_suffix(a, ".hpp") || has_suffix(a, ".mm")))
      return true;
  }
  return false;
}

// -Wl,a,b,c: drops the search paths and rpaths that point at the worker.
std::string filter_wl(const Config& cfg, const std::string& arg, std::vector<std::string>* removed) {
  std::vector<std::string> toks = split(arg.substr(4), ',');
  std::vector<std::string> keep;
  bool changed = false;
  for (size_t i = 0; i < toks.size(); i++) {
    const std::string& t = toks[i];
    if ((t == "-rpath" || t == "-rpath-link" || t == "-L" || t == "--library-path" || t == "-rpath-link") && i + 1 < toks.size()) {
      if (is_host_path(cfg, toks[i + 1])) { removed->push_back(t + " " + toks[i + 1]); changed = true; i++; continue; }
    } else if (t.compare(0, 2, "-L") == 0 && t.size() > 2 && is_host_path(cfg, t.substr(2))) {
      removed->push_back(t); changed = true; continue;
    } else if ((t.compare(0, 8, "-rpath=") == 0 || t.compare(0, 8, "--rpath=") == 0)) {
      std::string v = t.substr(t.find('=') + 1);
      if (is_host_path(cfg, v)) { removed->push_back(t); changed = true; continue; }
    } else if (t.compare(0, 8, "--sysroot=") == 0) {
      if (!cfg.link_sysroot.empty() || is_host_path(cfg, t.substr(10))) { removed->push_back(t); changed = true; continue; }
    }
    keep.push_back(t);
  }
  if (!changed) return arg;
  if (keep.empty()) return "";
  std::string out = "-Wl";
  for (const auto& k : keep) out += "," + k;
  return out;
}

}  // namespace

Rewrite rewrite(const Config& cfg, const std::string& prog, const std::vector<std::string>& args) {
  Rewrite r;
  bool cxx = wants_cxx(prog, args);
  bool link = !compile_only(args);
  bool cpp_prog = prog == "cpp" || prog == "clang-cpp";

  const bool native_cxx_mode = cfg.real_cxx.empty();
  r.argv.push_back(cxx && !cfg.real_cxx.empty() ? cfg.real_cxx : cfg.real);
  for (const auto& p : cfg.pre_args) r.argv.push_back(p);
  if (cxx && native_cxx_mode) r.argv.push_back("--driver-mode=g++");
  if (cpp_prog) r.argv.push_back("-E");
  r.argv.push_back("-Qunused-arguments");
  r.argv.push_back("--no-default-config");  // clang reads <driver>.cfg and /usr/local/etc/clang/*.cfg otherwise
  r.argv.push_back("-nostdinc");
  if (cxx) {
    r.argv.push_back("-nostdinc++");
    for (const auto& d : cfg.cxx_isystem) { r.argv.push_back("-isystem"); r.argv.push_back(d); }
  }
  for (const auto& d : cfg.isystem) { r.argv.push_back("-isystem"); r.argv.push_back(d); }
  for (const auto& d : cfg.idirafter) { r.argv.push_back("-idirafter"); r.argv.push_back(d); }
  if (link && !cfg.link_sysroot.empty()) {
    r.argv.push_back("--sysroot=" + cfg.link_sysroot);
    // The libraries a shared object names (libncursesw.so.9 -> libtinfow.so.9) are found in the sysroot's /lib, not the worker's.
    r.argv.push_back("-Wl,-rpath-link," + cfg.link_sysroot + "/lib:" + cfg.link_sysroot + "/usr/lib");
  }

  bool skip_next = false;  // the previous option took the next argument as its (unchecked) value
  for (size_t i = 0; i < args.size(); i++) {
    const std::string& a = args[i];
    if (skip_next) { skip_next = false; r.argv.push_back(a); continue; }

    // -I dir, -L dir, ...
    if (dir_opts().count(a) && i + 1 < args.size()) {
      if (is_host_path(cfg, args[i + 1])) { r.removed.push_back(a + " " + args[i + 1]); i++; continue; }
      r.argv.push_back(a); r.argv.push_back(args[++i]); continue;
    }
    if (file_opts().count(a) && i + 1 < args.size()) {
      if (is_host_path(cfg, args[i + 1])) { r.error = "refusing " + a + " " + args[i + 1] + ": a file of the worker"; return r; }
      r.argv.push_back(a); r.argv.push_back(args[++i]); continue;
    }
    if (a.compare(0, 4, "-Wl,") == 0) {
      std::string f = filter_wl(cfg, a, &r.removed);
      if (!f.empty()) r.argv.push_back(f);
      continue;
    }
    if (a.compare(0, 10, "--sysroot=") == 0) {
      if (!cfg.link_sysroot.empty() || is_host_path(cfg, a.substr(10))) { r.removed.push_back(a); continue; }
      r.argv.push_back(a); continue;
    }
    bool handled = false;
    for (const char* pfx : kAttached) {
      size_t n = strlen(pfx);
      if (a.size() > n && a.compare(0, n, pfx) == 0) {
        // -isystem is checked before -I, so that "-isystem/x" is not read as "-i" + "system/x".
        std::string v = a.substr(n);
        if (v[0] == '=') v = v.substr(1);
        if (is_host_path(cfg, v)) { r.removed.push_back(a); handled = true; }
        else { r.argv.push_back(a); handled = true; }
        break;
      }
    }
    if (handled) continue;
    if (a.compare(0, 9, "-include") == 0 && a.size() > 9 && is_host_path(cfg, a.substr(9))) {
      r.error = "refusing " + a + ": a file of the worker";
      return r;
    }
    if (value_opts().count(a)) { skip_next = true; r.argv.push_back(a); continue; }
    if (!cfg.link_sysroot.empty() && is_link_operand(a)) {
      // cmake's find_library hands the linker the worker's /usr/lib/libssl.so. The sysroot holds the same library (built from this tree),
      // so name it for the linker and let --sysroot find it; if the sysroot lacks it the link fails, it never reads the worker's file.
      std::string lib = base_lib_name(a);
      if (!lib.empty()) { r.removed.push_back(a + " -> -l" + lib); r.argv.push_back("-l" + lib); continue; }
    }
    if (is_link_operand(a) && is_host_path(cfg, a)) {
      r.error = "refusing " + a + ": a library or object of the worker; declare the package that provides it in deps";
      return r;
    }
    r.argv.push_back(a);
  }
  if (cpp_prog && !has_input(args)) r.argv.push_back("-");
  return r;
}

const std::vector<std::string>& shim_names() {
  static const std::vector<std::string> n = {"cc", "c++", "gcc", "g++", "clang", "clang++", "cpp", "c99", "c89"};
  return n;
}

static std::string sh_quote(const std::string& s) {
  std::string o = "'";
  for (char c : s) { if (c == '\'') o += "'\\''"; else o += c; }
  return o + "'";
}

static std::string absolute(const std::string& cwd, const std::string& p) {
  if (p.empty() || p[0] == '/') return p;
  return normalize(cwd + "/" + p);
}

static std::string abs_list(const std::string& cwd, const std::string& list) {
  std::string out;
  for (const auto& e : split(list, ':')) out += (out.empty() ? "" : ":") + absolute(cwd, e);
  return out;
}

std::string env_script(const std::function<const char*(const char*)>& get, const std::string& cwd, const std::string& self,
                       const std::string& tmpdir, std::string* err) {
  auto val = [&](const char* k) { const char* v = get(k); return std::string(v ? v : ""); };
  std::string dir = tmpdir + "/hcc.XXXXXX";
  std::vector<char> buf(dir.begin(), dir.end());
  buf.push_back('\0');
  if (!mkdtemp(buf.data())) { *err = std::string("mkdtemp ") + dir + ": " + strerror(errno); return ""; }
  dir = buf.data();
  for (const auto& n : shim_names()) {
    std::string link = dir + "/" + n;
    if (symlink(self.c_str(), link.c_str()) != 0) { *err = "symlink " + link + ": " + strerror(errno); return ""; }
  }
  std::string s;
  auto exp = [&](const char* k, const std::string& v) { s += std::string("export ") + k + "=" + sh_quote(v) + "\n"; };
  // Paths the rule gave relative to the execution root become absolute: a recipe changes directory.
  std::string real = val("DA_HCC_REAL");
  exp("DA_HCC_REAL", real.empty() ? "/usr/bin/cc" : absolute(cwd, real));
  if (!val("DA_HCC_REAL_CXX").empty()) exp("DA_HCC_REAL_CXX", absolute(cwd, val("DA_HCC_REAL_CXX")));
  std::string pre;
  for (const auto& a : split(val("DA_HCC_PREARGS"), ':')) {
    // --ld-path=tools/bin/ld.lld: the value is relative to the execution root too.
    size_t eq = a.find('=');
    std::string item = a;
    if (eq != std::string::npos && eq + 1 < a.size() && a[eq + 1] != '/' && a[eq + 1] != '-' && a.find('/', eq) != std::string::npos)
      item = a.substr(0, eq + 1) + absolute(cwd, a.substr(eq + 1));
    pre += (pre.empty() ? "" : ":") + item;
  }
  exp("DA_HCC_PREARGS", pre);
  exp("DA_HCC_ISYSTEM", abs_list(cwd, val("DA_HCC_ISYSTEM")));
  exp("DA_HCC_CXX_ISYSTEM", abs_list(cwd, val("DA_HCC_CXX_ISYSTEM")));
  exp("DA_HCC_IDIRAFTER", abs_list(cwd, val("DA_HCC_IDIRAFTER")));
  exp("DA_HCC_LINK_SYSROOT", val("DA_HCC_LINK_SYSROOT").empty() ? "" : absolute(cwd, val("DA_HCC_LINK_SYSROOT")));
  exp("DA_HCC_LIBPATH", abs_list(cwd, val("DA_HCC_LIBPATH")));
  s += "export PATH=" + sh_quote(dir) + ":\"$PATH\"\n";
  exp("HCC_SHIM", dir);  // a recipe that puts /usr/bin first in PATH puts this back in front of it
  exp("CC", dir + "/cc");
  exp("CXX", dir + "/c++");
  exp("CPP", dir + "/cpp");
  s += "export HOST_CC=" + sh_quote(dir + "/cc") + " HOST_CXX=" + sh_quote(dir + "/c++") + "\n";
  // cmake: the worker's /usr/local is a system prefix of cmake on FreeBSD; ignore it so find_package and find_library only see
  // the dependency roots (CMAKE_PREFIX_PATH).
  if (!val("DA_HCC_CMAKE_IGNORE").empty() || !val("DA_HCC_LINK_SYSROOT").empty()) {
    std::string tf = dir + "/toolchain.cmake";
    FILE* f = fopen(tf.c_str(), "w");
    if (!f) { *err = "open " + tf + ": " + strerror(errno); return ""; }
    std::string ig = val("DA_HCC_CMAKE_IGNORE");
    std::replace(ig.begin(), ig.end(), ':', ';');
    fprintf(f, "set(CMAKE_SYSTEM_IGNORE_PREFIX_PATH \"%s\")\nset(CMAKE_IGNORE_PREFIX_PATH \"%s\")\n", ig.c_str(), ig.c_str());
    // find_library and find_path see the sysroot's libc, libm, libz, ... and its headers first, not the worker's /usr/lib and /usr/include.
    std::string sr = val("DA_HCC_LINK_SYSROOT");
    if (!sr.empty()) {
      std::string inc = abs_list(cwd, val("DA_HCC_ISYSTEM"));
      std::replace(inc.begin(), inc.end(), ':', ';');
      std::string sra = absolute(cwd, sr);
      fprintf(f, "list(APPEND CMAKE_LIBRARY_PATH \"%s/usr/lib\" \"%s/lib\")\nlist(APPEND CMAKE_INCLUDE_PATH \"%s\")\n", sra.c_str(), sra.c_str(), inc.c_str());
    }
    fclose(f);
    exp("CMAKE_TOOLCHAIN_FILE", tf);
  }
  s += "trap 'rm -rf " + sh_quote(dir) + "' EXIT\n";
  return s;
}

static void log_removed(const Config& cfg, const std::string& prog, const Rewrite& r) {
  if (cfg.log.empty() || (r.removed.empty() && r.error.empty())) return;
  FILE* f = fopen(cfg.log.c_str(), "a");
  if (!f) return;
  for (const auto& x : r.removed) fprintf(f, "removed\t%s\t%s\n", prog.c_str(), x.c_str());
  if (!r.error.empty()) fprintf(f, "refused\t%s\t%s\n", prog.c_str(), r.error.c_str());
  fclose(f);
}

const std::vector<std::string>& scrubbed_env() {
  // The variables through which a worker's login environment adds search paths, options or configuration to a compiler. clang reads
  // CPATH and the *_INCLUDE_PATH lists even under -nostdinc.
  static const std::vector<std::string> v = {"CPATH", "C_INCLUDE_PATH", "CPLUS_INCLUDE_PATH", "OBJC_INCLUDE_PATH", "OBJCPLUS_INCLUDE_PATH",
                                             "LIBRARY_PATH", "COMPILER_PATH", "GCC_EXEC_PREFIX", "SDKROOT", "CCC_OVERRIDE_OPTIONS", "CCC_ADD_ARGS",
                                             "CCC_CC", "CCC_CXX", "CLANG_CONFIG_FILE_SYSTEM_DIR", "CLANG_CONFIG_FILE_USER_DIR", "DEPENDENCIES_OUTPUT",
                                             "SUNPRO_DEPENDENCIES"};
  return v;
}

static void scrub_env() {
  for (const auto& k : scrubbed_env()) unsetenv(k.c_str());
}

int main_driver(int argc, char** argv) {
  auto getenv_fn = [](const char* k) { return getenv(k); };
  std::string prog = argv[0];
  size_t slash = prog.rfind('/');
  if (slash != std::string::npos) prog = prog.substr(slash + 1);

  if (prog == "hermetic-cc" || prog == "hermetic_cc") {
    if (argc >= 2 && std::string(argv[1]) == "env") {
      char cwd[PATH_MAX];
      char self[PATH_MAX];
      if (!getcwd(cwd, sizeof cwd) || !realpath(argv[0], self)) { fprintf(stderr, "hermetic-cc: cannot find itself\n"); return 1; }
      const char* t = getenv("TMPDIR");
      std::string err;
      std::string s = env_script(getenv_fn, cwd, self, t && *t ? t : "/tmp", &err);
      if (s.empty()) { fprintf(stderr, "hermetic-cc: %s\n", err.c_str()); return 1; }
      fputs(s.c_str(), stdout);
      return 0;
    }
    fprintf(stderr, "usage: hermetic-cc env   (run as cc, c++, ... through the links it makes)\n");
    return 2;
  }

  Config cfg = config_from_env(getenv_fn);
  std::vector<std::string> args(argv + 1, argv + argc);
  Rewrite r = rewrite(cfg, prog, args);
  log_removed(cfg, prog, r);
  if (!r.error.empty()) { fprintf(stderr, "hermetic-cc: %s\n", r.error.c_str()); return 1; }
  scrub_env();
  if (!cfg.libpath.empty()) {
    const char* old = getenv("LD_LIBRARY_PATH");
    std::string v = cfg.libpath + (old && *old ? std::string(":") + old : "");
    setenv("LD_LIBRARY_PATH", v.c_str(), 1);
  }
  std::vector<char*> cargv;
  for (auto& a : r.argv) cargv.push_back(const_cast<char*>(a.c_str()));
  cargv.push_back(nullptr);
  execv(cargv[0], cargv.data());
  fprintf(stderr, "hermetic-cc: cannot run %s: %s\n", cargv[0], strerror(errno));
  return 127;
}

}  // namespace hcc
