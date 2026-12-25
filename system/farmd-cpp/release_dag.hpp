// SPDX-License-Identifier: BSD-2-Clause
// The analysis of a release dependency graph: the full transitive closure of the labels a manifest names, computed deterministically from the graph the
// one `bazel query` produced (release_graph.hpp), with what the release engineer needs to trust it: the labels that do not resolve, every cycle, the
// reason each node is in the build (the shortest chain from a manifest root), and the leaves-first levels. Pure functions: no bazel, no workers.
#pragma once
#include <map>
#include <set>
#include <string>
#include <vector>

namespace farmd {
namespace drv {
namespace release {

using DepMap = std::map<std::string, std::set<std::string>>;

struct DagReport {
  std::set<std::string> roots;                        // the wanted labels that are nodes of the graph
  std::vector<std::string> unresolved;                // wanted labels that are not targets (the query could not load them), sorted
  std::set<std::string> nodes;                        // the closure: roots and everything they depend on
  std::vector<std::vector<std::string>> cycles;       // every strongly connected component of more than one node (and self loops), each sorted
  std::map<std::string, std::string> via;             // node -> the node that pulled it in (its dependent on the shortest chain from a root); "" for a root
  std::map<std::string, size_t> level;                // node -> longest path down to a leaf (0: a leaf); a cycle shares one level
  std::vector<std::vector<std::string>> levels;       // levels[0] are the leaves: the order the build takes them in
};

// `deps` is the graph (node -> its direct dependencies; a dependency that is not a key is an external or already built node and is not followed). `roots`
// are the wanted labels, `unresolved` the labels the query could not load (GraphResult::unresolved): a root in it, or not in the graph, is unresolved. Deterministic: same input, same output.
DagReport analyze_dag(const DepMap& deps, const std::vector<std::string>& roots, const std::set<std::string>& unresolved);

// cquery's graph is per label, not per configured target, so a bootstrap shows as a cycle: the cc toolchain depends on the sysroot files, the sysroot is compiled by
// a cc toolchain (a different configuration of the same labels): //build/toolchain -> //build/sysroot:overlay -> ... -> //build/toolchain. The scheduler refuses a cycle.
// Removes every edge inside a strongly connected component (the members are then built in any order, in whatever chunks; Bazel orders them inside a chunk),
// keeps every edge out of it, and makes whatever depends on any member depend on all of them: it waits for the whole component. Returns the components that had edges removed (each sorted).
std::vector<std::vector<std::string>> break_cycles(DepMap* deps);

// The chain from a root to `label`: {root, ..., label} (empty when `label` is not in the closure).
std::vector<std::string> inclusion_path(const DagReport& r, const std::string& label);
// The nodes that are blocked when `label` fails: everything that depends on it, within the closure (sorted).
std::set<std::string> blocked_by_failure(const DepMap& deps, const DagReport& r, const std::string& label);

}  // namespace release
}  // namespace drv
}  // namespace farmd
