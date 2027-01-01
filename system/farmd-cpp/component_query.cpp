// SPDX-License-Identifier: BSD-2-Clause
#include "component_query.hpp"

#include <dirent.h>
#include <cstring>
#include <fnmatch.h>
#include <sys/stat.h>

#include <algorithm>
#include <fstream>
#include <sstream>

#include "components.hpp"
#include "fleet_dag.hpp"

namespace farmd::query {

Index index_of(const Json& j) {
  Index x;
  x.commit = j.get("commit").str();
  for (const auto& c : j.get("components").arr()) {
    Item i{c.get("label").str(), c.get("package").str(), c.get("name").str(), c.get("kind").str(), c.get("version").str(), c.get("license").str(),
           c.get("origin").str(), c.get("nix").str(), {}, {}};
    for (const auto& m : c.get("manifests").arr()) i.manifests.insert(m.str());
    for (const auto& d : c.get("deps").arr()) i.deps.push_back(d.str());
    x.items.push_back(std::move(i));
  }
  for (const char* m : {"base", "desktop"})
    if (!j.get("manifest_errors").get(m).str().empty()) x.manifest_errors[m] = j.get("manifest_errors").get(m).str();
  return x;
}

namespace {

std::string read_all(const std::string& path) {
  std::ifstream f(path, std::ios::binary);
  std::ostringstream s;
  s << f.rdbuf();
  return s.str();
}

std::vector<std::string> names_in(const std::string& dir) {
  std::vector<std::string> out;
  if (DIR* d = opendir(dir.c_str())) {
    while (dirent* e = readdir(d)) if (e->d_name[0] != '.') out.push_back(e->d_name);
    closedir(d);
  }
  return out;
}

// The commit of a ledger's last start, and whether that start built nothing on purpose.
bool last_start(const std::string& ledger, std::string* commit) {
  const size_t at = ledger.rfind("\"ev\":\"run_start\"");
  if (at == std::string::npos) return false;
  const size_t from = ledger.rfind('\n', at), to = ledger.find('\n', at);
  Json j;
  const size_t begin = from == std::string::npos ? 0 : from + 1;
  if (!Json::parse(ledger.substr(begin, to == std::string::npos ? std::string::npos : to - begin), &j, nullptr)) return false;
  *commit = j.get("commit").str();
  return !j.get("dry_run").as_bool(false);
}

std::string ledger_of(const std::string& report) {
  const std::string json = ".json";
  struct stat st;
  if (stat(report.c_str(), &st) == 0 && S_ISDIR(st.st_mode)) return report + "/release.ledger.jsonl";
  if (report.size() > json.size() && report.compare(report.size() - json.size(), json.size(), json) == 0) return report.substr(0, report.size() - json.size()) + ".ledger.jsonl";
  return report + ".ledger.jsonl";
}

}  // namespace

Evidence ledger_evidence(const std::string& runs, const std::string& progress, const std::string& commit) {
  return [runs, progress, commit](const std::string& abi, std::set<std::string>* built, std::string* note, std::string* err) {
    std::set<std::string> ledgers;
    for (const auto& n : names_in(runs)) ledgers.insert(runs + "/" + n + "/release.ledger.jsonl");
    for (const auto& n : names_in(progress)) {
      Json j;
      if (Json::parse(read_all(progress + "/" + n), &j, nullptr) && !j.get("report").str().empty()) ledgers.insert(ledger_of(j.get("report").str()));
    }
    size_t runs_used = 0;
    std::set<std::string> mine, other;
    for (const auto& path : ledgers) {
      const std::string text = read_all(path);
      std::string c;
      if (!last_start(text, &c)) continue;
      const std::set<std::string> b = dag::built_in(text, abi);
      if (b.empty()) continue;
      runs_used++;
      (c == commit ? mine : other).insert(b.begin(), b.end());
    }
    if (!runs_used) {
      *err = "it cannot be known here: no release run's ledger on this host records anything built for " + abi;
      return false;
    }
    size_t older = 0;
    for (const auto& l : other) older += mine.count(l) ? 0 : 1;
    *built = mine;
    built->insert(other.begin(), other.end());
    *note = abi + ": " + std::to_string(built->size()) + " targets recorded built by " + std::to_string(runs_used) + " release run(s) on this host; " +
            std::to_string(older) + " of them only by runs of other commits than " + commit.substr(0, 12) + ", and may have changed since";
    return true;
  };
}

// ---- the language ----------------------------------------------------------------------------------------------------------------------------
namespace {

const char* const kFunctions = "path, name, kind, license, version, origin, manifest, built, packaged, deps, rdeps";
const char* const kProperties = "any, label, path, name, category, kind, license, version, origin, manifest, depends_on, depended_by, built, packaged";

bool is_property(const std::string& w) {
  static const std::set<std::string> p = {"any", "label", "path", "name", "category", "kind", "license", "version", "origin", "manifest", "depends_on", "depended_by",
                                          "built", "packaged"};
  return p.count(w) != 0;
}

// The operator at s[k] ("" when there is none).
std::string operator_at(const std::string& s, size_t k) {
  if (k < s.size() && s[k] == '=') return "=";
  if (k + 1 < s.size() && (s[k] == '!' || s[k] == '~') && s[k + 1] == '=') return s.substr(k, 2);
  return "";
}

bool has_glob(const std::string& s) { return s.find_first_of("*?[") != std::string::npos; }

struct Token { char type; std::string text; size_t at; };   // 'w' word, 'q' quoted, 'o' operator, '(' ')', 'e' end

struct Node {
  std::string op, prop, cmp, arg;   // op: or, and, not, deps, rdeps, or cmp (prop cmp arg)
  std::vector<std::unique_ptr<Node>> kids;
};
using P = std::unique_ptr<Node>;

struct Parser {
  std::vector<Token> t;
  size_t i = 0, terms = 0, depth = 0;
  std::string err;

