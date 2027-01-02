// SPDX-License-Identifier: BSD-2-Clause
// `farmctl build world|ports|release`: the release engineer's builds on the farm, driven by distribution manifests
// (docs/release-builds.md, docs/roadmap/farm-submission-collection.md, docs/roadmap/distribution-manifests.md).
//
//   world    the base manifest: every member of //:world and the rest of the base closure          (gate: blocking)
//   ports    the everything manifest: base, desktop and every buildable package that is not pruned  (gate: advisory)
//   release  base and desktop, blocking, with everything running behind them at a lower priority    (gate: advisory)
//
// The targets of a manifest are its resolved roots per ABI. They are built through the fanout driver (fanout.cpp): chunks placed by each
// worker's own room, retried on infrastructure failures, a failing package never stops the rest. The result is reported per manifest and per
// ABI, with the gate of each manifest, and the exit status says whether a release blocker failed.
#pragma once
#include <map>
#include <string>
#include <vector>

#include "farm_driver.hpp"
#include "json.hpp"

namespace farmd {
namespace drv {
namespace release {

// Exit statuses of `farmctl build`.
enum Exit { kOk = 0, kBlockerFailed = 1, kUsage = 2, kAdvisoryFailed = 3, kInterrupted = 130 };

// "blocking" for base and desktop (release blockers), "advisory" for everything else (everything, a manifest of your own, a targets file).
std::string default_gate(const std::string& manifest_name);

// ---- manifests -----------------------------------------------------------------------------------------------------------------------------
// Problems of a manifest against the schema of build/closure/manifest.schema.json (unknown keys, bad names, bad refs); empty when it is valid.
std::vector<std::string> validate_manifest(const Json& m);

// Where manifests come from: the profiles/ directory of the commit (`git show COMMIT:profiles/NAME.manifest.json`), a FILE given by path, and
// the directory of such a FILE for the manifests it includes.
class Loader {
 public:
  Loader(Env& env, std::string commit) : env_(env), commit_(std::move(commit)) {}
  // NAME or a path ending in .json; the manifest's own name is *name.
  bool load(const std::string& spec, Json* m, std::string* name, std::string* err);
  bool by_name(const std::string& name, Json* m, std::string* err);
 private:
  Env& env_;
  std::string commit_;
  std::map<std::string, Json> cache_;
  std::vector<std::string> dirs_;
};

struct Resolved {
  std::string name, title;
  std::vector<std::string> arches;                       // the manifest's own
  std::vector<std::string> refs;                         // the composition for one ABI: includes first, each ref once, exclusions applied
};
// The default roots and the roots of default components of `name` and everything it includes, for one ABI. false with *err on a cycle, a missing
// manifest or an ABI the manifest does not support.
bool resolve(Loader& loader, const Json& manifest, const std::string& abi, Resolved* out, std::string* err);

// The graph node of a shipped manifest for one ABI is kManifestNodePrefix + NAME + "-" + ABI (//build/manifest:graph.bzl).
inline constexpr char kManifestNodePrefix[] = "//profiles/graph:";

// ---- refs to Bazel labels ------------------------------------------------------------------------------------------------------------------
struct Targets {
  std::vector<std::string> labels;                       // sorted, each once
  std::vector<std::string> unbuilt;                      // refs with no target in the tree yet (a port not converted): reported, never failed
};
// bazel:LABEL is the label; world:members is WORLD_MEMBERS plus the ABI's own list of build/world_members.bzl; port:CATEGORY/NAME is the package
// of build/ports/ports_index.json (else pkgs/CATEGORY/NAME) with its NAME target and the NAME_nix pair when the package has them, else :all.
Targets targets_for(Env& env, const std::string& commit, const std::vector<std::string>& refs, const std::string& abi);

// The labels of //:world members of an ABI from the text of build/world_members.bzl.
std::vector<std::string> world_members(const std::string& bzl_text, const std::string& abi);

// ---- the everything manifest ---------------------------------------------------------------------------------------------------------------
// The text of profiles/everything.manifest.json for a checkout: base and desktop included, and a root for every upstream_build,
// daemonarchy_pkg and nix_pkg target of pkgs/ that .bazelignore does not prune. Deterministic: sorted, so the file can be checked in.
std::string generate_everything(const std::string& tree, std::string* err);

// ---- the farm and the failures --------------------------------------------------------------------------------------------------------------
// --config FILE, else $FARMCTL_FARM, else ~/.config/farmd/farm.json, else REPO/fleet/farm.local.json; "" when there is none. *source says which.
std::string find_farm_config(const std::string& explicit_path, const std::string& repo, std::string* source);
// The farm of one: the local farmd as the only worker, reached by `sh -c` instead of ssh.
FarmConfig local_farm(const std::string& machine);
std::string abi_of_machine(const std::string& machine);   // x86_64/amd64 -> amd64, aarch64/arm64 -> aarch64, else ""

// The Bazel labels a failed build's log names as having failed (ERROR: lines and FAILED lines), in order of first appearance.
std::vector<std::string> failed_labels(const std::string& log);
// A rate in [0, 1] from two scrapes of a bazel-remote /metrics page, or -1 when the page does not carry the counters.
double cache_hit_rate(const std::string& before, const std::string& after);

int command(Env& env, const std::string& sub, const std::vector<std::string>& args);   // sub: world, ports, release, everything-manifest
int entry(const std::string& sub, const std::vector<std::string>& args);                 // the entry from farmctl (builds the real Env)

}  // namespace release
}  // namespace drv
}  // namespace farmd
