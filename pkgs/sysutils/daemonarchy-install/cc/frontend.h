// The front ends' common part (frontend.py): gathering what a plan needs (catalog, set summary, manifest) and running a plan.
#pragma once
#include <string>
#include <vector>

#include "apply.h"
#include "manifests.h"

namespace dinst {

SetInfo make_set_info(const std::string &digest, const Json &set_manifest, const std::map<std::string, Json> &path_manifests, const std::string &arch,
                      const std::string &signature = "unverified");
std::vector<Profile> load_catalog(const std::vector<std::string> &sources, const std::string &path = "");
SetInfo set_info_for(const Profile &profile, const InstallConfig &config, const std::string &arch);
// The monorepo source set (config.source == "set"); returns false for other source choices
bool source_info_for(const InstallConfig &config, const Profile &profile, const std::string &arch, SetInfo *out);

struct PrepareOptions {
  std::string catalog_path, altroot, medium = "/";
  const Manifest *manifest = nullptr;
  const std::vector<Profile> *profiles = nullptr;
  Prompter *prompter = nullptr;
  HttpGet get = http_get;
};
// Everything an install needs, resolved and checked: the Plan. Throws PlanError, CatalogError, ManifestError, ...
Plan prepare(InstallConfig config, const std::vector<Disk> &disks, const std::string &arch, int64_t ram, const PrepareOptions &opt = {});

}  // namespace dinst