  bool fail(size_t at, const std::string& why) {
    if (err.empty()) err = "column " + std::to_string(at + 1) + ": " + why;
    return false;
  }

  bool lex(const std::string& s) {
    if (s.size() > kMaxExpression) return fail(kMaxExpression, "the expression is longer than " + std::to_string(kMaxExpression) + " characters");
    for (size_t k = 0; k < s.size();) {
      const unsigned char c = static_cast<unsigned char>(s[k]);
      if (c == ' ' || c == '\t' || c == '\n') { k++; continue; }
      if (c < 0x20 || c == 0x7f) return fail(k, "a control character");
      if (c == '(' || c == ')') { t.push_back({static_cast<char>(c), std::string(1, static_cast<char>(c)), k}); k++; continue; }
      if (c == '"' || c == '\'') {
        const size_t end = s.find(static_cast<char>(c), k + 1);
        if (end == std::string::npos) return fail(k, "a quote that is not closed");
        t.push_back({'q', s.substr(k + 1, end - k - 1), k});
        k = end + 1;
        continue;
      }
      // an operator ends a word, except inside a label (//pkgs/x:a=b may be a name)
      const std::string op = operator_at(s, k);
      if (!op.empty()) { t.push_back({'o', op, k}); k += op.size(); continue; }
      const bool label = s.compare(k, 2, "//") == 0 || s[k] == '@';
      size_t e = k;
      while (e < s.size() && !strchr(" \t\n()\"'", s[e]) && (label || operator_at(s, e).empty())) e++;
      t.push_back({'w', s.substr(k, e - k), k});
      k = e;
    }
    t.push_back({'e', "", s.size()});
    return true;
  }

  bool keyword(const char* k) const { return t[i].type == 'w' && t[i].text == k; }
  bool starts_factor() const { return t[i].type == '(' || t[i].type == 'q' || (t[i].type == 'w' && !keyword("and") && !keyword("or")); }

  P node(const std::string& op) {
    P n(new Node);
    n->op = op;
    return n;
  }

  P expression() {
    P left = term();
    while (err.empty() && (keyword("or") || starts_factor())) {
      if (keyword("or")) i++;
      P n = node("or");
      n->kids.push_back(std::move(left));
      n->kids.push_back(term());
      left = std::move(n);
    }
    return left;
  }

  P term() {
    P left = factor();
    while (err.empty() && keyword("and")) {
      i++;
      P n = node("and");
      n->kids.push_back(std::move(left));
      n->kids.push_back(factor());
      left = std::move(n);
    }
    return left;
  }

  P factor() {
    const Token tok = t[i];
    if (++terms > kMaxTerms) { fail(tok.at, "more than " + std::to_string(kMaxTerms) + " terms"); return node("cmp"); }
    if (++depth > 40) { fail(tok.at, "nested too deeply"); return node("cmp"); }
    P out = factor_at(tok);
    depth--;
    return out;
  }

