// SPDX-License-Identifier: BSD-2-Clause
#include "audit.hpp"

#include <dirent.h>
#include <limits.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>

namespace hca {

namespace {

bool under(const std::string& path, const std::string& dir) {
  std::string p = hcc::normalize(path), d = hcc::normalize(dir);
  return p == d || (p.size() > d.size() && p.compare(0, d.size(), d) == 0 && p[d.size()] == '/');
}

bool under_any(const std::string& path, const std::vector<std::string>& dirs) {
  for (const auto& d : dirs)
    if (under(path, d)) return true;
  return false;
}

std::vector<std::string> lines(const std::string& t) {
  std::vector<std::string> out;
  std::istringstream in(t);
  std::string l;
  while (std::getline(in, l)) out.push_back(l);
  return out;
}

// Splits a `-###` line into its quoted words.
std::vector<std::string> quoted_words(const std::string& l) {
  std::vector<std::string> w;
  size_t i = 0;
  while (i < l.size()) {
    if (l[i] == '"') {
      std::string cur;
      i++;
      while (i < l.size() && l[i] != '"') {
        if (l[i] == '\\' && i + 1 < l.size()) i++;
        cur += l[i++];
      }
      i++;
      w.push_back(cur);
    } else {
      i++;
    }
  }
  return w;
}

}  // namespace

Probe parse_probe_output(const std::string& text) {
  Probe p;
  bool in_list = false;
  for (const auto& l : lines(text)) {
    if (l.find("#include <...> search starts here:") == 0 || l.find("#include \"...\" search starts here:") == 0) { in_list = true; continue; }
    if (l.find("End of search list.") == 0) { in_list = false; continue; }
    if (in_list && !l.empty() && l[0] == ' ') {
      std::string d = l.substr(1);
      size_t sp = d.find(" (");
      if (sp != std::string::npos) d = d.substr(0, sp);
      p.search_dirs.push_back(d);
      continue;
    }
    // -H: ". /usr/include/foo.h", ".. /usr/include/bar.h"
    size_t n = 0;
    while (n < l.size() && l[n] == '.') n++;
    if (n > 0 && n < l.size() && l[n] == ' ' && l.size() > n + 1 && l[n + 1] == '/') p.headers.push_back(l.substr(n + 1));
  }
  return p;
}

std::vector<Leak> check_probe(const Probe& p, const std::vector<std::string>& allow) {
  std::vector<Leak> out;
  for (const auto& d : p.search_dirs)
    if (!d.empty() && d[0] == '/' && !under_any(d, allow)) out.push_back({"search-dir", d, "the compiler searches a directory the rule did not declare"});
  std::set<std::string> seen;
  for (const auto& h : p.headers)
    if (!under_any(h, allow) && seen.insert(h).second) out.push_back({"header", h, "a header outside the declared include directories was read"});
  return out;
}

std::vector<Leak> check_plan(const std::string& text, const hcc::Config& cfg) {
  std::vector<Leak> out;
  std::set<std::string> seen;
  auto flag = [&](const std::string& kind, const std::string& path, const std::string& why) {
    if (seen.insert(kind + path).second) out.push_back({kind, path, why});
  };
  for (const auto& l : lines(text)) {
    auto w = quoted_words(l);
    for (size_t i = 0; i < w.size(); i++) {
      const std::string& t = w[i];
      std::string dir;
      std::string kind = "link-dir";
      if (t.compare(0, 2, "-L") == 0 && t.size() > 2) dir = t.substr(2);
      else if (t == "-L" && i + 1 < w.size()) dir = w[i + 1];
      else if ((t == "-internal-isystem" || t == "-internal-externc-isystem" || t == "-isystem" || t == "-idirafter") && i + 1 < w.size()) {
        dir = w[i + 1];
        kind = "search-dir";
      } else if (!t.empty() && t[0] == '/' && (t.size() > 2 && (t.compare(t.size() - 2, 2, ".o") == 0 || t.compare(t.size() - 2, 2, ".a") == 0 ||
                                                              t.find(".so") != std::string::npos))) {
        dir = t;
        kind = "link-file";
      }
      if (dir.empty() || dir[0] != '/') continue;
      if (kind == "link-file" && dir.size() >= 12 && dir.compare(dir.size() - 12, 12, "/ld-elf.so.1") == 0) continue;  // the interpreter path every program names
      if (hcc::is_host_path(cfg, dir)) {
        // A host base library directory is fine only while the rule did not ask for a sysroot link.
        bool base = under(dir, "/usr/lib") || under(dir, "/lib");
        if (!cfg.link_sysroot.empty() || !base || kind == "search-dir") flag(kind, dir, "a worker path reaches the " + std::string(kind == "search-dir" ? "preprocessor" : "linker"));
      }
    }
  }
  return out;
}

std::set<std::string> manifest_names(const std::string& manifest, const std::string& prefix) {
  std::set<std::string> out;
  for (const auto& l : lines(manifest)) {
    if (l.size() < 3 || (l[0] != 'F' && l[0] != 'A' && l[0] != 'L') || l[1] != '\t') continue;
    size_t a = 2;
    if (l[0] == 'A') {  // A <arch> <name> <source>
      a = l.find('\t', 2);
      if (a == std::string::npos) continue;
      a++;
    }
    size_t b = l.find('\t', a);
    std::string name = l.substr(a, b == std::string::npos ? std::string::npos : b - a);
    if (name.compare(0, prefix.size(), prefix) == 0) out.insert(name.substr(prefix.size()));
  }
  return out;
}

static void walk(const std::string& root, const std::string& rel, std::vector<std::string>* out) {
  DIR* d = opendir((rel.empty() ? root : root + "/" + rel).c_str());
  if (!d) return;
  while (dirent* e = readdir(d)) {
    std::string n = e->d_name;
    if (n == "." || n == "..") continue;
    std::string r = rel.empty() ? n : rel + "/" + n;
    struct stat st;
    if (lstat((root + "/" + r).c_str(), &st) != 0) continue;
    if (S_ISDIR(st.st_mode)) walk(root, r, out);
    else out->push_back(r);
  }
  closedir(d);
}

std::vector<Leak> stale_files(const std::string& root, const std::set<std::string>& expected) {
  std::vector<std::string> all;
  walk(root, "", &all);
  std::sort(all.begin(), all.end());
  std::vector<Leak> out;
  for (const auto& f : all)
    if (!expected.count(f)) out.push_back({"stale-file", root + "/" + f, "not provided by the monorepo's copy of this tree"});
  return out;
}

std::string probe_source(bool cxx) {
  if (cxx)
    return "#include <csetjmp>\n#include <cstdint>\n#include <cstdio>\n#include <cstdlib>\n#include <limits>\n#include <memory>\n"
           "#include <string>\n#include <vector>\n#include <setjmp.h>\n#include <stdint.h>\nint main() { std::vector<std::string> v; return (int)v.size(); }\n";
  return "#include <setjmp.h>\n#include <stdint.h>\n#include <stdio.h>\n#include <stdlib.h>\n#include <string.h>\n#include <sys/types.h>\n"
         "int main(void) { return 0; }\n";
}

namespace {

// Runs argv, returns its exit status, stderr and stdout in *out (merged: the compiler writes diagnostics to stderr, -### too).
int run(const std::vector<std::string>& argv, const std::string& libpath, bool scrub, std::string* out) {
  int fds[2];
  if (pipe(fds) != 0) return -1;
  pid_t pid = fork();
  if (pid < 0) return -1;
  if (pid == 0) {
    dup2(fds[1], 1);
    dup2(fds[1], 2);
    close(fds[0]);
    close(fds[1]);
    if (scrub)
      for (const auto& k : hcc::scrubbed_env()) unsetenv(k.c_str());
    if (!libpath.empty()) {
      const char* old = getenv("LD_LIBRARY_PATH");
      std::string v = libpath + (old && *old ? std::string(":") + old : "");
      setenv("LD_LIBRARY_PATH", v.c_str(), 1);
    }
    std::vector<char*> a;
    for (const auto& s : argv) a.push_back(const_cast<char*>(s.c_str()));
    a.push_back(nullptr);
    execv(a[0], a.data());
    _exit(127);
  }
  close(fds[1]);
  char buf[4096];
  ssize_t n;
  while ((n = read(fds[0], buf, sizeof buf)) > 0) out->append(buf, (size_t)n);
  close(fds[0]);
  int st = 0;
  waitpid(pid, &st, 0);
  return WIFEXITED(st) ? WEXITSTATUS(st) : -1;
}

void print_leaks(const std::vector<Leak>& l) {
  for (const auto& x : l) printf("LEAK %-10s %s  (%s)\n", x.kind.c_str(), x.path.c_str(), x.detail.c_str());
}

std::string slurp(const std::string& path) {
  std::ifstream f(path);
  std::stringstream ss;
  ss << f.rdbuf();
  return ss.str();
}

int usage() {
  fprintf(stderr,
          "usage: hermetic-audit probe [--raw] [--lang c|c++]...   compile a probe through the hermetic-cc rewrite (DA_HCC_* in the environment);\n"
          "                                                        --raw runs the worker's compiler as it is, to show what it would read\n"
          "       hermetic-audit host --manifest FILE [--root DIR] [--prefix P]   files of the worker's libc++ tree the monorepo does not provide\n"
          "       hermetic-audit all --manifest FILE                               probe (C and C++) and host\n"
          "Exit status: 0 clean, 1 leaks, 2 usage or an unusable compiler.\n");
  return 2;
}

int do_probe(const hcc::Config& cfg, bool raw, bool cxx, std::vector<Leak>* leaks) {
  char tmpl[] = "/tmp/hermetic-audit.XXXXXX";
  if (!mkdtemp(tmpl)) { perror("mkdtemp"); return 2; }
  std::string dir = tmpl;
  std::string src = dir + "/probe." + (cxx ? "cpp" : "c");
  { std::ofstream f(src); f << probe_source(cxx); }
  std::vector<std::string> args = {"-v", "-H", "-fsyntax-only", src};
  hcc::Rewrite r;
  std::string prog = cxx ? "c++" : "cc";
  if (raw) {
    r.argv = {cxx && !cfg.real_cxx.empty() ? cfg.real_cxx : cfg.real};
    if (cxx && cfg.real_cxx.empty()) r.argv.push_back("--driver-mode=g++");
    r.argv.insert(r.argv.end(), args.begin(), args.end());
  } else {
    r = hcc::rewrite(cfg, prog, args);
    if (!r.error.empty()) { fprintf(stderr, "%s\n", r.error.c_str()); return 2; }
  }
  std::string out;
  int rc = run(r.argv, cfg.libpath, !raw, &out);
  if (rc == 127 || rc < 0) { fprintf(stderr, "cannot run %s\n", r.argv[0].c_str()); return 2; }
  Probe p = parse_probe_output(out);
  if (rc != 0) {
    std::string first;
    for (const auto& l : lines(out)) if (l.find("error:") != std::string::npos) { first = l; break; }
    leaks->push_back({"compile", src, "the probe does not compile (" + (first.empty() ? "exit " + std::to_string(rc) : first) + ")"});
  }
  std::vector<std::string> allow = {dir};
  for (const auto* l : {&cfg.isystem, &cfg.cxx_isystem, &cfg.idirafter}) allow.insert(allow.end(), l->begin(), l->end());
  if (raw) allow.clear(), allow.push_back(dir);
  auto l1 = check_probe(p, allow);
  leaks->insert(leaks->end(), l1.begin(), l1.end());

  std::vector<std::string> plan = r.argv;
  for (size_t i = 0; i < plan.size(); i++)
    if (plan[i] == "-fsyntax-only") plan.erase(plan.begin() + (long)i), i--;
    else if (plan[i] == "-v" || plan[i] == "-H") plan.erase(plan.begin() + (long)i), i--;
  plan.push_back("-###");
  plan.push_back("-o");
  plan.push_back(dir + "/probe.out");
  std::string pout;
  run(plan, cfg.libpath, !raw, &pout);
  auto l2 = check_plan(pout, cfg);
  leaks->insert(leaks->end(), l2.begin(), l2.end());
  std::string cmd = "rm -rf '" + dir + "'";
  if (system(cmd.c_str()) != 0) {}
  return 0;
}

}  // namespace

int main_audit(int argc, char** argv) {
  if (argc < 2) return usage();
  std::string cmd = argv[1];
  std::string manifest, root = "/usr/include/c++/v1", prefix = "c++/v1/";
  bool raw = false;
  std::vector<std::string> langs;
  for (int i = 2; i < argc; i++) {
    std::string a = argv[i];
    if (a == "--raw") raw = true;
    else if (a == "--manifest" && i + 1 < argc) manifest = argv[++i];
    else if (a == "--root" && i + 1 < argc) root = argv[++i];
    else if (a == "--prefix" && i + 1 < argc) prefix = argv[++i];
    else if (a == "--lang" && i + 1 < argc) langs.push_back(argv[++i]);
    else return usage();
  }
  if (langs.empty()) langs = {"c", "c++"};
  hcc::Config cfg = hcc::config_from_env([](const char* k) { return getenv(k); });
  std::vector<Leak> leaks;
  if (cmd == "probe" || cmd == "all") {
    for (const auto& l : langs) {
      int rc = do_probe(cfg, raw, l == "c++", &leaks);
      if (rc) return rc;
    }
  }
  if (cmd == "host" || cmd == "all") {
    if (manifest.empty()) return usage();
    std::string text = slurp(manifest);
    if (text.empty()) { fprintf(stderr, "cannot read %s\n", manifest.c_str()); return 2; }
    auto l = stale_files(root, manifest_names(text, prefix));
    leaks.insert(leaks.end(), l.begin(), l.end());
  }
  if (cmd != "probe" && cmd != "host" && cmd != "all") return usage();
  print_leaks(leaks);
  printf("%s: %zu leak%s\n", leaks.empty() ? "clean" : "POLLUTED", leaks.size(), leaks.size() == 1 ? "" : "s");
  return leaks.empty() ? 0 : 1;
}

}  // namespace hca
