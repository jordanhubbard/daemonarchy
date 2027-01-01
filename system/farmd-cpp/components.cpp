// SPDX-License-Identifier: BSD-2-Clause
#include "components.hpp"

#include <fnmatch.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <unistd.h>
#include <set>
#include <sstream>

#include "farm_exec.hpp"
#include "farm_driver.hpp"
#include "json.hpp"
#include "release_build.hpp"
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

namespace {

std::string bazel_bin() {
  const char* env = getenv("BAZEL");
  return env && *env ? env : "bazel";
}

std::string home_path(const std::string& rel) {
  const char* h = getenv("HOME");
  return std::string(h && *h ? h : "/nonexistent") + "/" + rel;
}

std::string slurp(const std::string& path) {
  std::ifstream f(path, std::ios::binary);
  std::ostringstream s;
  s << f.rdbuf();
  return s.str();
}

// The labels each manifest asks for, on either architecture. A manifest that cannot be resolved is said, not left empty.
std::map<std::string, std::set<std::string>> manifest_roots(const std::string& repo, Json* errors) {
  std::map<std::string, std::set<std::string>> out;
  std::unique_ptr<drv::Env> env = drv::make_real_env(repo);
  for (const char* m : {"base", "desktop"}) {
    for (const char* abi : {"amd64", "aarch64"}) {
      drv::release::Loader loader(*env, "HEAD");
      drv::release::Resolved r;
      Json doc;
      std::string name, err;
      if (!loader.load(m, &doc, &name, &err) || !drv::release::resolve(loader, doc, abi, &r, &err)) {
        if (err.find("does not support") == std::string::npos) (*errors)[m] = err;
        continue;
      }
      const auto t = drv::release::targets_for(*env, "HEAD", r.refs, abi);
      out[m].insert(t.labels.begin(), t.labels.end());
    }
    if (out[m].empty() && (*errors).get(m).str().empty()) (*errors)[m] = "it names no target of this tree";
  }
  return out;
}

bool build_index(const std::string& repo, const std::string& commit, Json* out, std::string* err) {
  const std::vector<std::string> in = {"sh", "-c", "cd \"$1\" && shift && exec \"$@\"", "sh", repo, bazel_bin()};
  auto run = [&](std::vector<std::string> args) {
    std::vector<std::string> argv = in;
    argv.insert(argv.end(), args.begin(), args.end());
    return exec_capture(argv, nullptr, 900);
  };
  const ExecResult kinds = run({"query", "//...", "--output=label_kind", "--keep_going"});
  std::vector<Component> all = parse(kinds.out, false);
  if (all.empty()) { *err = kinds.err.empty() ? "bazel query found no component" : kinds.err.substr(0, 2000); return false; }
  std::set<std::string> targets;
  for (const auto& c : all) targets.insert(c.label);
  std::vector<Component> found = all;
  drop_wrappers(&found);
  const ExecResult graph = run({"query", "//...", "--output=graph", "--nograph:factored", "--noimplicit_deps", "--notool_deps", "--keep_going"});
  if (graph.out.empty()) { *err = graph.err.empty() ? "bazel query drew no graph" : graph.err.substr(0, 2000); return false; }

  // a manifest's roots need not be components (a _nix twin, a wrapper, a library): they are nodes while its closure is taken
  Json errors = Json::object();
  const auto roots = manifest_roots(repo, &errors);
  std::vector<Component> nodes = found;
  std::set<std::string> known;
  for (const auto& c : found) known.insert(c.label);
  std::map<std::string, std::vector<std::string>> starts;
  for (const auto& m : roots)
    for (const auto& l : m.second) {
      if (l.size() > 4 && l.compare(l.size() - 4, 4, ":all") == 0) {
        for (const auto& c : found) if ("//" + c.package + ":all" == l) starts[m.first].push_back(c.label);
        continue;
      }
      starts[m.first].push_back(l);
      if (known.insert(l).second) nodes.push_back({l, "", "", ""});
    }
  std::map<std::string, std::set<std::string>> through = component_deps(graph.out, nodes);
  std::map<std::string, std::set<std::string>> member;
  for (const auto& m : starts) {
    std::set<std::string> seen(m.second.begin(), m.second.end());
    std::vector<std::string> todo = m.second;
    while (!todo.empty()) {
      const std::string l = todo.back();
      todo.pop_back();
      for (const auto& d : through[l]) if (seen.insert(d).second) todo.push_back(d);
    }
    for (const auto& l : seen) member[l].insert(m.first);
  }

  std::map<std::string, std::set<std::string>> deps = component_deps(graph.out, found);
  std::map<std::string, Json> sources;
  Json list = Json::array();
  for (const auto& c : found) {
    if (!sources.count(c.package)) {
      Json s = Json::object();
      Json::parse(slurp(repo + "/" + c.package + "/SOURCE.json"), &s, nullptr);
      sources[c.package] = s;
    }
    const Json& s = sources[c.package];
    const std::string nix = c.kind == "nix_pkg" ? c.label : targets.count(c.label + "_nix") ? c.label + "_nix" : "";
    std::set<std::string> in_manifests = member[c.label];
    if (!nix.empty()) in_manifests.insert(member[nix].begin(), member[nix].end());   // a manifest that names the package holds the component
    Json d = Json::array(), ms = Json::array();
    for (const auto& x : deps[c.label]) d.push(x);
    for (const auto& x : in_manifests) ms.push(x);
    list.push(Json(Json::Obj{{"label", Json(c.label)}, {"package", Json(c.package)}, {"name", Json(c.name)}, {"kind", Json(c.kind)},
                             {"version", Json(s.get("version").str())}, {"license", Json(s.get("license").str())}, {"origin", Json(s.get("origin").str())},
                             {"nix", Json(nix)}, {"manifests", ms}, {"deps", d}}));
  }
  *out = Json(Json::Obj{{"commit", Json(commit)}, {"count", Json(static_cast<long long>(found.size()))}, {"components", list}, {"manifest_errors", errors}});
  return true;
}

}  // namespace