  P factor_at(const Token& tok) {
    if (tok.type == 'e') { fail(tok.at, "something is missing at the end"); return node("cmp"); }
    if (tok.type == 'o') { fail(tok.at, tok.text + " needs a property before it"); return node("cmp"); }
    if (tok.type == ')') { fail(tok.at, "a ) with nothing to close"); return node("cmp"); }
    if (tok.type == '(') {
      i++;
      P in = expression();
      if (err.empty() && t[i].type != ')') fail(t[i].at, "a ) is missing");
      else if (err.empty()) i++;
      return in;
    }
    if (tok.type == 'w' && (tok.text == "and" || tok.text == "or")) { fail(tok.at, "\"" + tok.text + "\" needs something before it"); return node("cmp"); }
    if (tok.type == 'w' && tok.text == "not") {
      i++;
      P n = node("not");
      n->kids.push_back(factor());
      return n;
    }
    i++;
    if (t[i].type == 'o') {
      const Token op = t[i++];
      if (tok.type != 'w' || !is_property(tok.text)) { fail(tok.at, "no such property \"" + tok.text + "\"; there are " + kProperties); return node("cmp"); }
      if (t[i].type != 'w' && t[i].type != 'q') { fail(t[i].at, "a value is missing after " + tok.text + " " + op.text); return node("cmp"); }
      return compare(tok, tok.text, op.text, t[i++].text);
    }
    if (tok.type == 'q' || t[i].type != '(') return compare(tok, "any", has_glob(tok.text) ? "~=" : "=", tok.text);
    static const std::set<std::string> text = {"path", "name", "kind", "license", "version", "origin", "manifest", "built", "packaged"};
    const bool graph = tok.text == "deps" || tok.text == "rdeps";
    if (!graph && !text.count(tok.text)) { fail(tok.at, "no such function \"" + tok.text + "\"; there are " + kFunctions); return node("cmp"); }
    i++;   // (
    P n = node(tok.text);
    std::string arg;
    if (graph) n->kids.push_back(expression());
    else if (t[i].type != 'w' && t[i].type != 'q') fail(t[i].at, tok.text + "() takes one word; quote it if it has spaces or parentheses");
    else arg = t[i++].text;
    if (err.empty() && t[i].type != ')') fail(t[i].at, tok.text + "() takes one argument and a )");
    else if (err.empty()) i++;
    if (graph || !err.empty()) return n;
    const std::string prop = tok.text == "path" && arg.rfind("//", 0) == 0 ? "label" : tok.text;
    const bool exact = tok.text == "manifest" || tok.text == "built" || tok.text == "packaged";
    return compare(tok, prop, !exact && has_glob(arg) ? "~=" : "=", arg);
  }

  P compare(const Token& tok, const std::string& prop, const std::string& op, const std::string& value) {
    P n = node("cmp");
    n->prop = prop;
    n->cmp = op;
    n->arg = value;
    const bool fixed = prop == "manifest" || prop == "built" || prop == "packaged";
    if (fixed && op == "~=") fail(tok.at, prop + " takes = or !=");
    else if (prop == "manifest" && value != "base" && value != "desktop") fail(tok.at, "manifest is base or desktop");
    else if ((prop == "built" || prop == "packaged") && value != "amd64" && value != "aarch64") fail(tok.at, prop + " is amd64 or aarch64");
    return n;
  }
};

P parse(const std::string& expression, std::string* err) {
  Parser p;
  P root;
  if (p.lex(expression)) {
    if (p.t[0].type == 'e') p.fail(0, "the expression is empty");
    else {
      root = p.expression();
      if (p.err.empty() && p.t[p.i].type != 'e') p.fail(p.t[p.i].at, "unexpected \"" + p.t[p.i].text + "\"");
    }
  }
  if (!p.err.empty()) { *err = p.err; return nullptr; }
  return root;
}

bool glob(const std::string& pattern, const std::string& s) { return fnmatch(pattern.c_str(), s.c_str(), 0) == 0; }

std::string lower(std::string s) {
  for (auto& c : s) c = static_cast<char>(tolower(static_cast<unsigned char>(c)));
  return s;
}

// = or ~= of one recorded value; an attribute that is not recorded equals and matches nothing.
bool holds(const std::string& op, const std::string& value, const std::string& s) {
  if (s.empty()) return false;
  if (op == "=") return s == value;
  if (has_glob(value)) return glob(value, s);
  return lower(s).find(lower(value)) != std::string::npos;
}

bool item_holds(const Item& i, const std::string& prop, const std::string& op, const std::string& v) {
  if (prop == "any") {   // as a plain pattern always has: // is the label, anything else the name or the package
    if (v.rfind("//", 0) == 0) return holds(op, v, i.label);
    return holds(op, v, i.name) || holds(op, v, i.package) || (op == "~=" && !has_glob(v) && holds(op, v, i.label));
  }
  if (prop == "label") return holds(op, v, i.label);
  if (prop == "path") return holds(op, v, i.package);
  if (prop == "name") return holds(op, v, i.name);
  if (prop == "category") return holds(op, v, components::category_of(i.package));
  if (prop == "kind") return holds(op, v, i.kind) || holds(op, v, i.kind + " rule");
  if (prop == "license") return holds(op, v, i.license);
  if (prop == "version") return holds(op, v, i.version);
  if (prop == "origin") return holds(op, v, i.origin);
  return false;
}

struct Run {
  const Index& index;
  const Evidence& evidence;
  std::map<std::string, size_t> at;
  std::map<std::string, std::set<std::string>> built;
  std::vector<std::string>* notes;
  std::string err;

