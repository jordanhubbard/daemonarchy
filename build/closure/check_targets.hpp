// SPDX-License-Identifier: BSD-2-Clause
// Every default entry of the base and desktop manifests must have a build target (DIST-002); no MTA, tcp_wrappers, Kerberos or
// Python in the default set (operator decisions 2026-12-21). The checks of the former build/closure/check_targets.py.
#pragma once
#include <map>
#include <string>
#include <tuple>
#include <vector>

namespace repo {

struct TargetStates {
  // ref -> (state, detail, pending reason or empty)
  std::map<std::string, std::tuple<std::string, std::string, std::string>> states;
};

// Returns the problems found (empty when the tree passes). Throws ManifestError or std::runtime_error when an input cannot be read.
std::vector<std::string> check_targets(const std::string& tree, const std::string& manifest_dir, const std::string& pending_path,
                                       const std::string& ports_tree, const std::string& allow_path, TargetStates* states);

// The `check_targets` command line: --tree DIR [--manifests DIR] [--pending FILE] [--ports-tree DIR] [--write-pending]. Returns the exit status.
int check_targets_main(const std::vector<std::string>& args);

}  // namespace repo
