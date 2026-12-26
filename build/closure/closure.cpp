// SPDX-License-Identifier: BSD-2-Clause
#include "build/closure/closure.hpp"

#include <algorithm>
#include <regex>
#include <set>
#include <stdexcept>

#include "build/closure/fsutil.hpp"

namespace repo {

const char* const kImported = "imported";
const char* const kSrcWins = "src-wins";
const char* const kNotLanded = "slice-not-landed";
const char* const kLeft = "left-behind";
const char* const kUnconverted = "unconverted";
const char* const kUnresolved = "unresolved";
const char* const kMissing = "missing";
const char* const kReplaced = "replaced-by-shim";

bool RefState::has_target() const { return state == kImported || state == kSrcWins; }

bool is_kmod(const std::string& origin) { return basename_of(origin).find("kmod") != std::string::npos; }

namespace {

// Operator decisions, 2026-12-20: the package-manager ports are replaced by the make and pkg shims instead of being imported.
const std::set<std::string> kReplacedByShim = {"ports-mgmt/daemonarchy-pkg", "ports-mgmt/octopkg"};

// Port origins that are a version alias of a differently named native package.
const std::map<std::string, std::string> kNativeAliases = {
    {"lang/lua54", "pkgs/lang/lua"},
    {"lang/python3", "pkgs/lang/python312"},
};

bool load_json(const std::string& path, farmd::Json* out) {
  std::string text, err;
  if (!read_file(path, &text)) throw std::runtime_error("cannot read " + path);
  if (!farmd::Json::parse(text, out, &err)) throw std::runtime_error(path + ": " + err);
  return true;
}

// package and target name of a //pkg:name label; false when it is not one
bool package_of(const std::string& label, std::string* pkg, std::string* name) {
  if (label.compare(0, 2, "//") != 0) return false;
  std::string rest = label.substr(2);
  size_t c = rest.find(':');
  *pkg = rest.substr(0, c);
  *name = c == std::string::npos ? basename_of(*pkg) : rest.substr(c + 1);
  if (c != std::string::npos && name->empty()) *name = basename_of(*pkg);
  return true;
}

std::string build_file(const std::string& dir) {
  for (const char* n : {"BUILD.bazel", "BUILD"}) {
    std::string p = join(dir, n);
    if (exists(p)) return p;
  }
  return "";
}

}  // namespace

Inputs::Inputs(const std::string& tree, const std::string& ports_tree) : tree_(tree), ports_tree_(ports_tree) {
  // importer provenance: "new_path<TAB>old_path<TAB>..." lines, later files win
  std::string pdir = join(tree, "build/fetch/provenance");
  for (const std::string& f : walk_files(pdir)) {
    if (!ends_with(f, ".tsv")) continue;
    std::string text;
    if (!read_file(f, &text)) continue;
    for (const std::string& line : lines_of(text)) {
      if (line.empty() || line[0] == '#' || trim(line).empty()) continue;
      std::vector<std::string> cols = split(line, '\t');
      if (cols.size() >= 2) prov_[cols[1]] = cols[0];
    }
  }
  load_json(join(tree, "build/ports/ports_index.json"), &ports_);
  load_json(join(tree, "build/fetch/freebsd-path-map.json"), &pathmap_);
  std::string text;
  std::string cpath = join(tree, "docs/roadmap/monorepo-world-member-classification.tsv");
  if (!read_file(cpath, &text)) throw std::runtime_error("cannot read " + cpath);
  std::vector<std::string> ls = lines_of(text);
  std::map<std::string, size_t> head;
  if (!ls.empty()) {
    std::vector<std::string> h = split(ls[0], '\t');
    for (size_t i = 0; i < h.size(); ++i) head[h[i]] = i;
  }
  for (size_t n = 1; n < ls.size(); ++n) {
    if (ls[n].empty()) continue;
    std::vector<std::string> c = split(ls[n], '\t');
    auto col = [&](const char* k) { return head.count(k) && head[k] < c.size() ? c[head[k]] : std::string(); };
    if (col("disposition") == "dedupe-with-port" && !col("port_or_note").empty()) src_wins_.insert({col("port_or_note"), col("label")});
  }
  for (const farmd::Json& r : pathmap_.get("prefix_rules").arr())
    if (r.get("from_repo").str() == "daemonarchy-src") rules_.push_back({r.get("from_prefix").str(), r.get("to_prefix").str()});
  std::stable_sort(rules_.begin(), rules_.end(), [](const auto& a, const auto& b) { return a.first.size() > b.first.size(); });
}

bool Inputs::exists(const std::string& rel) const { return repo::exists(join(tree_, rel)); }

std::string Inputs::excluded(const std::string& old) const {
  for (const farmd::Json& e : pathmap_.get("exclude").arr()) {
    if (e.get("from_repo").str() != "daemonarchy-src") continue;
    std::string prefix = e.get("prefix").str();
    if (old == prefix || starts_with(old, prefix + "/")) {
      bool kept = false;
      for (const farmd::Json& x : e.get("except").arr()) kept = kept || starts_with(old, x.str());
      if (!kept) return e.get("reason").str();
    }
  }
  return "";
}

bool Inputs::rule_target(const std::string& old, std::string* to) const {
  for (const auto& r : rules_) {
    if (starts_with(old, r.first)) {
      *to = r.second;
      return true;
    }
  }
  return false;
}

// State of one old-layout world member label such as //bin/cat:cat.
RefState Inputs::world_member(const std::string& label) const {
  std::string pkg, name;
  package_of(label, &pkg, &name);
  std::string old = pkg + "/BUILD.bazel";
  auto it = prov_.find(old);
  if (it != prov_.end()) {
    if (exists(it->second)) return {kImported, it->second};
    return {kMissing, "provenance says " + it->second + " but the file is not in the tree"};
  }
  std::string why = excluded(pkg);
  if (!why.empty()) return {kLeft, why};
  std::string tgt;
  if (rule_target(old, &tgt)) return {kNotLanded, "maps to " + tgt};
  return {kUnresolved, "no import slice or path rule covers " + pkg};
}

RefState Inputs::bazel_ref(const std::string& label) const {
  std::string pkg, name;
  if (!package_of(label, &pkg, &name)) return {kUnresolved, "label " + label + " is not a //pkg:name label this tool can evaluate"};
  std::string bf = build_file(join(tree_, pkg));
  if (bf.empty()) {
    // a new-layout label that names a package not yet imported might still be an old-layout member
    RefState st = world_member(label);
    if (st.state != kUnresolved) return st;
    return {kMissing, "no BUILD file in " + pkg};
  }
  std::string text;
  read_file(bf, &text);
  std::string rel = bf.substr(tree_.size() + (tree_.back() == '/' ? 0 : 1));
  std::string n = re_escape(name);
  if (std::regex_search(text, std::regex("name\\s*=\\s*\"" + n + "\"")) ||
      std::regex_search(text, std::regex("exports_files\\([^)]*\"" + n + "\""))) {
    return {kImported, rel + " defines " + name};
  }
  return {kMissing, rel + " has no target " + name};
}

// The native pkgs/ directory that provides a port origin, or "". Mapping rule, first hit wins, and only a directory with a BUILD
// file counts: (1) pkgs/<origin>; (1b) an explicit alias for a version-alias origin; (2) pkgs/drivers/<name>, with and without the
// -kmod suffix, for kernel-module origins; (3) pkgs/<category>/<name> for the one category that holds a unique directory called
// <name> (a port moved to another category while keeping its name). A name found in several categories is not guessed.
std::string Inputs::native_dir(const std::string& origin) const {
  std::string name = basename_of(origin);
  std::vector<std::string> cands = {"pkgs/" + origin};
  auto al = kNativeAliases.find(origin);
  if (al != kNativeAliases.end()) cands.push_back(al->second);
  if (is_kmod(origin)) {
    cands.push_back("pkgs/drivers/" + name);
    std::string bare = name;
    for (size_t i; (i = bare.find("-kmod")) != std::string::npos;) bare.erase(i, 5);
    cands.push_back("pkgs/drivers/" + bare);
  }
  for (const std::string& c : cands)
    if (!build_file(join(tree_, c)).empty()) return c;
  std::vector<std::string> found;
  std::string pk = join(tree_, "pkgs");
  if (is_dir(pk)) {
    for (const std::string& cat : listdir(pk)) {
      std::string c = "pkgs/" + cat + "/" + name;
      if (!build_file(join(tree_, c)).empty()) found.push_back(c);
    }
  }
  return found.size() == 1 ? found[0] : "";
}

RefState Inputs::port_state(const std::string& origin) const {
  if (ports_.has(origin)) {
    std::string pkg = ports_.get(origin).get("pkg").str();
    if (!pkg.empty() && !build_file(join(tree_, pkg)).empty()) return {kImported, pkg};
    return {kNotLanded, "index converts it to " + pkg + " but the package is not in the tree"};
  }
  std::string native = native_dir(origin);
  if (!native.empty()) return {kImported, native + " (native import)"};
  auto sw = src_wins_.find(origin);
  if (sw != src_wins_.end()) return {kSrcWins, "source component " + sw->second + " provides it (source wins over ports)"};
  if (!ports_tree_.empty() && repo::exists(join(join(ports_tree_, origin), "Makefile")))
    return {kUnconverted, "port exists in the ports tree, not in the converted index"};
  return {kUnresolved, std::string("not in converted index and classification") + (ports_tree_.empty() ? " (no --ports-tree given)" : "")};
}

RefState Inputs::port_ref(const std::string& origin) const {
  if (kReplacedByShim.count(origin)) return {kReplaced, "replaced by the make and pkg shims; not imported (operator decision)"};
  RefState st = port_state(origin);
  if (is_kmod(origin) && !st.has_target()) st.detail += "; belongs under //pkgs/drivers (operator decision)";
  return st;
}

RefState Inputs::eval_ref(const std::string& ref) const {
  if (starts_with(ref, "bazel:")) return bazel_ref(ref.substr(6));
  if (starts_with(ref, "port:")) return port_ref(ref.substr(5));
  return {kUnresolved, "unknown ref scheme"};
}

}  // namespace repo
