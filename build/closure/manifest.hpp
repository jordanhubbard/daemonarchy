// SPDX-License-Identifier: BSD-2-Clause
// Distribution manifests (DIST-002), read side: validate a <name>.manifest.json and resolve the roots of a composition for an
// architecture. The set builder (build/tools/manifest.cc, disttool) has its own, fuller resolver; only what the repository checks need is here.
#pragma once
#include <map>
#include <string>
#include <utility>
#include <vector>

#include "system/farmd-cpp/json.hpp"

namespace repo {

using farmd::Json;

extern const char* const kArches[2];  // amd64, aarch64

struct ManifestError {
  std::vector<std::string> problems;
};

// Every defect of manifest m, empty if it is valid.
std::vector<std::string> manifest_problems(const Json& m);
// Reads and validates one file; throws ManifestError.
Json load_manifest(const std::string& path);

class Finder {
 public:
  explicit Finder(std::vector<std::string> dirs) : dirs_(std::move(dirs)) {}
  std::string path(const std::string& name) const;  // throws ManifestError
  Json get(const std::string& name) const;

 private:
  std::vector<std::string> dirs_;
};

struct ResolvedRoot {
  std::string ref;
  std::string from;
};

// The runtime roots of manifest `name` for `arch`: includes depth first, each once, filtered by arch; `exclude` removes refs;
// components that are default: true add their roots. Throws ManifestError.
std::vector<ResolvedRoot> resolve_roots(const Finder& finder, const std::string& name, const std::string& arch);

}  // namespace repo
