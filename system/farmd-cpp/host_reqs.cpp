// SPDX-License-Identifier: BSD-2-Clause
#include "host_reqs.hpp"

#include <sys/stat.h>

#include <fstream>
#include <sstream>

#include "package_gate.hpp"
#include "release_graph.hpp"
#include "sha256.hpp"

namespace farmd {
namespace drv {
namespace {
std::string attr_of(const std::string& line, const std::string& name) {
  size_t a = line.find(" " + name + "=\"");
  if (a == std::string::npos) return "";
  a += name.size() + 3;
  size_t b = line.find('"', a);
  return b == std::string::npos ? "" : line.substr(a, b - a);
}

// `echo ===MARK===; bazel query ...; echo rc=$?` for one query, answered as the text between the markers; false when it did not finish (rc 0, or 3:
// --keep_going lost a target).
bool query(Env& env, const FarmConfig& c, const Worker& w, const std::string& commit, const std::string& q, const std::string& output, std::string* out, std::string* err) {
  auto d = dirs(c, w, commit);
  std::string startup = "--host_jvm_args=-Dfile.encoding=UTF-8 --host_jvm_args=-Dsun.jnu.encoding=UTF-8 --output_user_root=" + d.second + "/query";
  std::string script = "cd " + d.first + " && export PATH=$HOME/bz/bin:$PATH LANG=C.UTF-8 LC_ALL=C.UTF-8 && Q=$(mktemp) && cat > $Q && echo '===HOSTREQ===' && "
                       "{ bazel " + startup + " query --keep_going --query_file=$Q --output=" + output + " 2>$Q.err; echo \"===RC $?===\"; }; tail -c 600 $Q.err >&2; "
                       "bazel " + startup + " shutdown >/dev/null 2>&1; rm -f $Q $Q.err";
  ExecResult r = env.rsh(w, script, &q, 3600);
  size_t a = r.out.find("===HOSTREQ==="), b = r.out.rfind("===RC ");
  if (a == std::string::npos || b == std::string::npos || b < a || (r.out.compare(b, 11, "===RC 0===\n") != 0 && r.out.compare(b, 10, "===RC 3===") != 0)) {
    *err = w.name + ": the host requirement query did not finish: " + r.err.substr(0, 600);
    return false;
  }
  *out = r.out.substr(a + 13, b - a - 13);
  return true;
}

std::string quoted_set(const std::set<std::string>& labels) {
  std::string s = "set(";
  for (const auto& l : labels) s += "\"" + l + "\"\n";
  return s + ")";
}
}  // namespace

std::string canonical_label(const std::string& l) {
  if (l.rfind("//", 0) != 0 || l.find(':') != std::string::npos) return l;
  size_t s = l.rfind('/');
  return l + ":" + l.substr(s + 1);
}

std::vector<std::string> HostRequirements::of(const std::vector<std::string>& targets) const {
  std::set<std::string> got(baseline.begin(), baseline.end());
  for (const auto& kv : need)
    for (const auto& t : targets)
      if (kv.second.count(canonical_label(t))) { got.insert(kv.first); break; }
  return {got.begin(), got.end()};
}

std::map<std::string, std::set<std::string>> parse_declarations(const std::string& xml) {
  std::map<std::string, std::set<std::string>> out;
  std::istringstream is(xml);
  std::string line, rule;
  bool in_list = false;
  while (std::getline(is, line)) {
    if (line.find("<rule ") != std::string::npos) { rule = attr_of(line, "name"); in_list = false; }
    else if (line.find("<list name=\"host_packages\"") != std::string::npos) in_list = line.find("/>") == std::string::npos;
    else if (line.find("</list>") != std::string::npos) in_list = false;
    else if (in_list && !rule.empty() && line.find("<string ") != std::string::npos) {
      std::string v = attr_of(line, "value");
      if (valid_package_name(v)) out[rule].insert(v);
    }
  }
  return out;
}

bool acquire_host_requirements(Env& env, const FarmConfig& c, const Profile& p, const std::string& commit, const std::vector<std::string>& targets,
                               HostRequirements* out, std::string* err) {
  out->baseline = p.host_packages;
  out->need.clear();
  if (!out->active() || targets.empty()) return true;
  std::set<std::string> all;
  for (const auto& t : targets) all.insert(canonical_label(t));
  std::string key = commit;
  for (const auto& l : all) key += "\n" + l;
  const std::string dir = release::graph_cache_dir(), path = dir + "/hostreq-" + sha256_hex(key).substr(0, 24) + ".tsv";
  {
    std::ifstream f(path);
    std::string line;
    bool ended = false;
    while (std::getline(f, line)) {
      if (line == "#end") { ended = true; break; }
      std::istringstream is(line);
      std::string pkg, l;
      is >> pkg;
      while (is >> l) out->need[pkg].insert(l);
    }
    if (ended) return true;
    out->need.clear();
  }
  const Worker* w = release::query_worker(c);
  if (!w) { *err = "no worker to run the host requirement query on"; return false; }
  if (c.lazy_shards) {   // the query reads every package of the closure: that one worker has the whole tree
    std::string why = LazyTrees(env, c, commit).ensure(*w, srcsync_all_shards(c));
    if (!why.empty()) env.log("host requirements: cannot give " + w->name + " the whole tree (" + why + "); the query may fail");
  }
  const std::string closure = "deps(" + quoted_set(all) + ")";
  std::string xml;
  // attr() sees a list as "[a, b]": "\[.+\]" is a list that is not empty
  if (!query(env, c, *w, commit, "attr(host_packages, \"\\[.+\\]\", " + closure + ")", "xml", &xml, err)) return false;
  std::map<std::string, std::set<std::string>> declarers;   // package -> the rules that declare it
  for (const auto& kv : parse_declarations(xml)) for (const auto& pkg : kv.second) declarers[pkg].insert(kv.first);
  std::map<std::set<std::string>, std::vector<std::string>> groups;   // packages declared by the same rules are asked for once
  for (const auto& kv : declarers) groups[kv.second].push_back(kv.first);
  for (const auto& g : groups) {
    std::string labels;
    if (!query(env, c, *w, commit, "rdeps(" + closure + ", " + quoted_set(g.first) + ")", "label", &labels, err)) return false;
    std::istringstream is(labels);
    std::string l;
    std::set<std::string> who = g.first;
    while (is >> l) if (l.rfind("//", 0) == 0) who.insert(l);
    for (const auto& pkg : g.second) out->need[pkg] = who;
  }
  for (size_t i = 1; i <= dir.size(); i++) if (i == dir.size() || dir[i] == '/') mkdir(dir.substr(0, i).c_str(), 0755);
  std::ofstream f(path + ".tmp");
  for (const auto& kv : out->need) { f << kv.first; for (const auto& l : kv.second) f << ' ' << l; f << '\n'; }
  f << "#end\n";
  f.close();
  rename((path + ".tmp").c_str(), path.c_str());
  return true;
}

}  // namespace drv
}  // namespace farmd
