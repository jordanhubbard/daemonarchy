// SPDX-License-Identifier: BSD-2-Clause
// The dependency graphs the fleet page draws. A graph can hold thousands of nodes, so the page is never sent one whole: aggregate() folds it by label path
// (//pkgs, //pkgs/devel, //pkgs/devel/x, then the targets) into at most `max_nodes` boxes under `focus`, with the edges and state counts of what each holds.
// The same view serves the components of the tree and what a running release has still to build.
#pragma once
#include <map>
#include <set>
#include <string>
#include <vector>

#include "json.hpp"

namespace farmd::dag {

struct Graph {
  std::map<std::string, std::set<std::string>> deps;   // every node -> the nodes it depends on
  std::map<std::string, std::string> state;            // node -> state ("" when the graph has none)
  std::set<std::string> selected;                      // the nodes a pattern asked for (the others are there as dependencies); empty: not said
};

// The label path of a label: //pkgs/devel/qt6-base:qt6-base -> {pkgs, devel, qt6-base, :qt6-base}.
std::vector<std::string> path_of(const std::string& label);

// {"focus", "total" (nodes under focus), "states": {state: n}, "nodes": [{id, name, leaf, count, selected, external, states}], "edges": [{from, to, count}]}.
// A node that is not a leaf is a folder of the label path: ask again with focus = its id to open it. "from" depends on "to". Nodes outside the focus that
// are direct dependencies of nodes inside it are folded to two levels and marked external.
Json aggregate(const Graph& g, const std::string& focus, size_t max_nodes);

// The text of a release graph file (one node per line: label, then its dependencies, tab separated; "#..." lines are notes).
std::map<std::string, std::set<std::string>> parse_graph_tsv(const std::string& text);

// What a release still has to build of one ABI: the graph, with each node's state from the run's ledger and the labels of its running tasks.
// states: "running", "failed", "blocked", "ready" (every dependency is built), "waiting"; built nodes are left out unless `with_built`.
Graph remaining(const std::map<std::string, std::set<std::string>>& deps, const std::string& ledger, const std::string& abi, const std::set<std::string>& running,
                bool with_built, size_t* built);

// Every node a ledger says anything about for an ABI.
std::set<std::string> labels_in(const std::string& ledger, const std::string& abi);

// The nodes a ledger says are built for an ABI.
std::set<std::string> built_in(const std::string& ledger, const std::string& abi);

}  // namespace farmd::dag