  using Set = std::set<size_t>;

  const std::set<std::string>* built_for(const std::string& abi) {
    auto it = built.find(abi);
    if (it != built.end()) return &it->second;
    std::set<std::string> b;
    std::string note, why;
    if (!evidence || !evidence(abi, &b, &note, &why)) { err = why.empty() ? "what is built cannot be known here" : why; return nullptr; }
    if (!note.empty()) notes->push_back(note);
    return &(built[abi] = std::move(b));
  }

  template <class Keep>
  Set filter(Keep keep) const {
    Set s;
    for (size_t k = 0; k < index.items.size(); k++)
      if (keep(index.items[k])) s.insert(k);
    return s;
  }

  Set closure(Set s, bool reverse) const {
    std::vector<std::vector<size_t>> next(index.items.size());
    for (size_t k = 0; k < index.items.size(); k++)
      for (const auto& d : index.items[k].deps) {
        auto it = at.find(d);
        if (it == at.end()) continue;
        if (reverse) next[it->second].push_back(k);
        else next[k].push_back(it->second);
      }
    std::vector<size_t> todo(s.begin(), s.end());
    while (!todo.empty()) {
      const size_t k = todo.back();
      todo.pop_back();
      for (size_t d : next[k]) if (s.insert(d).second) todo.push_back(d);
    }
    return s;
  }

