// SPDX-License-Identifier: BSD-2-Clause
#include "components.hpp"

#include <fnmatch.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <set>
#include <sstream>

#include "farm_exec.hpp"
#include "json.hpp"
#include "sched.hpp"

namespace farmd::components {

bool is_component(const std::string& kind) {
  static const std::set<std::string> kinds = {"upstream_build", "upstream_seed", "daemonarchy_pkg", "kmod_rule", "port_build", "nix_pkg", "nix_install", "data_install"};
  return kinds.count(kind) != 0;
}

bool is_wrapper(const std::string& label) { return label.rfind("//build/", 0) == 0; }

void drop_wrappers(std::vector<Component>* all) {
  std::set<std::string> labels;
  for (const auto& c : *all) labels.insert(c.label);
  all->erase(std::remove_if(all->begin(), all->end(), [&](const Component& c) {
    const size_t n = c.label.size();
    return is_wrapper(c.label) || (c.kind == "nix_pkg" && n > 4 && c.label.compare(n - 4, 4, "_nix") == 0 && labels.count(c.label.substr(0, n - 4)));
  }), all->end());
}

std::string category_of(const std::string& package) {
  const size_t a = package.find('/');
  if (a == std::string::npos) return package;
  if (package.compare(0, a, "pkgs") != 0) return package.substr(0, a);
  return package.substr(0, package.find('/', a + 1));
}

std::vector<Component> parse(const std::string& text, bool every) {
  std::vector<Component> out;
  std::istringstream is(text);
  std::string line;
  while (std::getline(is, line)) {
    std::istringstream f(line);
    std::string kind, word, label;
    if (!(f >> kind >> word >> label) || word != "rule" || label.rfind("//", 0) != 0) continue;
    if (label.rfind("//.", 0) == 0) continue;   // hidden directories hold other checkouts (git worktrees), not components of this one
    // a program of the collection is a component too (//pkgs/core/cat:cat); test programs and build tools elsewhere are not
    const bool program = kind == "cc_binary" && (label.rfind("//pkgs/", 0) == 0 || label.rfind("//system/", 0) == 0) && label.find("/tests/") == std::string::npos &&
                         !(label.size() > 5 && label.compare(label.size() - 5, 5, "_test") == 0);
    if (!every && !program && !is_component(kind)) continue;
    const size_t colon = label.find(':');
    if (colon == std::string::npos) continue;
    out.push_back({label, label.substr(2, colon - 2), label.substr(colon + 1), kind});
  }
  std::sort(out.begin(), out.end(), [](const Component& a, const Component& b) { return a.label < b.label; });
  return out;
}

bool matches(const Component& c, const std::vector<std::string>& patterns) {
  if (patterns.empty()) return true;
  for (const auto& p : patterns) {
    if (p.rfind("//", 0) == 0) { if (fnmatch(p.c_str(), c.label.c_str(), 0) == 0) return true; }
    else if (fnmatch(p.c_str(), c.name.c_str(), 0) == 0 || fnmatch(p.c_str(), c.package.c_str(), 0) == 0) return true;
  }
  return false;
}

bool query(std::vector<Component>* out, bool every, std::string* err) {
  const char* env = getenv("BAZEL");
  ExecResult r = exec_capture({env && *env ? env : "bazel", "query", "//...", "--output=label_kind", "--keep_going"});
  *out = parse(r.out, every);
  if (out->empty() && r.rc != 0) { *err = r.err.empty() ? "bazel query failed" : r.err; return false; }
  return true;
}

std::map<std::string, std::set<std::string>> component_deps(const std::string& graph, const std::vector<Component>& components) {
  drv::sched::RawGraph raw;
  drv::sched::parse_graph(graph, &raw);
  std::set<std::string> nodes;
  for (const auto& c : components) nodes.insert(c.label);
  auto out = drv::sched::restrict_graph(raw, nodes);
  for (const auto& n : nodes) out[n].erase(n);
  return out;
}

int list_command(const std::vector<std::string>& args, bool json) {
  std::vector<std::string> patterns;
  std::string kind;
  bool all = false, every = false, lng = false, graph = false, wrappers = false;
  for (size_t i = 0; i < args.size(); i++) {
    const std::string& a = args[i];
    if (a == "--all") all = true;
    else if (a == "--long" || a == "-l") lng = true;
    else if (a == "--every-target") every = true;
    else if (a == "--wrappers") wrappers = true;
    else if (a == "--graph") graph = true;
    else if (a == "--json") json = true;
    else if (a == "--kind" && i + 1 < args.size()) kind = args[++i];
    else if (a.rfind("-", 0) == 0) { fprintf(stderr, "farmctl: list: unknown option %s\n", a.c_str()); return 2; }
    else patterns.push_back(a);
  }
  if (!all && patterns.empty()) {
    fprintf(stderr, "usage: farmctl list PATTERN...|--all [--kind KIND] [--long] [--wrappers] [--every-target] [--graph] [--json]\n"
                    "  PATTERN  a glob: //pkgs/devel/* matches labels; qt6* matches names and packages\n"
                    "  packaging wrappers (//build/..., and the _nix package of a listed component) are left out unless --wrappers is given or a pattern names //build\n");
    return 2;
  }
  std::vector<Component> found;
  std::string err;
  if (!query(&found, every || !kind.empty(), &err)) { fprintf(stderr, "farmctl: list: %s\n", err.c_str()); return 1; }
  for (const auto& p : patterns) wrappers = wrappers || p.rfind("//build", 0) == 0;
  std::map<std::string, std::set<std::string>> deps;
  std::set<std::string> selected, shown;
  // a wrapper is not a node of the graph either: a path through one still links what is at its ends
  if (!wrappers && !every) drop_wrappers(&found);
  for (const auto& c : found) if (matches(c, patterns) && (kind.empty() || c.kind == kind)) selected.insert(c.label);
  shown = selected;
  if (graph) {
    const char* env = getenv("BAZEL");
    // //... and not deps(//...): what lies between two components is in this repository, and deps() would load every source repository.
    ExecResult r = exec_capture({env && *env ? env : "bazel", "query", "//...", "--output=graph", "--nograph:factored", "--noimplicit_deps", "--notool_deps", "--keep_going"});
    deps = component_deps(r.out, found);
    bool any = false;
    for (const auto& kv : deps) any = any || !kv.second.empty();
    if (!any && r.rc != 0) { fprintf(stderr, "farmctl: list: %s\n", r.err.empty() ? "bazel query failed" : r.err.c_str()); return 1; }
    std::vector<std::string> todo(shown.begin(), shown.end());
    while (!todo.empty()) {
      const std::string l = todo.back();
      todo.pop_back();
      for (const auto& d : deps[l]) if (shown.insert(d).second) todo.push_back(d);
    }
  }
  found.erase(std::remove_if(found.begin(), found.end(), [&](const Component& c) { return !shown.count(c.label); }), found.end());
  if (json) {
    Json a = Json::array();
    for (const auto& c : found) {
      Json o(Json::Obj{{"label", Json(c.label)}, {"package", Json(c.package)}, {"name", Json(c.name)}, {"kind", Json(c.kind)}});
      if (graph) {
        Json d = Json::array();
        for (const auto& x : deps[c.label]) d.push(x);
        o["deps"] = d;
        o["selected"] = selected.count(c.label) != 0;
      }
      a.push(o);
    }
    printf("%s\n", Json(Json::Obj{{"count", Json(static_cast<long long>(found.size()))}, {"components", a}}).dump().c_str());
  } else {
    for (const auto& c : found) {
      if (graph) {
        printf("%s:", c.label.c_str());
        for (const auto& d : deps[c.label]) printf(" %s", d.c_str());
        printf("\n");
      } else if (lng) printf("%s\t%s\n", c.label.c_str(), c.kind.c_str());
      else printf("%s\n", c.label.c_str());
    }
  }
  return found.empty() ? 5 : 0;   // 5: nothing matched (as "not found" elsewhere in farmctl)
}

}  // namespace farmd::components
