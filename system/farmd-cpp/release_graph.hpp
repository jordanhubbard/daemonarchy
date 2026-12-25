// SPDX-License-Identifier: BSD-2-Clause
// The graph-aware part of `farmctl build`: the dependency graph of the labels per ABI from `bazel query` on a worker (cached), and the Feed that hands
// the fanout driver chunks of READY nodes only (sched.hpp). See docs/release-builds.md, "How the build is scheduled".
#pragma once
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <vector>

#include "farm_driver.hpp"
#include "sched.hpp"

namespace farmd {
namespace drv {
namespace release {

// Where graphs are cached: $FARMCTL_CACHE_DIR, else $XDG_CACHE_HOME/farmctl, else ~/.cache/farmctl.
std::string graph_cache_dir();

struct GraphResult {
  std::map<std::string, std::set<std::string>> deps;   // every scheduled node -> its direct dependencies among them
  bool from_cache = false;
  std::string worker;                                  // where the query ran
  double seconds = 0;                                  // how long it took
  size_t edges = 0;
  std::set<std::string> unresolved;                    // wanted labels the query did not resolve (cached as `#unresolved<TAB>label` lines)
  // On-demand source (srcsync.lazy): for each node, the packages of the main repository that every target it depends on, files included, lives in (the
  // package closure of its source), from the same query. Asked for with want_packages; empty when the graph came from a file that has none.
  bool want_packages = false;
  std::map<std::string, std::set<std::string>> packages;
};
// For each node of `nodes`: the packages ("pkgs/ftp/curl", "" for the root package) of the main-repository targets reachable from it in `raw`, itself included.
std::map<std::string, std::set<std::string>> package_closures(const std::map<std::string, std::set<std::string>>& raw, const std::set<std::string>& nodes);
// The packages file next to a graph file (one node per line: label, then its packages, tab separated). false when it cannot be read.
bool load_packages_file(const std::string& path, GraphResult* out);
// Loads a graph file (one node per line: label, then its dependencies, tab separated; what the cache holds). false when it cannot be read.
bool load_graph_file(const std::string& path, GraphResult* out);
// The worker to run the query on: the one with the most memory (then CPUs) that has the tree. The graph does not depend on the ABI.
const Worker* query_worker(const FarmConfig& cfg);
// The dependency graph for `wanted` (the labels of every ABI) on the tree of the commit, queried once on the best worker: the nodes are the rule targets of the `//` repository that `wanted` depends on (with
// closure false: only `wanted`, whose dependencies elsewhere are taken as built, for --resume), the edges the dependencies between them, also through
// external repositories and files. The query runs once per commit, ABI and label set: the answer is cached. false with *err when it cannot be had.
bool acquire_graph(Env& env, const FarmConfig& cfg, const Profile& prof, const std::string& commit, const std::vector<std::string>& wanted,
                   bool closure, GraphResult* out, std::string* err);
// The labels of `roots` and everything they depend on within `deps`.
std::set<std::string> closure_of(const std::map<std::string, std::set<std::string>>& deps, const std::vector<std::string>& roots);

struct FailInfo { std::string worker, task, note; };

class GraphFeed : public fanout::Feed {
 public:
  GraphFeed(size_t chunk_size, int advisory_priority) : chunk_(chunk_size), advisory_priority_(advisory_priority) {}
  // false with a description of the cycle when the graph has one.
  bool add_abi(const std::string& abi, const std::map<std::string, std::set<std::string>>& deps, const std::set<std::string>& blocking, std::string* cycle);

  std::vector<std::string> abis() override;
  std::vector<fanout::FedChunk> pull(const std::string& abi, size_t want) override;
  size_t ready(const std::string& abi) override;
  void done(const fanout::Chunk& c) override;
  bool finished() override;
  void abandon(const std::string& abi, const std::string& why) override;

  // Called with `mu` held for every node whose fate is decided: event "node_built" or "node_failed", the ABI, the label, and where it ran (the release ledger).
  std::function<void(const std::string& ev, const std::string& abi, const std::string& label, const FailInfo& where)> on_node;

  std::mutex mu;   // guards everything below; hold it to read the scheduler
  std::map<std::string, std::unique_ptr<sched::Scheduler>> sched;
  std::map<std::string, std::map<std::string, FailInfo>> failed;   // by ABI, by root label
 private:
  size_t chunk_;
  int advisory_priority_;
  std::map<std::string, std::deque<std::string>> singles_;         // nodes of a chunk that failed without saying which: tried one by one
  std::set<std::string> single_tried_;
};

}  // namespace release
}  // namespace drv
}  // namespace farmd
