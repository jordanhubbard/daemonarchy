// SPDX-License-Identifier: BSD-2-Clause
// `farmctl build --verify-graph`: proof that the release graph (release_graph.hpp, one `bazel query`) is what Bazel itself would build, per ABI.
// The graph is a union: `query` sees every branch of every select(), so the closure of a label under the graph holds the nodes of both CPUs (the
// arm64 kernel generator was built, and failed, in the amd64 run of 2026-12-25 and blocked 201 nodes). `cquery` under the platform of one ABI sees
// the branch the build takes. For a deterministic sample of the wanted labels the closure under the graph is compared with the cquery closure of each
// ABI; a node only the graph has is EXTRA (over-constraint, or foreign to the ABI), a node only cquery has is MISSING (an edge the graph lacks).
// The comparison and the schedule check are pure functions (no bazel, no workers); run_verify_graph runs the queries on the query worker.
#pragma once
#include <map>
#include <set>
#include <string>
#include <vector>

#include "farm_driver.hpp"
#include "release_dag.hpp"

namespace farmd {
namespace drv {
namespace release {

// n labels of `wanted` (sorted, unique), evenly spread over the sorted list so that every package area is likely to be hit; all of them when n >= size.
// `must` labels are always in (those of `wanted` only). Deterministic.
std::vector<std::string> pick_sample(const std::vector<std::string>& wanted, size_t n, const std::vector<std::string>& must = {});

// The `//` labels of a `query`/`cquery --output=label` text: cquery's trailing " (configuration)" is cut; lines of other repositories, `(null)` source files
// and bazel's own messages are ignored.
std::set<std::string> parse_cquery_labels(const std::string& text);
// `--output=label_kind` lines ("cc_library rule //x:y (config)"): label -> rule class. Kinds that only configure the build (platform, config_setting, ...) are not work.
std::map<std::string, std::string> parse_label_kinds(const std::string& text);
bool is_configuration_kind(const std::string& kind);
// A script's output made of sections `===LABEL===` followed by text: LABEL -> text.
std::map<std::string, std::string> split_sections(const std::string& text);

// True when a label names the other CPU: for abi "amd64" a path or target word `arm64`/`aarch64`, for "aarch64" `amd64`/`x86_64`. A hint for the report only.
bool foreign_to_abi(const std::string& label, const std::string& abi);

struct SampleCompare {
  std::string abi, label;
  bool queried = false;                       // the cquery answered
  std::string error;                          // why not
  size_t graph = 0, cquery = 0;               // sizes of the two closures (rule targets of //)
  std::vector<std::string> extra;             // in the graph's closure, not in cquery's (sorted)
  std::vector<std::string> extra_foreign;     // the part of `extra` that names the other CPU
  std::vector<std::string> missing;           // in cquery's closure, not in the graph's
  std::vector<std::string> missing_implicit;  // the part of `missing` that `query` without --noimplicit_deps has: dropped by the flag
};
// `graph_closure`: closure_of(deps, {label}) (rule nodes of the graph). `cq`: the cquery rule labels of the closure. `implicit`: the same with implicit deps (may be empty).
SampleCompare compare_closure(const std::string& abi, const std::string& label, const std::set<std::string>& graph_closure, const std::set<std::string>& cq,
                              const std::set<std::string>& implicit, bool queried, const std::string& error);

// Drives the scheduler over the graph as the build does (chunks of ready nodes taken, built, repeated) and checks: no node is taken before every dependency
// of it was built, every node is taken exactly once, none is left. Returns the violations (empty: the order is sound); *chunks is how many rounds it took.
std::vector<std::string> check_schedule(const DepMap& deps, size_t chunk_size, size_t* chunks = nullptr);

// Edges the closure comparison cannot see: a dependency that is not a node of the graph at all (a label of deps that is not a key and not external),
// reported as "A -> B". Both ends are `//` labels; B has no entry.
std::vector<std::string> dangling_edges(const DepMap& deps);

// ---- dependencies that exist at build time but not in the graph: pkg-config ---------------------------------------------------------------------------
// An upstream_build sees only the roots of its direct deps (build/rules/dep_env.sh): libcurl.pc `Requires.private: libnghttp2` is not found by a package
// that lists curl but not nghttp2 (nix, PR #1182; freetype2 and libpng: "Package 'zlib', required by 'libpng', not found" in the release run of 2026-12-24).
// Bazel cannot see it, so neither can the graph, and a node that lists A without what A's .pc files require fails on the worker. This is the static check.
// The module names after `Requires:` / `Requires.private:` of a .pc (or .pc.in) text: versions, operators, ${vars}, @subst@ and %subst% dropped.
std::vector<std::string> parse_pc_requires(const std::string& text);
using PcMap = std::map<std::string, std::map<std::string, std::vector<std::string>>>;   // package directory (pkgs/CAT/NAME) -> pc module -> its requires
PcMap scan_pc_files(const std::string& repo);   // every *.pc, *.pc.in under repo/pkgs
struct PcGap { std::string dependent, via, pc, needs; };   // `dependent` lists `via`, whose `pc` requires `needs`, which no direct dependency of `dependent` provides
std::vector<PcGap> pc_requires_gaps(const DepMap& deps, const PcMap& pcs);

struct VerifyReport {
  size_t nodes = 0, edges = 0;
  std::map<std::string, std::vector<SampleCompare>> abis;   // by ABI
  std::vector<std::string> schedule_violations;
  size_t schedule_rounds = 0;
  std::vector<std::string> dangling;
  std::vector<PcGap> pc_gaps;                               // advisory: heuristic by name, never fails the verification
  std::vector<std::string> query_errors;                    // `ERROR:` lines of the queries that built the graph, when known
  std::map<std::string, std::vector<std::string>> incompatible;   // ABI -> sampled-or-wanted labels the build skips as incompatible with it
  bool ok() const;
};
std::string render_verify(const VerifyReport& r);

// Runs the cquery of each ABI for the sample on the query worker (one server, read only: no build) and fills `r->abis`. `deps` is the graph;
// `sample_by_abi` the labels to check per ABI; the platform of an ABI is //build/platforms:freebsd_<abi>, as the workers build with.
void run_verify_graph(Env& env, const FarmConfig& cfg, const Profile& prof, const std::string& commit, const DepMap& deps, const std::map<std::string, std::vector<std::string>>& sample_by_abi, VerifyReport* r);

}  // namespace release
}  // namespace drv
}  // namespace farmd
