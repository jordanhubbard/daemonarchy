// SPDX-License-Identifier: BSD-2-Clause
// The dependency-graph scheduler of the release builds (docs/release-builds.md, "How the build is scheduled"). A flat list cut into chunks lets every chunk
// build the shared dependencies it reaches first, on whichever worker, again and again, and lets one failed leaf fail every dependent in every chunk.
// Here every node is built exactly once, leaves first; a node becomes READY when all its dependencies are BUILT, so its chunk can find them in the shared
// remote cache; a failed node blocks everything above it (never started), and the report names the root cause.
#pragma once
#include <map>
#include <set>
#include <string>
#include <vector>

namespace farmd {
namespace drv {
namespace sched {

// ---- the graph from `bazel query` ---------------------------------------------------------------------------------------------------------------
// Direct dependencies as the query printed them (`--output=graph`: lines `"A" -> "B"`, A depends on B), external repositories included.
using RawGraph = std::map<std::string, std::set<std::string>>;
void parse_graph(const std::string& dot, RawGraph* g);
// Labels of the main repository (`//...`), one per line (`--output=label`).
std::set<std::string> parse_labels(const std::string& text);
// The edges between the nodes of `nodes`: a dependency path through something that is not in `nodes` (an external repository, a file, a target that is not
// scheduled) counts as an edge between the nodes at its ends.
std::map<std::string, std::set<std::string>> restrict_graph(const RawGraph& g, const std::set<std::string>& nodes);

enum class State { Pending, Ready, Running, Built, Failed, Blocked };
struct Stats { size_t total = 0, pending = 0, ready = 0, running = 0, built = 0, failed = 0, blocked = 0; };

class Scheduler {
 public:
  // deps: node -> its direct dependencies among the nodes (a dependency that is not a key is taken as already built). blocking: the nodes the release
  // blockers need; the others are advisory and are scheduled only when no blocking node is ready.
  Scheduler(const std::map<std::string, std::set<std::string>>& deps, const std::set<std::string>& blocking);

  // Non-empty when the graph has a cycle ("a -> b -> a"): nothing is scheduled.
  const std::string& cycle() const { return cycle_; }
  size_t ready() const { return ready_[0].size() + ready_[1].size(); }
  bool finished() const { return ready() == 0 && running_ == 0; }   // nothing can start and nothing is running: what is left is blocked

  // Up to `want_chunks` chunks of READY nodes, marked RUNNING: at most max_size labels and max_bytes of labels each, blocking nodes first, then by the
  // longest path up to a root and the number of dependents, siblings (nodes with a common dependent) together. The chunks are as small as it takes to
  // give every wanted chunk something to do.
  std::vector<std::vector<std::string>> take(size_t want_chunks, size_t max_size, size_t max_bytes = 2800);
  void built(const std::vector<std::string>& labels);
  // Nodes known to be built before the run (a release ledger): READY or PENDING nodes become BUILT without running, and their dependents are released.
  // Returns how many were taken; running, failed and blocked nodes are left alone.
  size_t seed_built(const std::vector<std::string>& labels);
  void failed(const std::string& label);                 // marks everything above it BLOCKED
  void requeue(const std::vector<std::string>& labels);  // an infrastructure failure: READY again
  // Starts one particular READY node by itself (a suspect node of a chunk that failed without saying which node did); false when it is not ready.
  bool take_one(const std::string& label);
  bool advisory(const std::string& label) const;
  void block_all(const std::string& reason);             // nothing can run for these (no worker): every unfinished node is BLOCKED by `reason`

  bool has(const std::string& label) const { return index_.count(label) != 0; }
  State state(const std::string& label) const;
  Stats stats() const;
  // The root cause a blocked node waits on ("" for any other node), the labels a failed root blocks, and a few of them.
  std::string blocked_by(const std::string& label) const;
  size_t blocked_count(const std::string& root) const;
  std::vector<std::string> blocked_samples(const std::string& root, size_t n) const;
  std::vector<std::string> labels() const;
  size_t level(const std::string& label) const;    // the longest path down to a leaf (0: a leaf)
  size_t height(const std::string& label) const;   // the longest path up to a node nothing depends on

 private:
  struct Node {
    std::string label;
    std::vector<int> deps, rdeps;
    State state = State::Pending;
    int missing = 0, height = 0, level = 0, blocker = -1;   // dependencies not built yet; the root cause that blocks it
    bool advisory = false;
  };
  struct Key {
    int cls, neg_height, neg_rdeps, idx;
    bool operator<(const Key& o) const { return cls != o.cls ? cls < o.cls : neg_height != o.neg_height ? neg_height < o.neg_height : neg_rdeps != o.neg_rdeps ? neg_rdeps < o.neg_rdeps : idx < o.idx; }
  };
  Key key(int i) const { return {nodes_[i].advisory ? 1 : 0, -nodes_[i].height, -static_cast<int>(nodes_[i].rdeps.size()), i}; }
  void make_ready(int i);
  std::vector<Node> nodes_;
  std::map<std::string, int> index_;
  std::set<Key> ready_[2];
  size_t running_ = 0;
  std::string cycle_;
};

}  // namespace sched
}  // namespace drv
}  // namespace farmd