bool index(const std::string& repo, Json* out, std::string* err) {
  const ExecResult head = exec_capture({"git", "-C", repo, "rev-parse", "HEAD"});
  const std::string commit = head.rc == 0 ? head.out.substr(0, head.out.find('\n')) : "";
  const ExecResult status = exec_capture({"git", "-C", repo, "status", "--porcelain"});
  const bool clean = !commit.empty() && status.rc == 0 && status.out.empty();
  const std::string dir = home_path(".cache/farmctl"), path = dir + "/index-" + commit + ".json";
  if (clean && Json::parse(slurp(path), out, nullptr) && out->get("components").is_array()) return true;
  if (!build_index(repo, commit, out, err)) return false;
  if (clean) {
    exec_capture({"mkdir", "-p", dir});
    const std::string tmp = path + "." + std::to_string(getpid());
    std::ofstream(tmp, std::ios::binary) << out->dump();
    rename(tmp.c_str(), path.c_str());
  }
  return true;
}

query::Evidence evidence(const std::string& commit) {
  return query::ledger_evidence(home_path(".local/state/farmctl/runs"), home_path(".local/state/farmd/progress"), commit);
}

namespace {

int list_expression(const std::string& expression, const std::string& kind, bool lng, bool graph, bool json) {
  std::string err;
  if (!query::check(expression, &err)) { fprintf(stderr, "farmctl: list: %s\n", err.c_str()); return 2; }
  Json j;
  if (!index(".", &j, &err)) { fprintf(stderr, "farmctl: list: %s\n", err.c_str()); return 1; }
  const query::Index x = query::index_of(j);
  std::set<std::string> selected;
  std::vector<std::string> notes;
  if (!query::select(x, expression, evidence(x.commit), &selected, &notes, &err)) { fprintf(stderr, "farmctl: list: %s\n", err.c_str()); return 1; }
  if (!kind.empty())
    for (const auto& i : x.items) if (i.kind != kind) selected.erase(i.label);
  const std::set<std::string> shown = graph ? query::with_dependencies(x, selected) : selected;
  Json a = Json::array();
  for (const auto& i : x.items) {
    if (!shown.count(i.label)) continue;
    if (json) {
      Json o(Json::Obj{{"label", Json(i.label)}, {"package", Json(i.package)}, {"name", Json(i.name)}, {"kind", Json(i.kind)}});
      if (graph) {
        Json d = Json::array();
        for (const auto& v : i.deps) d.push(v);
        o["deps"] = d;
        o["selected"] = selected.count(i.label) != 0;
      }
      a.push(o);
    } else if (graph) {
      printf("%s:", i.label.c_str());
      for (const auto& v : i.deps) printf(" %s", v.c_str());
      printf("\n");
    } else if (lng) printf("%s\t%s\n", i.label.c_str(), i.kind.c_str());
    else printf("%s\n", i.label.c_str());
  }
  if (json) {
    Json n = Json::array();
    for (const auto& s : notes) n.push(s);
    printf("%s\n", Json(Json::Obj{{"count", Json(static_cast<long long>(shown.size()))}, {"components", a}, {"notes", n}}).dump().c_str());
  }
  for (const auto& s : notes) fprintf(stderr, "farmctl: list: built evidence, %s\n", s.c_str());
  return shown.empty() ? 5 : 0;
}

}  // namespace

int list_command(const std::vector<std::string>& args, bool json) {
  std::vector<std::string> patterns;
  std::string kind;
  bool all = false, every = false, lng = false, graph = false, wrappers = false, whole = false;
  for (size_t i = 0; i < args.size(); i++) {
    const std::string& a = args[i];
    if (a == "--all") all = true;
    else if (a == "--long" || a == "-l") lng = true;
    else if (a == "--every-target") every = true;
    else if (a == "--wrappers") wrappers = true;
    else if (a == "--graph") graph = true;
    else if (a == "--index") whole = true;
    else if (a == "--json") json = true;
    else if (a == "--kind" && i + 1 < args.size()) kind = args[++i];
    else if (a.rfind("-", 0) == 0) { fprintf(stderr, "farmctl: list: unknown option %s\n", a.c_str()); return 2; }
    else patterns.push_back(a);
  }
  if (!all && patterns.empty()) {
    fprintf(stderr, "usage: farmctl list PATTERN...|--all [--kind KIND] [--long] [--wrappers] [--every-target] [--graph] [--json]\n"
                    "  PATTERN  a glob: //pkgs/devel/* matches labels; qt6* matches names and packages\n"
                    "  packaging wrappers (//build/..., and the _nix package of a listed component) are left out unless --wrappers is given or a pattern names //build\n"
                    "  or one expression: path() name() kind() license() version() origin() manifest(base|desktop) built(ABI) packaged(ABI) deps() rdeps()\n"
                    "  joined by and, or, not and ( ), e.g. 'manifest(desktop) and not built(amd64)'\n");
    return 2;
  }
  if (whole) {
    Json j;
    std::string err;
    if (!index(".", &j, &err)) { fprintf(stderr, "farmctl: list: %s\n", err.c_str()); return 1; }
    printf("%s\n", j.dump().c_str());
    return 0;
  }
  if (query::is_expression(patterns)) {
    std::string e;
    for (const auto& p : patterns) e += (e.empty() ? "" : " ") + p;
    return list_expression(e, kind, lng, graph, json);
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