  Set eval(const Node& n) {
    if (!err.empty()) return {};
    if (n.op == "or" || n.op == "and") {
      const Set a = eval(*n.kids[0]), b = eval(*n.kids[1]);
      Set out;
      if (n.op == "or") std::set_union(a.begin(), a.end(), b.begin(), b.end(), std::inserter(out, out.end()));
      else std::set_intersection(a.begin(), a.end(), b.begin(), b.end(), std::inserter(out, out.end()));
      return out;
    }
    if (n.op == "not") {
      const Set a = eval(*n.kids[0]);
      Set out;
      for (size_t k = 0; k < index.items.size(); k++) if (!a.count(k)) out.insert(k);
      return out;
    }
    if (n.op == "deps" || n.op == "rdeps") return closure(eval(*n.kids[0]), n.op == "rdeps");
    const std::string& v = n.arg;
    const std::string op = n.cmp == "!=" ? "=" : n.cmp;
    Set s;
    if (n.prop == "manifest") {
      auto it = index.manifest_errors.find(v);
      if (it != index.manifest_errors.end()) { err = "manifest(" + v + ") cannot be known: " + it->second; return {}; }
      s = filter([&](const Item& i) { return i.manifests.count(v) != 0; });
    } else if (n.prop == "built" || n.prop == "packaged") {
      const std::set<std::string>* b = built_for(v);
      if (!b) { err = n.prop + "(" + v + "): " + err; return {}; }
      if (n.prop == "built") s = filter([&](const Item& i) { return b->count(i.label) != 0; });
      else s = filter([&](const Item& i) { return !i.nix.empty() && b->count(i.nix) != 0; });
    } else if (n.prop == "depends_on" || n.prop == "depended_by") {
      const bool up = n.prop == "depends_on";
      const Set m = filter([&](const Item& i) { return item_holds(i, "any", op, v); });
      Set first;   // one step from a match, then everything further
      for (size_t k = 0; k < index.items.size(); k++)
        for (const auto& d : index.items[k].deps) {
          auto it = at.find(d);
          if (it == at.end()) continue;
          if (up && m.count(it->second)) first.insert(k);
          if (!up && m.count(k)) first.insert(it->second);
        }
      s = closure(first, up);
    } else s = filter([&](const Item& i) { return item_holds(i, n.prop, op, v); });
    if (n.cmp != "!=") return s;
    Set out;
    for (size_t k = 0; k < index.items.size(); k++) if (!s.count(k)) out.insert(k);
    return out;
  }
};

Json json_of(const Node& n) {
  if (n.op == "cmp") return Json(Json::Obj{{"op", Json("cmp")}, {"prop", Json(n.prop)}, {"cmp", Json(n.cmp)}, {"value", Json(n.arg)}});
  Json kids = Json::array();
  for (const auto& k : n.kids) kids.push(json_of(*k));
  return Json(Json::Obj{{"op", Json(n.op)}, {"kids", kids}});
}

}  // namespace

bool is_expression(const std::vector<std::string>& patterns) {
  for (const auto& p : patterns) {
    if (p == "and" || p == "or" || p == "not" || p == "=" || p == "!=" || p == "~=" || p.find_first_of("() \t\"'") != std::string::npos) return true;
    if (p.rfind("//", 0) != 0 && p.rfind("@", 0) != 0)
      for (size_t k = 0; k < p.size(); k++) if (!operator_at(p, k).empty()) return true;
  }
  return false;
}

Json tree_of(const std::string& expression, std::string* err) {
  const P root = parse(expression, err);
  return root ? json_of(*root) : Json();
}

Json values_of(const Index& index, const std::string& property, const std::string& needle, size_t limit) {
  std::map<std::string, long long> n;
  for (const auto& i : index.items) {
    if (property == "label") n[i.label]++;
    else if (property == "path") n[i.package]++;
    else if (property == "name" || property == "any" || property == "depends_on" || property == "depended_by") n[i.name]++;
    else if (property == "category") n[components::category_of(i.package)]++;
    else if (property == "kind") n[i.kind]++;
    else if (property == "license") n[i.license]++;
    else if (property == "version") n[i.version]++;
    else if (property == "origin") n[i.origin]++;
    else if (property == "manifest") for (const auto& m : i.manifests) n[m]++;
  }
  n.erase("");
  std::vector<std::pair<long long, std::string>> found;
  const std::string want = lower(needle);
  for (const auto& kv : n)
    if (lower(kv.first).find(want) != std::string::npos) found.push_back({-kv.second, kv.first});
  std::sort(found.begin(), found.end());
  Json out = Json::array();
  for (size_t k = 0; k < found.size() && k < limit; k++) out.push(Json(Json::Obj{{"id", Json(found[k].second)}, {"count", Json(-found[k].first)}}));
  return out;
}

bool check(const std::string& expression, std::string* err) { return parse(expression, err) != nullptr; }

bool select(const Index& index, const std::string& expression, const Evidence& evidence, std::set<std::string>* out, std::vector<std::string>* notes, std::string* err) {
  const P root = parse(expression, err);
  if (!root) return false;
  Run r{index, evidence, {}, {}, notes, ""};
  for (size_t k = 0; k < index.items.size(); k++) r.at[index.items[k].label] = k;
  const Run::Set s = r.eval(*root);
  if (!r.err.empty()) { *err = r.err; return false; }
  out->clear();
  for (size_t k : s) out->insert(index.items[k].label);
  return true;
}

std::set<std::string> with_dependencies(const Index& index, const std::set<std::string>& selected) {
  std::map<std::string, const Item*> at;
  for (const auto& i : index.items) at[i.label] = &i;
  std::set<std::string> out = selected;
  std::vector<std::string> todo(selected.begin(), selected.end());
  while (!todo.empty()) {
    const std::string l = todo.back();
    todo.pop_back();
    auto it = at.find(l);
    if (it == at.end()) continue;
    for (const auto& d : it->second->deps) if (at.count(d) && out.insert(d).second) todo.push_back(d);
  }
  return out;
}

}  // namespace farmd::query
