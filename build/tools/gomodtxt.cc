// nixtool gomodtxt SRCDIR: write vendor/modules.txt for a Go source tree whose dependencies are vendored without one (was build/ports/driver/gomodtxt.py).
//
// A port that uses USES=go:modules without GO_MODULE gets its dependencies from GH_TUPLE entries that are extracted into vendor/<module path>.
// `go build -mod=vendor` needs vendor/modules.txt to agree with go.mod; this writes it the way `go mod vendor` does, from go.mod (requirements
// and replacements) and the vendored directories, with no network access and no module cache. Nothing is written when the tree has no vendor
// directory or already has the file.
#include <algorithm>
#include <map>
#include <regex>
#include <set>

#include "build/tools/nixtool.h"
#include "build/tools/util.h"

namespace bt {
namespace {

std::vector<std::string> words(const std::string &s) {   // str.split()
  std::vector<std::string> out;
  std::string cur;
  for (unsigned char c : s) {
    if (c == ' ' || (c >= '\t' && c <= '\r')) { if (!cur.empty()) out.push_back(cur); cur.clear(); }
    else cur += (char)c;
  }
  if (!cur.empty()) out.push_back(cur);
  return out;
}

struct GoMod {
  std::vector<std::vector<std::string>> req, repl;
  std::string gover;
};

GoMod parse_gomod(const std::string &path) {
  static const std::regex block_re("^(require|replace|exclude|retract|tool|godebug|ignore)\\s*\\($"), one_re("^(require|replace)\\s+(.*)$"), go_re("^go\\s+(\\S+)");
  GoMod g;
  std::string block;
  for (const auto &raw : split(read_file(path), '\n')) {
    std::string line;
    if (!starts_with(strip(raw), "//")) { size_t c = raw.find("//"); line = strip(c == std::string::npos ? raw : raw.substr(0, c)); }
    if (line.empty()) continue;
    if (!block.empty()) {
      if (line == ")") { block.clear(); continue; }
      (block == "require" ? g.req : g.repl).push_back(words(line));
      continue;
    }
    std::smatch m;
    if (std::regex_match(line, m, block_re)) { block = m[1].str(); continue; }
    if (std::regex_search(line, m, one_re)) { (m[1].str() == "require" ? g.req : g.repl).push_back(words(m[2].str())); continue; }
    if (std::regex_search(line, m, go_re)) g.gover = m[1].str();
  }
  return g;
}

std::string unquote(const std::string &s) { return s.size() > 1 && (s[0] == '"' || s[0] == '`') && s.back() == s[0] ? s.substr(1, s.size() - 2) : s; }

// directories below vendor/<mod> that hold Go files, except those that belong to another vendored module (os.walk with the names pruned in place)
void packages(const std::string &vdir, const std::string &rel, const std::set<std::string> &others, std::vector<std::string> *out) {
  std::vector<std::string> names = list_dir(vdir + "/" + rel), subs;
  bool has_go = false;
  for (const auto &n : names) {
    std::string p = vdir + "/" + rel + "/" + n;
    if (is_dir(p)) {
      if (!(n[0] == '_' || n[0] == '.') && n != "testdata" && !others.count(rel + "/" + n)) subs.push_back(n);
    } else if (ends_with(n, ".go") && !ends_with(n, "_test.go")) {
      has_go = true;
    }
  }
  if (has_go) out->push_back(rel);
  for (const auto &s : subs)
    if (!is_symlink(vdir + "/" + rel + "/" + s)) packages(vdir, rel + "/" + s, others, out);
}

}  // namespace

int gomodtxt_main(const Args &a) {
  if (a.size() != 1) throw Fail("usage: nixtool gomodtxt SRCDIR");
  std::string vdir = a[0] + "/vendor", gomod = a[0] + "/go.mod";
  if (!is_dir(vdir) || !exists(gomod) || exists(vdir + "/modules.txt")) return 0;
  GoMod g = parse_gomod(gomod);
  std::map<std::string, std::string> mods;
  for (const auto &w : g.req) if (w.size() >= 2) mods[unquote(w[0])] = w[1];
  struct Rep { std::string ver, path, pver; bool has_ver = false, has_pver = false; };
  std::map<std::string, Rep> rep;
  for (const auto &w : g.repl) {
    auto it = std::find(w.begin(), w.end(), "=>");
    if (it == w.end()) continue;
    std::vector<std::string> left(w.begin(), it), right(it + 1, w.end());
    if (left.empty() || right.empty()) continue;
    Rep r;
    r.has_ver = left.size() > 1; if (r.has_ver) r.ver = left[1];
    r.path = unquote(right[0]);
    r.has_pver = right.size() > 1; if (r.has_pver) r.pver = right[1];
    rep[unquote(left[0])] = r;
  }
  std::vector<std::string> out;
  std::set<std::string> names;
  for (const auto &kv : mods) names.insert(kv.first);
  for (const auto &kv : mods) {
    const std::string &mod = kv.first;
    std::string head = "# " + mod + " " + kv.second;
    auto r = rep.find(mod);
    if (r != rep.end() && (!r->second.has_ver || r->second.ver == kv.second)) head += " => " + r->second.path + (r->second.has_pver && !r->second.pver.empty() ? " " + r->second.pver : "");
    out.push_back(head);
    std::string gv;
    std::string mf = vdir + "/" + mod + "/go.mod";
    if (exists(mf)) gv = parse_gomod(mf).gover;
    out.push_back("## explicit" + (gv.empty() ? "" : "; go " + gv));
    std::set<std::string> others;
    for (const auto &n : names) if (n != mod && starts_with(n, mod + "/")) others.insert(n);
    packages(vdir, mod, others, &out);
  }
  write_file(vdir + "/modules.txt", join_lines(out, "\n") + "\n");
  return 0;
}

}  // namespace bt
