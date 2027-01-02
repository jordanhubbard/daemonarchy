// SPDX-License-Identifier: BSD-2-Clause
// What the host of a build must have installed: the baseline of fleet/config.json "packages" plus what each recipe of the job's build-time closure
// declares (the `host_packages` attribute of upstream_build and port_build), read from the build graph. The build-time graph only: run-time
// dependencies (rdeps) are not needed on the host that builds. docs/farm-usage.md, "Host requirements".
#pragma once
#include <functional>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "farm_driver.hpp"

namespace farmd {
namespace drv {

struct HostRequirements {
  std::vector<std::string> baseline;
  std::map<std::string, std::set<std::string>> need;   // package -> the labels whose build-time closure holds a recipe that declares it
  bool active() const { return !baseline.empty(); }    // no baseline configured: jobs carry no requirements
  // What a job that builds `targets` requires, sorted.
  std::vector<std::string> of(const std::vector<std::string>& targets) const;
};

// "//a/b" is "//a/b:b".
std::string canonical_label(const std::string& label);

// The rules that declare host packages in `bazel query --output=xml`: rule label -> packages.
std::map<std::string, std::set<std::string>> parse_declarations(const std::string& xml);

// Reads the declarations of the closure of `targets` from the graph, by two bazel queries on the query worker (cached per commit and label set).
// false with *err when they cannot be had: a build must not go on without them.
bool acquire_host_requirements(Env& env, const FarmConfig& c, const Profile& p, const std::string& commit, const std::vector<std::string>& targets,
                               HostRequirements* out, std::string* err);

}  // namespace drv
}  // namespace farmd
