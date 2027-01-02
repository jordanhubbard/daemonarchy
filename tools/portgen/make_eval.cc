// SPDX-License-Identifier: BSD-2-Clause
// FreeBSD port Makefile parser, variable modifier expander, hook conditional evaluator, and hook translator.
#include "tools/portgen/portgen_internal.h"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <map>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>

namespace portgen {

// ---- Makefile ---------------------------------------------------------------------------------------------------------------------
static bool is_phase_hook_target(const std::string& line, std::string* name_out) {  // ^((?:pre|post|do)-[A-Za-z0-9_-]+):\s*$
  size_t p;
  if (starts(line, "pre-")) p = 4;
  else if (starts(line, "post-")) p = 5;
  else if (starts(line, "do-")) p = 3;
  else return false;
  size_t j = p;
  while (j < line.size() && (name_ch(line[j]) || line[j] == '-')) j++;
  if (j == p || j >= line.size() || line[j] != ':') return false;
  for (size_t k = j + 1; k < line.size(); k++)
    if (!isws(line[k])) return false;
  *name_out = line.substr(0, j);
  return true;
}

static std::string hook_decl(const std::string& line) {  // ^((?:pre|post|do)-(?:patch|configure|build|install|extract)(?:-[A-Za-z0-9_]+)*):
  size_t p;
  if (starts(line, "pre-")) p = 4;
  else if (starts(line, "post-")) p = 5;
  else if (starts(line, "do-")) p = 3;
  else return "";
  size_t q = std::string::npos;
  for (const char* ph : {"patch", "configure", "build", "install", "extract"})
    if (line.compare(p, std::strlen(ph), ph) == 0) {
      q = p + std::strlen(ph);
      break;
    }
  if (q == std::string::npos) return "";
  while (q < line.size() && line[q] == '-') {
    size_t k = q + 1;
    while (k < line.size() && name_ch(line[k])) k++;
    if (k == q + 1) return "";
    q = k;
  }
  if (q < line.size() && line[q] == ':') return line.substr(0, q);
  return "";
}

Makefile::Makefile(const std::string& text0) {
  std::set<std::string> hs;
  {
    size_t i = 0;
    while (i <= text0.size()) {
      size_t e = text0.find('\n', i);
      if (e == std::string::npos) e = text0.size();
      std::string h = hook_decl(text0.substr(i, e - i));
      if (!h.empty()) hs.insert(h);
      i = e + 1;
    }
  }
  hooks.assign(hs.begin(), hs.end());
  std::string text = replace_all(text0, "\\\n", " ");
  std::string current;
  bool has_current = false;
  int depth = 0;
  for (const std::string& raw : py_splitlines(text)) {
    std::string tname;
    if (is_phase_hook_target(raw, &tname)) {
      current = tname;
      has_current = true;
      bool found = false;
      for (auto& t : targets)
        if (t.first == current) {
          t.second.clear();
          found = true;
        }
      if (!found) targets.emplace_back(current, Strs());
      continue;
    }
    auto cur_vec = [&]() -> Strs& {
      for (auto& t : targets)
        if (t.first == current) return t.second;
      throw std::logic_error("target");
    };
    if (has_current && (starts(raw, "\t") || strip(raw).empty())) {
      if (!strip(raw).empty()) cur_vec().push_back(strip(raw));
      continue;
    }
    if (has_current && kw_line(raw, {"for", "endfor", "if", "endif", "else", "elif"})) {
      cur_vec().push_back(strip(raw));
      continue;
    }
    if (has_current && !starts(raw, "\t")) has_current = false;
    std::string line = strip(raw);
    if (kw_line(line, {"if", "ifdef", "ifndef", "for", "ifmake"})) {
      depth++;
      skipped++;
      continue;
    }
    if (kw_line(line, {"endif", "endfor"})) {
      depth = std::max(0, depth - 1);
      continue;
    }
    if (depth || line.empty() || line[0] == '#' || line[0] == '.' || line[0] == '\t') continue;
    // \s+#.*$ removed
    for (size_t i = 1; i < line.size(); i++)
      if (line[i] == '#' && isws(line[i - 1])) {
        size_t st = i - 1;
        while (st > 0 && isws(line[st - 1])) st--;
        line = line.substr(0, st);
        break;
      }
    size_t n = line.size(), i = 0;
    while (i < n && name_dot(line[i])) i++;
    if (i == 0) continue;
    size_t j = i;
    while (j < n && isws(line[j])) j++;
    char op;
    size_t k;
    if (j + 1 < n && std::strchr("+?:!", line[j]) && line[j + 1] == '=') {
      op = line[j];
      k = j + 2;
    } else if (j < n && line[j] == '=') {
      op = '=';
      k = j + 1;
    } else {
      continue;
    }
    std::string name = line.substr(0, i), val = lstrip(line.substr(k));
    if (op == '+') {
      auto it = vars.find(name);
      vars[name] = strip((it == vars.end() ? std::string() : it->second) + " " + val);
    } else if (op == '?') {
      vars.emplace(name, val);
    } else {
      vars[name] = val;
    }
  }
}

std::string Makefile::get(const std::string& name) {
  auto it = vars.find(name);
  return expand(it == vars.end() ? std::string() : it->second);
}
Strs Makefile::words(const std::string& name) { return split_ws(get(name)); }

static std::string py_replace_literal(const std::string& v, const std::string& pat,
                                      const std::string& rep, bool global, bool anchored) {
  if (anchored) {  // "^" + escaped literal: can match only at the start
    if (v.size() >= pat.size() && v.compare(0, pat.size(), pat) == 0) return rep + v.substr(pat.size());
    return v;
  }
  if (pat.empty()) {  // an empty pattern matches between every character
    if (!global) return rep + v;
    std::string o;
    for (char c : v) {
      o += rep;
      o += c;
    }
    return o + rep;
  }
  if (global) return replace_all(v, pat, rep);
  size_t p = v.find(pat);
  return p == std::string::npos ? v : v.substr(0, p) + rep + v.substr(p + pat.size());
}

std::string Makefile::expand(const std::string& s, int depth) {
  std::string out;
  size_t i = 0;
  while (i < s.size()) {
    if (s[i] == '$' && i + 1 < s.size() && s[i + 1] == '{') {
      size_t j = i + 2;
      while (j < s.size() && name_dot(s[j])) j++;
      if (j > i + 2) {
        size_t k = j;
        if (k < s.size() && s[k] == ':') {
          int nest = 0;  // a modifier may hold ${VAR} (":S|^|${WRKSRC}/|"): its closing brace is not the end
          while (k < s.size() && (s[k] != '}' || nest > 0)) {
            if (s[k] == '$' && k + 1 < s.size() && s[k + 1] == '{') {
              nest++;
              k++;
            } else if (s[k] == '}') {
              nest--;
            }
            k++;
          }
        }
        if (k < s.size() && s[k] == '}') {
          std::string name = s.substr(i + 2, j - i - 2), mods = s.substr(j, k - j);
          i = k + 1;
          std::string whole = "${" + name + mods + "}";
          std::optional<std::string> v;
          auto it = vars.find(name);
          if (it != vars.end()) {
            v = it->second;
          } else {
            auto pn = vars.find("PORTNAME"), dv = vars.find("DISTVERSION");
            static const std::map<std::string, std::string> fixed = {
                {"LOCALBASE", "/usr"}, {"PREFIX", "/usr"}, {"WRKSRC", "."}, {"FILESDIR", "files"},
                {"MAKE_CMD", "make"}, {"CC", "cc"}, {"CXX", "c++"}, {"ARCH", "amd64"},
                {"OPSYS", "FreeBSD"}, {"OPENSSLBASE", "/usr"}, {"OPENSSLINC", "/usr/include"},
                {"OPENSSLLIB", "/usr/lib"}, {"STAGEDIR", "$STAGE_OUT"}, {"SH", "sh"}, {"TRUE", "true"},
                {"ECHO_CMD", "echo"}, {"RM", "rm"}, {"MKDIR", "mkdir -p"}, {"CP", "cp"}, {"MV", "mv"},
                {"LN", "ln"}};
            auto f = fixed.find(name);
            if (f != fixed.end()) v = f->second;
            else if (name == "DATADIR") v = "/usr/share/" + (pn == vars.end() ? std::string() : pn->second);
            else if (name == "PORTVERSION") v = dv == vars.end() ? std::string() : dv->second;
          }
          if (!v) {
            unresolved.insert(name);
            out += whole;
            continue;
          }
          std::string val = depth < 8 ? expand(*v, depth + 1) : *v;
          // re.split(r":(?![^/]*/[^/]*/)", mods): a colon splits only when fewer than two slashes follow it
          Strs pieces;
          size_t start = 0;
          if (!mods.empty() && mods[0] == ':') start = 1;  // the colon that opens the modifiers is not a separator (":S/a/b/" has two slashes after it)
          for (size_t c = start; c < mods.size(); c++) {
            if (mods[c] != ':') continue;
            size_t slashes = std::count(mods.begin() + c + 1, mods.end(), '/');
            if (slashes < 2) {
              pieces.push_back(mods.substr(start, c - start));
              start = c + 1;
            }
          }
          pieces.push_back(mods.substr(start));
          for (const std::string& mod : pieces) {
            if (mod.empty()) continue;
            if (mod == "tl") { for (auto& ch : val) ch = (char)std::tolower((unsigned char)ch); }
            else if (mod == "tu") { for (auto& ch : val) ch = (char)std::toupper((unsigned char)ch); }
            else if (mod == "R") { if (basename_(val).find('.') != std::string::npos) val = val.substr(0, val.rfind('.')); }
            else if (mod == "E") { val = basename_(val).find('.') != std::string::npos ? val.substr(val.rfind('.') + 1) : ""; }
            else if (mod == "H") val = dirname_(val);
            else if (mod == "T") val = basename_(val);
            else if (mod[0] == 'S' && mod.size() > 1) {
              std::string d(1, mod[1]);
              Strs parts = split_str(mod.substr(2), d);
              if (parts.size() >= 2) {
                const std::string& pat = parts[0];
                const std::string& rep = parts[1];
                std::string flags = parts.size() > 2 ? parts[2] : "";
                bool global = flags.find('g') != std::string::npos;
                auto one = [&](const std::string& x) {
                  if (!starts(pat, "^")) {
                    size_t a = 0, b = pat.size();
                    while (a < b && (pat[a] == '^' || pat[a] == '$')) a++;
                    while (b > a && (pat[b - 1] == '^' || pat[b - 1] == '$')) b--;
                    return py_replace_literal(x, pat.substr(a, b - a), rep, global, false);
                  }
                  return py_replace_literal(x, pat.substr(1), rep, global, true);
                };
                // make applies a modifier to each word of a list: ":S|^|dir/|" prefixes every word, not only the first
                if (starts(pat, "^") && val.find_first_of(" \t") != std::string::npos) {
                  Strs ws = split_ws(val), r;
                  for (auto& w : ws) r.push_back(one(w));
                  val = join(r, " ");
                } else {
                  val = one(val);
                }
              }
            } else {
              unresolved.insert(name + ":" + mod);
            }
          }
          out += val;
          continue;
        }
      }
    }
    out += s[i++];
  }
  return out;
}

// ---- hooks ------------------------------------------------------------------------------------------------------------------------
static const std::map<std::string, std::string>& tools() {
  static const std::map<std::string, std::string> t = {
      {"INSTALL_PROGRAM", "install -s -m 0555"}, {"INSTALL_SCRIPT", "install -m 0555"}, {"INSTALL_DATA", "install -m 0444"},
      {"INSTALL_LIB", "install -m 0444"}, {"INSTALL_MAN", "install -m 0444"}, {"COPYTREE_SHARE", "cp -R"}, {"COPYTREE_BIN", "cp -R"},
      {"MKDIR", "mkdir -p"}, {"RM", "rm -f"}, {"RMDIR", "rmdir"}, {"LN", "ln -sf"}, {"MV", "mv"}, {"CP", "cp"}, {"CHMOD", "chmod"},
      {"TOUCH", "touch"}, {"ECHO_CMD", "echo"}, {"ECHO_MSG", "echo"}, {"SED", "sed"}, {"SH", "sh"}, {"FIND", "find"}, {"AWK", "awk"},
      {"TR", "tr"}, {"GREP", "grep"}, {"CAT", "cat"}, {"TEST", "test"}, {"TAR", "tar"}, {"TRUE", "true"}, {"STRIP_CMD", "strip"},
      {"SETENV", "env"}, {"SETENVI", "env"}, {"WRK_ENV", ""}, {"MAKE_ENV", ""}, {"CONFIGURE_ENV", ""}, {"GMAKE", "\"$GM\""},
      {"MAKE_CMD", "\"$GM\""}, {"MAKE", "\"$GM\""}, {"REINPLACE_CMD", "sed -i ''"}, {"CC", "cc"}, {"CXX", "c++"},
      {"MAKE_JOBS_NUMBER", "${JOBS:-4}"}, {"WRKSRC", "."}, {"WRKDIR", "$W"}, {"STAGEDIR", "$OUT"}, {"PREFIX", "/usr"},
      {"LOCALBASE", "/usr"}, {"MANPREFIX", "/usr/share"}, {"MAN1PREFIX", "/usr/share"}, {"BINDIR", "/usr/bin"}};
  return t;
}

// ---- conditionals in a hook -------------------------------------------------------------------------------------------------------
// A condition made of defined(X), empty(X), ${PORT_OPTIONS:MX}, ${X} == y and ${X} != y atoms joined by && and ||.  Anything else (a platform
// that differs between the two ABIs, a flavor, a function we do not know) is not guessed: *ok is false and the port stays manual.
static std::string cond_operand(Port& port, std::string v, bool* ok) {
  v = strip(v);
  if (v.size() >= 2 && (v[0] == '"' || v[0] == '\'') && v.back() == v[0]) v = v.substr(1, v.size() - 2);
  if (v.find("${") != std::string::npos) {
    size_t before = port.mk.unresolved.size();
    std::string e = port.mk.expand(v);
    if (port.mk.unresolved.size() != before || e.find("${") != std::string::npos) *ok = false;
    for (const char* nope : {"ARCH", "OSVERSION", "OSREL", "OPSYS_VERSION"})
      if (v.find(std::string("${") + nope) != std::string::npos) *ok = false;
    return e;
  }
  return v;
}

static bool cond_atom(Port& port, const std::string& atom_in, bool* ok) {
  std::string a = strip(atom_in);
  bool neg = false;
  while (!a.empty() && a[0] == '!') {
    neg = !neg;
    a = strip(a.substr(1));
  }
  auto fin = [&](bool r) { return neg ? !r : r; };
  std::set<std::string> onset(port.on.begin(), port.on.end());
  auto opt_member = [&](const std::string& expr) -> int {  // PORT_OPTIONS:MX -> 1/0, -1 unknown
    if (!starts(expr, "PORT_OPTIONS:M")) return -1;
    std::string o = expr.substr(14);
    if (o.find_first_of("*?[]:") != std::string::npos) return -1;
    return onset.count(o) ? 1 : 0;
  };
  auto func = [&](const char* fn, std::string* arg) {
    size_t n = std::strlen(fn);
    if (!starts(a, fn)) return false;
    std::string r = strip(a.substr(n));
    if (r.empty() || r[0] != '(' || r.back() != ')') return false;
    *arg = strip(r.substr(1, r.size() - 2));
    return true;
  };
  std::string arg;
  if (func("defined", &arg)) {
    if (arg == "PORT_OPTIONS") return fin(true);
    return fin(port.mk.vars.count(arg) != 0);
  }
  if (func("empty", &arg)) {
    int m = opt_member(arg);
    if (m >= 0) return fin(m == 0);
    if (arg == "PORT_OPTIONS") return fin(onset.empty());
    if (arg.find(':') == std::string::npos && arg.find('$') == std::string::npos) {
      if (!port.mk.vars.count(arg)) { *ok = false; return false; }
      return fin(strip(port.mk.get(arg)).empty());
    }
    *ok = false;
    return false;
  }
  if (starts(a, "${") && ends(a, "}") && a.find("}") == a.size() - 1) {
    int m = opt_member(a.substr(2, a.size() - 3));
    if (m >= 0) return fin(m == 1);
  }
  for (const char* op : {"==", "!="}) {
    size_t p = a.find(op);
    if (p == std::string::npos) continue;
    std::string l = cond_operand(port, a.substr(0, p), ok), r = cond_operand(port, a.substr(p + 2), ok);
    if (!*ok) return false;
    return fin((l == r) == (op[0] == '='));
  }
  *ok = false;
  return false;
}

static bool cond_eval(Port& port, const std::string& expr, bool* ok) {
  if (expr.find_first_of("()") != std::string::npos) {  // only the argument parentheses of defined() and empty()
    int depth = 0;
    for (size_t i = 0; i < expr.size(); i++) {
      if (expr[i] == '(') {
        depth++;
        if (depth > 1) { *ok = false; return false; }
        size_t b = i;
        while (b > 0 && std::isalpha((unsigned char)expr[b - 1])) b--;
        if (i == b) { *ok = false; return false; }
      } else if (expr[i] == ')') {
        depth--;
      }
    }
  }
  // || binds weaker than &&
  Strs ors;
  size_t st = 0;
  for (size_t i = 0; i + 1 < expr.size(); i++)
    if (expr[i] == '|' && expr[i + 1] == '|') {
      ors.push_back(expr.substr(st, i - st));
      st = i + 2;
      i++;
    }
  ors.push_back(expr.substr(st));
  for (auto& o : ors) {
    bool all = true;
    size_t s2 = 0;
    Strs ands;
    for (size_t i = 0; i + 1 < o.size(); i++)
      if (o[i] == '&' && o[i + 1] == '&') {
        ands.push_back(o.substr(s2, i - s2));
        s2 = i + 2;
        i++;
      }
    ands.push_back(o.substr(s2));
    for (auto& x : ands)
      if (!cond_atom(port, x, ok)) { all = false; break; }  // short-circuit, as make does
    if (!*ok) return false;
    if (all) return true;
  }
  return false;
}

// the lines of a hook that survive its .if/.elif/.else/.endif blocks; false when a condition cannot be decided
static bool filter_conditionals(Port& port, const Strs& in, Strs* out) {
  struct Frame { bool parent_live, taken, live; };
  std::vector<Frame> st;
  bool live = true;
  for (const std::string& l : in) {
    if (kw_line(l, {"if", "ifdef", "ifndef"})) {
      size_t i = 1;
      while (i < l.size() && isws(l[i])) i++;
      size_t j = i;
      while (j < l.size() && word_ch(l[j])) j++;
      std::string kw = l.substr(i, j - i), rest = strip(l.substr(j));
      if (kw == "ifdef") rest = "defined(" + rest + ")";
      if (kw == "ifndef") rest = "!defined(" + rest + ")";
      bool ok = true, v = false;
      if (live) v = cond_eval(port, rest, &ok);
      if (!ok) return false;
      st.push_back({live, v, live && v});
      live = live && v;
      continue;
    }
    if (kw_line(l, {"elif", "else"})) {
      if (st.empty()) return false;
      Frame& f = st.back();
      size_t i = 1;
      while (i < l.size() && isws(l[i])) i++;
      size_t j = i;
      while (j < l.size() && word_ch(l[j])) j++;
      std::string kw = l.substr(i, j - i), rest = strip(l.substr(j));
      bool v;
      if (kw == "else") {
        v = !f.taken;
      } else {
        bool ok = true;
        v = f.parent_live && !f.taken && cond_eval(port, rest, &ok);
        if (!ok) return false;
      }
      f.live = f.parent_live && v;
      if (v) f.taken = true;
      live = f.live;
      continue;
    }
    if (kw_line(l, {"endif"})) {
      if (st.empty()) return false;
      st.pop_back();
      live = st.empty() ? true : st.back().live;
      continue;
    }
    if (live) out->push_back(l);
  }
  return st.empty();
}

static bool unroll_for_loops(Makefile& mk, const Strs& lines_in, Strs* flat) {
  size_t i = 0;
  while (i < lines_in.size()) {
    const std::string& l = lines_in[i];
    // ^\.for\s+(\w+)\s+in\s+(.*)$
    bool m = false;
    std::string var, rest;
    if (starts(l, ".for") && l.size() > 4 && isws(l[4])) {
      size_t p = 4;
      while (p < l.size() && isws(l[p])) p++;
      size_t q = p;
      while (q < l.size() && word_ch(l[q])) q++;
      if (q > p && q < l.size() && isws(l[q])) {
        size_t r = q;
        while (r < l.size() && isws(l[r])) r++;
        if (l.compare(r, 2, "in") == 0 && r + 2 < l.size() && isws(l[r + 2])) {
          size_t t = r + 2;
          while (t < l.size() && isws(l[t])) t++;
          m = true;
          var = l.substr(p, q - p);
          rest = l.substr(t);
        }
      }
    }
    if (m) {
      size_t j = i + 1;
      while (j < lines_in.size() && !starts(lines_in[j], ".endfor")) j++;
      Strs body(lines_in.begin() + i + 1, lines_in.begin() + std::min(j, lines_in.size()));
      bool nested = false;
      for (auto& b : body)
        if (starts(b, ".for") || starts(b, ".if")) nested = true;
      if (j >= lines_in.size() || nested) return false;
      for (const std::string& it : split_ws(mk.expand(rest)))
        for (auto& b : body) flat->push_back(replace_all(b, "${" + var + "}", it));
      i = j + 1;
      continue;
    }
    flat->push_back(l);
    i++;
  }
  return true;
}

static Translated expand_hook_line(Port& port, std::string line,
                                   const std::map<std::string, std::string>& names) {
  Makefile& mk = port.mk;
  for (const char* k : {".for", ".if", ".endfor", ".endif", ".else", ".include"})
    if (starts(line, k)) return {false, "", "control flow in a hook"};
  size_t s0 = 0;
  while (s0 < line.size() && (line[s0] == '@' || line[s0] == '+' || line[s0] == '-')) s0++;
  if (s0) {
    while (s0 < line.size() && isws(line[s0])) s0++;
    line = line.substr(s0);
  }
  // ${NAME:mods} of a known variable is expanded
  {
    std::string o;
    size_t p = 0;
    while (p < line.size()) {
      if (line[p] == '$' && p + 1 < line.size() && line[p + 1] == '{') {
        size_t j = p + 2;
        while (j < line.size() && name_ch(line[j])) j++;
        if (j > p + 2 && j < line.size() && line[j] == ':') {
          size_t k = j + 1;
          int nest = 0;  // ${VAR} inside a modifier
          while (k < line.size() && (line[k] != '}' || nest > 0)) {
            if (line[k] == '$' && k + 1 < line.size() && line[k + 1] == '{') { nest++; k++; }
            else if (line[k] == '}') nest--;
            k++;
          }
          if (k < line.size()) {
            std::string nm = line.substr(p + 2, j - p - 2), whole = line.substr(p, k + 1 - p);
            o += (mk.vars.count(nm) || nm == "PORTVERSION") ? mk.expand(whole) : whole;
            p = k + 1;
            continue;
          }
        }
      }
      o += line[p++];
    }
    line = o;
  }
  {
    std::string o;
    size_t p = 0;
    while (p < line.size()) {
      if (line[p] == '$' && p + 1 < line.size() && line[p + 1] == '$') { o += '$'; p += 2; continue; }  // make turns $$ into $
      if (line[p] == '$' && p + 1 < line.size() && line[p + 1] == '{') {
        size_t j = p + 2;
        while (j < line.size() && name_ch(line[j])) j++;
        if (j > p + 2 && j < line.size() && line[j] == ':' &&
            !names.count(line.substr(p + 2, j - p - 2)) &&
            !tools().count(line.substr(p + 2, j - p - 2)) &&
            !mk.vars.count(line.substr(p + 2, j - p - 2)))
          return {false, "", "unknown ${" + line.substr(p + 2, j - p - 2) + ":...} in a hook"};
        if (j > p + 2 && j < line.size() && line[j] == '}') {
          std::string n = line.substr(p + 2, j - p - 2);
          auto a = names.find(n);
          if (n == "FILESDIR") { port.files_used = true; o += "\"$W/files\""; }  // the port's files/ directory, kept next to the package
          else if (a != names.end()) o += a->second;
          else if (tools().count(n)) o += tools().at(n);
          else {
            auto v = mk.vars.find(n);
            if (v != mk.vars.end() && v->second.find("${") == std::string::npos) o += v->second;
            else return {false, "", "unknown ${" + n + "} in a hook"};
          }
          p = j + 1;
          continue;
        }
      }
      o += line[p++];
    }
    line = o;
  }
  // \b(python|python3|perl|ruby|gem|pip)\b
  for (size_t p = 0; p < line.size();) {
    if (!word_ch(line[p])) { p++; continue; }
    size_t q = p;
    while (q < line.size() && word_ch(line[q])) q++;
    std::string w = line.substr(p, q - p);
    if (w == "python" || w == "python3" || w == "perl" || w == "ruby" || w == "gem" || w == "pip")
      return {false, "", "an interpreter other than sh in a hook"};
    p = q;
  }
  line = replace_all(line, "$(DESTDIR)", "$OUT");
  return {true, "( " + line + "\n)", ""};  // a make recipe line is its own shell: a cd must not leak into the next line
}

Translated translate_hook(Port& port, const Strs& lines_cond, const std::string& system) {
  Makefile& mk = port.mk;
  Strs lines_in;
  if (!filter_conditionals(port, lines_cond, &lines_in)) return {false, "", "control flow in a hook"};
  bool bz = system == "cmake" || system == "meson";
  std::string fontname = mk.get("FONTNAME");
  if (fontname.empty()) fontname = port.name;
  std::string pv = mk.get("PORTVERSION");
  if (pv.empty()) pv = mk.get("DISTVERSION");
  std::string fontname2 = mk.get("FONTNAME");
  if (fontname2.empty()) fontname2 = port.name;
  std::map<std::string, std::string> names = {
      {"DATADIR", "/usr/share/" + port.name}, {"DOCSDIR", "/usr/share/doc/" + port.name},
      {"EXAMPLESDIR", "/usr/share/examples/" + port.name}, {"ETCDIR", "/usr/etc/" + port.name},
      {"WWWDIR", "/usr/share/" + port.name}, {"MAKE_ARGS", join(port.args("MAKE_ARGS"), " ")},
      {"BUILD_WRKSRC", bz ? "\"$W/b\"" : "."}, {"CONFIGURE_WRKSRC", bz ? "\"$W/b\"" : "."},
      {"INSTALL_WRKSRC", bz ? "\"$W/b\"" : "."}, {"BUILD_WRKDIR", "\"$W/b\""},
      {"FONTSDIR", "/usr/share/fonts/" + fontname}, {"FONTNAME", fontname2}, {"CFLAGS", "${CFLAGS:-}"},
      {"CXXFLAGS", "${CXXFLAGS:-}"}, {"LDFLAGS", "${LDFLAGS:-}"}, {"CPPFLAGS", "${CPPFLAGS:-}"},
      {"PATCH_WRKSRC", "."}, {"PKGCONFIGDIR", "/usr/libdata/pkgconfig"}, {"RLN", "rln"}, {"XARGS", "xargs"},
      {"GZIP_CMD", "gzip"}, {"GZCAT", "gzcat"}, {"UNZIP_CMD", "unzip"}, {"DATADIR_REL", "share/" + port.name},
      {"DOCSDIR_REL", "share/doc/" + port.name}, {"PORTVERSION", pv}, {"CMAKE_INSTALL_LIBDIR_NOARCH", "lib"}};
  // a simple (not nested) ".for x in LIST ... .endfor" is unrolled over the words of LIST
  Strs flat;
  if (!unroll_for_loops(mk, lines_in, &flat)) return {false, "", "control flow in a hook"};
  Strs out;
  for (const std::string& line : flat) {
    Translated tr = expand_hook_line(port, line, names);
    if (!tr.ok) return tr;
    out.push_back(tr.sh);
  }
  return {true, join(out, "\n"), ""};
}

}  // namespace portgen
