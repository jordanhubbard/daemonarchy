// Distribution manifests (DIST-002): validate, find and resolve them. A C++ port of the part of build/closure/manifest.py that mkdist needs
// (manifest.py itself stays for the closure checkers and its own test); the rules are those of docs/roadmap/distribution-manifests.md.
#pragma once
#include <stdexcept>
#include <string>
#include <vector>

#include "pkgs/sysutils/daemonarchy-pkg/dnix/json.h"

namespace bt {

constexpr const char *kManifestFormat = "daemonarchy-manifest/1";
constexpr const char *kResolvedFormat = "daemonarchy-resolved/1";

struct ManifestError : std::runtime_error {
  std::vector<std::string> problems;
  explicit ManifestError(const std::vector<std::string> &p);
  explicit ManifestError(const std::string &p) : ManifestError(std::vector<std::string>{p}) {}
};

std::vector<std::string> manifest_problems(const dnix::Json &m);   // every defect, empty when valid
void validate_manifest(const dnix::Json &m, const std::string &where = "");
dnix::Json load_manifest(const std::string &path);                  // read and validate one file

// Finds manifests by name in an ordered list of directories (NAME.manifest.json); the first hit wins.
struct Finder {
  std::vector<std::string> dirs;
  std::string path(const std::string &name) const;
  dnix::Json get(const std::string &name) const;
};

// Resolve a manifest for an arch: includes depth first, roots filtered by arch and exclude, components chosen by `components`
// (null: those whose default is true), build_dependencies and optional entries kept apart.
dnix::Json resolve_manifest(const Finder &finder, const std::string &name, const std::string &arch, const std::vector<std::string> *components,
                            const dnix::Json *manifest);
std::string py_repr(const dnix::Json &j);   // Python's repr of the JSON value (for messages)

}  // namespace bt
