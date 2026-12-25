// SPDX-License-Identifier: BSD-2-Clause
// Where one manifest ref stands in the monorepo: has it a build target? (DIST-002 / MONO-001). The ref evaluation of the former
// build/closure/closure.py that the target check needs; the status report and the open-pull-request inputs went with the import.
#pragma once
#include <map>
#include <string>
#include <utility>
#include <vector>

#include "system/farmd-cpp/json.hpp"

namespace repo {

// States, "imported" and "src-wins" mean the ref has a build target.
extern const char* const kImported;
extern const char* const kSrcWins;
extern const char* const kNotLanded;
extern const char* const kLeft;
extern const char* const kUnconverted;
extern const char* const kUnresolved;
extern const char* const kMissing;
extern const char* const kReplaced;

struct RefState {
  std::string state;
  std::string detail;
  bool has_target() const;
};

class Inputs {
 public:
  // Reads build/fetch/provenance/**.tsv, build/ports/ports_index.json, build/fetch/freebsd-path-map.json and
  // docs/roadmap/monorepo-world-member-classification.tsv of `tree`. Throws std::runtime_error when one is missing.
  explicit Inputs(const std::string& tree, const std::string& ports_tree = "");
  RefState eval_ref(const std::string& ref) const;
  bool exists(const std::string& rel) const;
  const std::string& tree() const { return tree_; }

 private:
  RefState bazel_ref(const std::string& label) const;
  RefState world_member(const std::string& label) const;
  RefState port_ref(const std::string& origin) const;
  RefState port_state(const std::string& origin) const;
  std::string native_dir(const std::string& origin) const;
  std::string excluded(const std::string& old) const;
  bool rule_target(const std::string& old, std::string* to) const;

  std::string tree_, ports_tree_;
  std::map<std::string, std::string> prov_;  // old path -> new path
  farmd::Json ports_, pathmap_;
  std::map<std::string, std::string> src_wins_;  // port origin -> source component label
  std::vector<std::pair<std::string, std::string>> rules_;  // from_prefix -> to_prefix, longest first
};

// Kernel-module ports (name contains kmod) are homed under //pkgs/drivers, not elsewhere in //pkgs.
bool is_kmod(const std::string& origin);

}  // namespace repo
