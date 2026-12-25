// nixtool index and nixtool port-index: the closure indexes of nix_system_index (build/nix/index.py) and nix_ports_index
// (build/nix/ports/nixindex.py), which this replaces. Same inputs, same outputs, byte for byte.
#include <sys/types.h>
#include <dirent.h>

#include <cerrno>
#include <cstdio>
#include <algorithm>
#include <array>
#include <cstring>
#include <functional>
#include <iostream>
#include <map>
#include <set>

#include "build/tools/nixtool.h"
#include "build/tools/util.h"
#include "pkgs/sysutils/daemonarchy-pkg/dnix/json.h"

namespace bt {
namespace {

using dnix::Json;

Json jstr(const std::string &s) { Json j; j.type = Json::String; j.s = s; return j; }
Json jint(int64_t v) { Json j; j.type = Json::Int; j.i = v; return j; }
Json jobj() { Json j; j.type = Json::Object; return j; }
Json jarr() { Json j; j.type = Json::Array; return j; }
template <class C>
Json jstrs(const C &c) { Json a = jarr(); for (const auto &s : c) a.a.push_back(jstr(s)); return a; }

const std::map<std::string, int> kRank = {{"bootstrap", 0}, {"kernel", 1}, {"core", 2}, {"system", 3}, {"app", 4}};
const std::set<std::string> kExternal = {"cargo", "gomod", "pypi", "npm", "swift"};
const std::set<std::string> kRestricted = {"bootstrap", "kernel", "core"};

std::string nix_attr(std::string p) {
  for (char &c : p) if (c == '/' || c == '-' || c == '.') c = '_';
  return p;
}

std::vector<std::string> strings_of(const Json &j, const char *key) {
  std::vector<std::string> out;
  const Json *a = j.find(key);
  if (a && a->is(Json::Array)) for (const auto &x : a->a) out.push_back(x.s);
  return out;
}

}  // namespace

int index_main(const Args &argv) {
  Opts o = parse_opts(argv, {"--list", "--out-nix", "--out-unresolved", "--out-report", "--out-names", "--ignore-soname"}, {"--allow-unresolved"});
  for (const char *req : {"--list", "--out-nix", "--out-unresolved", "--out-report", "--out-names"})
    if (!o.has(req)) throw Fail(std::string("the following arguments are required: ") + req);
  bool allow = o.flags.count("--allow-unresolved") > 0;
  std::set<std::string> ignored(o.all("--ignore-soname").begin(), o.all("--ignore-soname").end());
  std::map<std::string, Json> packages;
  std::map<std::string, std::string> pkg_dirs;

  for (const auto &line : splitlines(read_file(o.get("--list")))) {
    if (strip(line).empty()) continue;
    size_t tab = line.find('\t');
    if (tab == std::string::npos) throw Fail("bad list row '" + line + "'");
    std::string pkg_dir = line.substr(0, tab), meta_path = line.substr(tab + 1);
    Json meta = Json::parse(read_file(meta_path));
    std::string pname = meta.at("pname").s;
    if (packages.count(pname)) {
      std::cerr << "error: duplicate package pname '" << pname << "'\n";
      return 1;
    }
    std::string stratum = meta.find("stratum") ? meta.at("stratum").s : "system";
    if (!kRank.count(stratum)) {
      std::cerr << "error: package '" << pname << "' has unknown stratum '" << stratum << "'\n";
      return 1;
    }
    if (!meta.find("stratum")) meta.set("stratum", jstr(stratum));
    if (!meta.find("compiled_deps")) meta.set("compiled_deps", jarr());
    packages[pname] = meta;
    pkg_dirs[pname] = pkg_dir;
  }

  std::map<std::string, std::string> soname_owner;
  std::vector<std::string> dup_errors;
  for (const auto &kv : packages) {
    for (const auto &so : strings_of(kv.second, "provides")) {
      auto it = soname_owner.find(so);
      if (it != soname_owner.end() && it->second != kv.first) dup_errors.push_back("duplicate-soname\t" + so + "\t" + it->second + "\t" + kv.first);
      else soname_owner[so] = kv.first;
    }
  }
  std::map<std::string, std::vector<std::string>> kbi_owner;
  for (const auto &kv : packages)
    for (const auto &k : strings_of(kv.second, "kbi_provides")) kbi_owner[k].push_back(kv.first);

  std::vector<std::string> unresolved = dup_errors;
  std::map<std::string, std::vector<std::string>> resolved_edges;
  std::map<std::string, Json> compiled_index;
  std::map<std::string, std::set<std::string>> versions_by_eco_name;
  struct Rec { std::string eco, name, ver; std::vector<std::string> licenses, sha256s, used_by; };
  std::map<std::string, Rec> recs;

  for (const auto &kv : packages) {
    const std::string &pname = kv.first;
    const Json &meta = kv.second;
    std::string stratum = meta.at("stratum").s;
    int rank = kRank.at(stratum);
    std::set<std::string> deps;
    for (const auto &so : strings_of(meta, "needs")) {
      if (ignored.count(so)) continue;
      auto it = soname_owner.find(so);
      if (it == soname_owner.end()) unresolved.push_back("missing-soname\t" + pname + "\t" + so);
      else if (it->second != pname) deps.insert(it->second);
    }
    for (const auto &rdep : strings_of(meta, "rdeps")) {
      if (!packages.count(rdep)) unresolved.push_back("missing-rdep\t" + pname + "\t" + rdep);
      else if (rdep != pname) deps.insert(rdep);
    }
    for (const auto &kbi : strings_of(meta, "kbi_requires")) {
      auto it = kbi_owner.find(kbi);
      if (it == kbi_owner.end() || it->second.empty()) unresolved.push_back("missing-kbi\t" + pname + "\t" + kbi);
      else for (const auto &prov : it->second) if (prov != pname) deps.insert(prov);
    }
    for (const auto &dep : deps) {
      const std::string dep_stratum = packages.at(dep).at("stratum").s;
      if (kRank.at(dep_stratum) > rank) unresolved.push_back("stratum-violation\t" + pname + "(" + stratum + ")\t" + dep + "(" + dep_stratum + ")");
    }
    for (const auto &entry : strings_of(meta, "compiled_deps")) {
      size_t c = entry.find(':');
      std::string eco = entry.substr(0, c), rest = entry.substr(c + 1);
      auto parts = split(rest, ':');
      std::string name_ver = parts[0];
      size_t at = name_ver.rfind('@');
      std::string dep_name = name_ver.substr(0, at), ver = name_ver.substr(at + 1);
      std::string lic = parts.size() > 1 ? parts[1] : "", sha = parts.size() > 2 ? parts[2] : "";
      if (kRestricted.count(stratum) && kExternal.count(eco)) unresolved.push_back("ecosystem-violation\t" + pname + "(" + stratum + ")\t" + eco + ":" + dep_name + "@" + ver);
      std::string key = eco + ":" + dep_name + "@" + ver;
      Rec &rec = recs[key];
      rec.eco = eco; rec.name = dep_name; rec.ver = ver;
      if (!lic.empty() && std::find(rec.licenses.begin(), rec.licenses.end(), lic) == rec.licenses.end()) rec.licenses.push_back(lic);
      if (!sha.empty() && std::find(rec.sha256s.begin(), rec.sha256s.end(), sha) == rec.sha256s.end()) rec.sha256s.push_back(sha);
      if (std::find(rec.used_by.begin(), rec.used_by.end(), pname) == rec.used_by.end()) rec.used_by.push_back(pname);
      versions_by_eco_name[eco + ":" + dep_name].insert(ver);
    }
    resolved_edges[pname] = std::vector<std::string>(deps.begin(), deps.end());
  }
  Json compiled = jobj();
  for (auto &kv : recs) {
    auto &r = kv.second;
    std::sort(r.licenses.begin(), r.licenses.end());
    std::sort(r.sha256s.begin(), r.sha256s.end());
    std::sort(r.used_by.begin(), r.used_by.end());
    Json j = jobj();
    j.set("ecosystem", jstr(r.eco));
    j.set("name", jstr(r.name));
    j.set("version", jstr(r.ver));
    j.set("licenses", jstrs(r.licenses));
    j.set("sha256s", jstrs(r.sha256s));
    j.set("used_by", jstrs(r.used_by));
    compiled.set(kv.first, j);
  }
  Json multi = jobj();
  for (const auto &kv : versions_by_eco_name) if (kv.second.size() > 1) multi.set(kv.first, jstrs(kv.second));

  std::sort(unresolved.begin(), unresolved.end());
  write_file(o.get("--out-unresolved"), unresolved.empty() ? "" : join_lines(unresolved, "\n") + "\n");

  std::string nix =
      "# Generated by //build/nix:nix_system_index (MONO-001).\n"
      "# Unified Daemonarchy package graph: in-tree, kernel, driver and upstream packages share one index.\n"
      "{ system ? builtins.currentSystem, builderShell ? builtins.path { path = /rescue; name = \"rescue\"; } }:\n"
      "let self = {\n";
  for (const auto &kv : packages) {
    std::string dep_exprs;
    const auto &edges = resolved_edges[kv.first];
    for (size_t i = 0; i < edges.size(); i++) dep_exprs += (i ? " " : "") + std::string("self.\"") + edges[i] + "\"";
    nix += "  \"" + kv.first + "\" = import ./" + pkg_dirs[kv.first] + " { inherit system builderShell; deps = [ " + dep_exprs + " ]; };\n";
  }
  nix += "}; in self\n";
  write_file(o.get("--out-nix"), nix);

  std::set<std::string> taken;
  std::vector<std::array<std::string, 4>> name_rows;
  auto add_name = [&](const std::string &key, const std::string &pname, const std::string &version) {
    if (!key.empty() && !taken.count(key)) {
      taken.insert(key);
      name_rows.push_back({key, nix_attr(pname), pname, version});
    }
  };
  for (const auto &kv : packages) {
    add_name(kv.first, kv.first, kv.second.at("version").s);
    add_name(kv.second.at("origin").s, kv.first, kv.second.at("version").s);
  }
  for (const auto &kv : packages)
    for (const auto &alias : strings_of(kv.second, "aliases")) add_name(alias, kv.first, kv.second.at("version").s);
  std::sort(name_rows.begin(), name_rows.end());
  std::string names;
  for (const auto &r : name_rows) names += r[0] + "\t" + r[1] + "\t" + r[2] + "\t" + r[3] + "\n";
  write_file(o.get("--out-names"), names);

  std::map<std::string, std::vector<std::string>> owners, strata;
  for (const auto &kv : packages) {
    owners[kv.second.at("owner").s].push_back(kv.first);
    strata[kv.second.at("stratum").s].push_back(kv.first);
  }
  auto group = [](const std::map<std::string, std::vector<std::string>> &m) {
    Json j = jobj();
    for (const auto &kv : m) j.set(kv.first, jstrs(kv.second));
    return j;
  };
  auto perms_hit = [&](const std::set<std::string> &want) {
    std::vector<std::string> out;
    for (const auto &kv : packages)
      for (const auto &w : strings_of(kv.second, "license_perms"))
        if (want.count(w)) { out.push_back(kv.first); break; }
    return out;
  };
  Json report = jobj();
  report.set("schema", jstr("daemonarchy/unified-package-index@1"));
  report.set("package_count", jint((int64_t)packages.size()));
  report.set("unresolved_count", jint((int64_t)unresolved.size()));
  report.set("unresolved", jstrs(unresolved));
  Json sop = jobj();
  for (const auto &kv : soname_owner) sop.set(kv.first, jstr(kv.second));
  report.set("soname_providers", sop);
  Json kp = jobj();
  for (auto &kv : kbi_owner) { auto v = kv.second; std::sort(v.begin(), v.end()); kp.set(kv.first, jstrs(v)); }
  report.set("kbi_providers", kp);
  report.set("owners", group(owners));
  report.set("strata", group(strata));
  report.set("no_redistribute", jstrs(perms_hit({"no-pkg-mirror", "no-dist-mirror"})));
  report.set("no_sell", jstrs(perms_hit({"no-pkg-sell", "no-dist-sell"})));
  report.set("compiled_deps_index", compiled);
  report.set("multi_version_deps", multi);
  Json pk = jobj();
  for (const auto &kv : packages) {
    Json m = kv.second;
    m.set("deps", jstrs(resolved_edges[kv.first]));
    pk.set(kv.first, m);
  }
  report.set("packages", pk);
  write_file(o.get("--out-report"), report.pretty(2, true) + "\n");

  if (!unresolved.empty() && !allow) {
    for (const auto &item : unresolved) std::cerr << "error: unresolved closure entry: " << item << "\n";
    return 1;
  }
  return 0;
}

// nixtool port-index LIST OUT.nix OUT.unresolved OUT.report
int port_index_main(const Args &a) {
  if (a.size() != 4) throw Fail("usage: nixtool port-index LIST OUT.nix OUT.unresolved OUT.report");
  struct Pk { std::string pn, dir, prov, need, rd; };
  std::vector<Pk> pk;
  for (const auto &line : split(read_file(a[0]), '\n')) {
    if (line.empty()) continue;
    auto f = split(line, '\t');
    if (f.size() != 5) throw Fail("bad list row '" + line + "'");
    pk.push_back({f[0], f[1], f[2], f[3], f[4]});
  }
  auto words = [](const std::string &path) {
    std::vector<std::string> out;
    for (const auto &l : split(read_file(path), '\n')) {
      std::string w = strip(l);
      if (!w.empty()) out.push_back(w);
    }
    return out;
  };
  std::map<std::string, std::string> provider;
  for (const auto &p : pk) for (const auto &so : words(p.prov)) provider.emplace(so, p.pn);
  std::set<std::string> base;
  for (const char *d : {"/lib", "/usr/lib"}) {
    if (DIR *dir = opendir(d)) {
      while (struct dirent *e = readdir(dir)) if (strcmp(e->d_name, ".") && strcmp(e->d_name, "..")) base.insert(e->d_name);
      closedir(dir);
    }
  }
  std::set<std::string> names;
  for (const auto &p : pk) names.insert(p.pn);
  std::map<std::string, std::vector<std::string>> edges;
  std::set<std::pair<std::string, std::string>> unresolved;
  long nbase = 0;
  auto has = [](const std::vector<std::string> &v, const std::string &x) { return std::find(v.begin(), v.end(), x) != v.end(); };
  for (const auto &p : pk) {
    std::vector<std::string> deps;
    for (const auto &o : words(p.rd)) if (names.count(o) && o != p.pn && !has(deps, o)) deps.push_back(o);
    for (const auto &so : words(p.need)) {
      auto it = provider.find(so);
      if (it == provider.end()) {
        if (base.count(so)) nbase++;
        else unresolved.insert({p.pn, so});
      } else if (it->second != p.pn && !has(deps, it->second)) {
        deps.push_back(it->second);
      }
    }
    std::sort(deps.begin(), deps.end());
    edges[p.pn] = deps;
  }
  // cycles: depth-first search, an edge to a package on the current path is dropped
  std::map<std::string, int> state;
  std::vector<std::pair<std::string, std::string>> dropped;
  for (const auto &rootkv : std::map<std::string, std::vector<std::string>>(edges)) {
    const std::string &root = rootkv.first;
    if (state.count(root)) continue;
    struct Frame { std::string n; std::vector<std::string> it; size_t pos; };
    std::vector<Frame> stack;
    stack.push_back({root, edges[root], 0});
    state[root] = 1;
    while (!stack.empty()) {
      Frame &fr = stack.back();
      bool descended = false;
      while (fr.pos < fr.it.size()) {
        std::string m = fr.it[fr.pos++];
        auto st = state.find(m);
        if (st != state.end() && st->second == 1) {
          dropped.push_back({fr.n, m});
          auto &e = edges[fr.n];
          e.erase(std::remove(e.begin(), e.end(), m), e.end());
        } else if (st == state.end()) {
          state[m] = 1;
          stack.push_back({m, edges[m], 0});
          descended = true;
          break;
        }
      }
      if (!descended) { state[stack.back().n] = 2; stack.pop_back(); }
    }
  }
  std::string nix =
      "# Generated by //nix:nix_port.bzl. Every port package of the tree; deps come from RUN_DEPENDS and LIB_DEPENDS and from the DT_NEEDED entries of the installed ELF files.\n"
      "{ system ? builtins.currentSystem }:\n"
      "let rescue = builtins.path { path = /rescue; name = \"rescue\"; }; self = {\n";
  for (const auto &p : pk) {
    std::string d;
    for (const auto &x : edges[p.pn]) d += " self.\"" + x + "\"";
    nix += "  \"" + p.pn + "\" = import ./" + p.dir + " { inherit rescue; deps = [" + d + " ]; };\n";
  }
  nix += "}; in self\n";
  write_file(a[1], nix);
  std::string un;
  for (const auto &x : unresolved) un += x.first + "\t" + x.second + "\n";
  write_file(a[2], un);
  size_t nedges = 0;
  for (const auto &kv : edges) nedges += kv.second.size();
  std::string rep = "packages " + std::to_string(pk.size()) + "\nedges " + std::to_string(nedges) + "\nneeded sonames of the base system " + std::to_string(nbase) +
                    "\nunresolved " + std::to_string(unresolved.size()) + "\n";
  for (const auto &d : dropped) rep += "cycle edge dropped " + d.first + " -> " + d.second + "\n";
  write_file(a[3], rep);
  return 0;
}

}  // namespace bt
