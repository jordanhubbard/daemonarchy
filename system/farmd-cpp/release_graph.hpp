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
#include "srcsync.hpp"

namespace farmd {
namespace drv {
namespace release {

// Where graphs are cached: $FARMCTL_CACHE_DIR, else $XDG_CACHE_HOME/farmctl, else ~/.cache/farmctl.
std::string graph_cache_dir();

struct GraphResult {
  std::map<std::string, std::set<std::string>> deps;   // every scheduled node -> its direct dependencies among them
  bool from_cache = false;
  std::string file;                                    // the cache file that holds it (the fleet page draws a running release from it)
  std::string worker;                                  // where the query ran
  double seconds = 0;                                  // how long it took
  size_t edges = 0;
  std::set<std::string> unresolved;                    // wanted labels the query did not resolve (cached as `#unresolved<TAB>label` lines)
  // On-demand source (srcsync.lazy): for each node, the shards (srcsync.hpp) that hold the BUILD file of every package it reaches and every source file it reads, from the
// same query (the closure of its source). Asked for by setting shard_map (the manifest's shards); empty when the graph came from a file that has none.
  std::shared_ptr<const srcsync::ShardMap> shard_map;
  std::map<std::string, std::set<std::string>> shards;
  std::vector<std::string> query_errors;               // the `ERROR:` lines of the queries (a dependency on a target that does not exist drops that edge; cached as `#error<TAB>text` lines)
};
// For each node of `nodes`: the shards of the main-repository targets reachable from it in `raw`, itself included: the one with the BUILD file of each target's package,
// for a label that is not in `rules` (a source file), the one with the file, and the ones with the .bzl files its package loads (`loads`, may be null).
// `rules` null: packages only.
std::map<std::string, std::set<std::string>> shard_closures(const std::map<std::string, std::set<std::string>>& raw, const std::set<std::string>& nodes,
                                                            const srcsync::ShardMap& map, const std::set<std::string>* rules,
                                                            const std::map<std::string, std::set<std::string>>* loads = nullptr);
// The .bzl files of each package from `bazel query 'buildfiles(...)' --output=xml` reduced to lines "B <BUILD label>" and "L <loaded label>" (what the query script
// prints): package -> labels it loads, transitively. A shard closure needs them: a BUILD file reads the .bzl files it loads, and a node's deps() do not list them.
std::map<std::string, std::set<std::string>> parse_loads(const std::string& text);
// The file next to a graph file that holds the shard closures for a shard map (one node per line: label, then its shards, tab separated). false when it cannot be read.
std::string shards_file_for(const std::string& graph_path, const srcsync::ShardMap& map);
bool load_shards_file(const std::string& path, GraphResult* out);
// Loads a graph file (one node per line: label, then its dependencies, tab separated; what the cache holds). false when it cannot be read.
bool load_graph_file(const std::string& path, GraphResult* out);
// With a non-empty `abi` the graph is the one Bazel itself walks for that ABI: `cquery` under //build/platforms:freebsd_<abi> instead of `query`. It has the branch of every
// select() that the ABI takes (not the other CPU's nodes, which the union graph of `query` holds and which the build then builds and can fail on), the nodes that
// toolchain resolution adds (the sysroot every C target links against) and the implicit dependencies. Slower than `query` (it analyses), so an opt-in:
// `farmctl build --abi-graph`. Cached per ABI.
// The worker to run the query on: the one with the most memory (then CPUs) that has the tree. The graph does not depend on the ABI.
const Worker* query_worker(const FarmConfig& cfg);
// The dependency graph for `wanted` (the labels of every ABI) on the tree of the commit, queried once on the best worker: the nodes are the rule targets of the `//` repository that `wanted` depends on (with
// closure false: only `wanted`, whose dependencies elsewhere are taken as built, for --resume), the edges the dependencies between them, also through
// external repositories and files. The query runs once per commit, ABI and label set: the answer is cached. false with *err when it cannot be had.
bool acquire_graph(Env& env, const FarmConfig& cfg, const Profile& prof, const std::string& commit, const std::vector<std::string>& wanted,
                   bool closure, GraphResult* out, std::string* err, const std::string& abi = "");
// The `ERROR:` lines of a bazel stderr, trimmed, unique, at most `max` of them (the query runs with --keep_going and its exit status is not read: these are what it lost).
std::vector<std::string> extract_query_errors(const std::string& text, size_t max = 50);
// On-demand source: the shards a chunk of `labels` on `abi` needs (the function Hooks::closure_shards is). `by_abi` holds, per ABI, the shard closures of
// that ABI's own graph (--abi-graph, which sees the toolchain and implicit edges); `any` those of the single graph. An ABI with a graph of its own uses it,
// else `any`. false for a label the graph did not know: the chunk is given the whole tree, as before.
using ClosureShards = std::map<std::string, std::set<std::string>>;
std::function<bool(const std::string&, const std::vector<std::string>&, std::set<std::string>*)> closure_shards_fn(std::map<std::string, ClosureShards> by_abi, ClosureShards any);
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
