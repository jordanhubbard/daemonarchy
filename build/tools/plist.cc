// nixtool plist: check a staged tree against a port's pkg-plist and write the package-contents tree (was build/ports/driver/plist.py).
//
// Expands the %%VAR%% substitutions of the plist, understands the plist keywords that name no file (@comment, @dir, @owner, @group,
// @mode, @ldconfig, @shell ...), and compares the listed files with what the port staged. Files listed but not staged, and staged but
// not listed, are errors unless --autoplist. The out tree holds exactly the listed files, so dependents see the package and nothing else.
#include <sys/types.h>
#include <fcntl.h>
#include <fnmatch.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <unistd.h>

#include <cerrno>
#include <algorithm>
#include <iostream>
#include <map>
#include <regex>
#include <set>

#include "build/tools/nixtool.h"
#include "build/tools/util.h"

namespace bt {
namespace {

std::string subst(const std::string &s, const std::map<std::string, std::string> &subs) {
  static const std::regex re("%%(\\w+)%%");
  std::string out;
  auto it = s.cbegin();
  for (std::smatch m; std::regex_search(it, s.cend(), m, re);) {
    out += m.prefix().str();
    auto f = subs.find(m[1].str());
    out += f == subs.end() ? m[0].str() : f->second;
    it = m.suffix().first;
  }
  return out + std::string(it, s.cend());
}

bool starts(const std::string &s, const std::string &p) { return s.compare(0, p.size(), p) == 0; }

void copy_with_times(const std::string &src, const std::string &dst) {
  write_file(dst, read_file(src));
  struct stat st;
  if (stat(src.c_str(), &st) != 0) return;
  chmod(dst.c_str(), st.st_mode & 07777);
  struct timespec ts[2] = {st.st_atim, st.st_mtim};
  utimensat(AT_FDCWD, dst.c_str(), ts, 0);
}

}  // namespace

int plist_main(const Args &argv) {
  Opts o = parse_opts(argv, {"--stage", "--out", "--list", "--plist", "--plist-file", "--sub", "--prefix", "--info", "--docsdir", "--docs", "--examplesdir",
                             "--examples", "--auto-file", "--auto-dir", "--tolerate-unlisted"},
                      {"--autoplist", "--perl-packlist"});
  for (const char *r : {"--stage", "--out", "--list"}) if (!o.has(r)) throw Fail(std::string("the following arguments are required: ") + r);
  std::string prefix = o.get("--prefix", "usr/local");
  std::map<std::string, std::string> subs;
  for (const auto &s : o.all("--sub")) {
    size_t eq = s.find('=');
    if (eq == std::string::npos) throw Fail("not enough values to unpack: '" + s + "'");
    subs[s.substr(0, eq)] = s.substr(eq + 1);
  }
  std::vector<std::string> lines;
  if (o.has("--plist")) lines = splitlines(read_file(o.get("--plist")));
  for (const auto &l : o.all("--plist-file")) lines.push_back(l);

  static const std::set<std::string> kNoFile = {"@owner", "@group", "@mode", "@ldconfig", "@exec", "@unexec", "@preexec", "@postexec", "@preunexec", "@postunexec",
                                                "@desktop-file-utils", "@glib-schemas", "@kld", "@lib32", "@shared-mime-info", "@gtk-icon-cache", "@fcfontsdir",
                                                "@fontsdir", "@fc", "@touch"};
  static const std::regex owner_re("^@\\([^)]*\\)\\s*(.*)$"), dirpar_re("^(@(?:dir|rmdir|dirrm))\\([^)]*\\)");
  std::vector<std::string> expected, dirs;
  for (const auto &raw : lines) {
    std::string s = strip(subst(raw, subs));
    if (s.empty() || starts(s, "@comment")) continue;
    std::smatch m;
    if (std::regex_match(s, m, owner_re)) s = m[1].str();
    s = std::regex_replace(s, dirpar_re, "$1", std::regex_constants::format_first_only);
    if (!s.empty() && s[0] == '@') {
      size_t sp = s.find(' ');
      std::string kw = s.substr(0, sp), arg = sp == std::string::npos ? "" : s.substr(sp + 1);
      if (kw == "@dir" || kw == "@rmdir" || kw == "@dirrm") dirs.push_back(strip(arg));
      else if (kw == "@sample") { auto w = split(strip(arg), ' '); expected.push_back(w[0]); }
      else if (kw == "@info" || kw == "@shell") expected.push_back(strip(arg));
      else if (!kNoFile.count(kw)) { std::cerr << "plist.py: keyword " << kw << " not understood: " << s << "\n"; return 3; }
      continue;
    }
    expected.push_back(s);
  }

  std::string root = join(o.get("--stage"), prefix);
  std::set<std::string> actual_set;
  std::vector<WalkDir> walked;
  walk(root, &walked);
  for (const auto &w : walked) {
    auto rel = [&](const std::string &n) { return w.rel == "." ? n : w.rel + "/" + n; };
    for (const auto &n : w.files) actual_set.insert(rel(n));
    for (size_t i = 0; i < w.dirs.size(); i++) if (w.dir_is_link[i]) actual_set.insert(rel(w.dirs[i]));
  }
  std::vector<std::string> actual(actual_set.begin(), actual_set.end());
  auto auto_list = [&](const std::string &dirrel, const std::vector<std::string> &pats) {
    std::vector<std::string> out;   // PORTDOCS / PORTEXAMPLES: staged files matching the patterns are packaged without a plist entry
    for (const auto &f : actual) {
      if (!starts(f, dirrel + "/")) continue;
      std::string rel = f.substr(dirrel.size() + 1);
      for (const auto &p : pats)
        if (fnmatch(p.c_str(), rel.c_str(), 0) == 0 || rel.substr(0, rel.find('/')) == p) { out.push_back(f); break; }
    }
    return out;
  };
  auto get_sub = [&](const char *k) { auto it = subs.find(k); return it == subs.end() ? std::string() : it->second; };
  if (o.has("--docs") && !o.get("--docsdir").empty() && get_sub("PORTDOCS").empty()) for (auto &f : auto_list(o.get("--docsdir"), o.all("--docs"))) expected.push_back(f);
  if (o.has("--examples") && !o.get("--examplesdir").empty() && get_sub("PORTEXAMPLES").empty()) for (auto &f : auto_list(o.get("--examplesdir"), o.all("--examples"))) expected.push_back(f);
  for (const auto &f : o.all("--auto-file")) expected.push_back(subst(f, subs));
  for (const auto &d0 : o.all("--auto-dir")) {
    std::string d = subst(d0, subs);
    for (const auto &f : actual) if (starts(f, d + "/")) expected.push_back(f);
  }
  if (o.flags.count("--perl-packlist")) for (const auto &f : actual) if (base_name(f) == ".packlist") expected.push_back(f);
  for (const auto &i : o.all("--info"))
    for (const auto &f : actual)
      if (f == "share/info/" + i + ".info.gz" || (starts(f, "share/info/" + i + ".info-") && ends_with(f, ".gz"))) expected.push_back(f);
  if (o.flags.count("--autoplist")) expected = actual;
  std::set<std::string> exp_set(expected.begin(), expected.end());
  std::vector<std::string> missing, extra;
  for (const auto &f : exp_set) if (!actual_set.count(f)) missing.push_back(f);
  for (const auto &f : actual) {
    if (exp_set.count(f)) continue;
    bool tolerated = false;
    for (const auto &d : o.all("--tolerate-unlisted")) if (starts(f, d + "/")) tolerated = true;
    if (!tolerated) extra.push_back(f);
  }
  std::string list;
  for (const auto &f : exp_set) list += f + "\n";
  write_file(o.get("--list"), list);
  if (!missing.empty() || !extra.empty()) {
    std::cerr << "plist mismatch: " << missing.size() << " listed and not staged, " << extra.size() << " staged and not listed\n";
    for (const auto &m : missing) std::cerr << "  listed, not staged: " << m << "\n";
    for (const auto &m : extra) std::cerr << "  staged, not listed: " << m << "\n";
    return 1;
  }
  std::string out = o.get("--out");
  mkdir_p(join(out, prefix));
  for (const auto &rel : exp_set) {
    std::string src = join(root, rel), dst = join(join(out, prefix), rel);
    mkdir_p(dir_name(dst));
    if (is_symlink(src)) {
      unlink(dst.c_str());
      if (symlink(readlink_str(src).c_str(), dst.c_str()) != 0) throw Fail(dst + ": cannot create the link");
    } else {
      copy_with_times(src, dst);
    }
  }
  for (const auto &d : dirs) mkdir_p(!d.empty() && d[0] == '/' ? join(out, d.substr(d.find_first_not_of('/') == std::string::npos ? d.size() : d.find_first_not_of('/'))) : join(join(out, prefix), d));
  std::cout << "plist ok: " << exp_set.size() << " files\n";
  return 0;
}

}  // namespace bt
