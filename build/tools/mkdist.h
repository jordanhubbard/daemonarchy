// mkdist: make a distribution from a manifest (DIST-002): manifest -> resolved closure -> DIST-001 set (was build/closure/mkdist.py).
// disttool verbs: resolve, closure, set, apps, restricted, catalog, and dist-set (mkindex + set in one process, for the dist_set rule).
#pragma once
#include <string>
#include <vector>

#include "build/tools/manifest.h"

namespace bt {

constexpr const char *kAppsFormat = "daemonarchy-apps/1";
constexpr const char *kCatalogFormat = "daemonarchy-profiles/1";

struct ClosurePkg {
  std::string ref, store;
  std::vector<std::string> reqs;
  bool root = false;
};
// Packages reachable from the roots of `resolved` over the index's `requires`, sorted by ref; `missing` the refs the index does not describe
// (an error unless partial).
void closure_of(const dnix::Json &resolved, const dnix::Json &index, bool partial, std::vector<ClosurePkg> *pkgs, std::vector<std::string> *missing);

struct SetResult {
  std::string set, manifest, name, version, arch;
  long packages = 0, paths = 0;
  std::vector<std::string> missing, withheld, no_sell;
};
SetResult make_set(const Finder &finder, const std::string &name, const std::string &arch, const dnix::Json &index, const std::string &out_dir,
                   const std::string &abi, const std::vector<std::string> *components, bool partial, int level, const std::string &store_dir,
                   bool include_restricted);

dnix::Json load_index(const std::string &path);
// The installer's choice list (daemonarchy-profiles/1) from NAME:ARCH:SETDIGEST:MANIFESTDIGEST entries and the manifests `finder` finds.
dnix::Json catalog_json(const std::vector<std::string> &entries, const Finder &finder);
int disttool_mkdist_verb(const std::string &verb, const std::vector<std::string> &args);   // -1: not a mkdist verb

}  // namespace bt
