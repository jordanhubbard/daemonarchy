// mkindex: staged Nix components into store directories and a package index (daemonarchy-index/1), the input of mkdist
// (was build/dist/mkindex.py). See the comment on build() for the row format.
#pragma once
#include <set>
#include <string>
#include <vector>

#include "build/tools/util.h"
#include "pkgs/sysutils/daemonarchy-pkg/dnix/json.h"

namespace bt {

constexpr const char *kIndexFormat = "daemonarchy-index/1";

// One tab-separated row of the list file: ref, pname, version, tree, install.list, needs.txt, provides.txt and, optionally, license_perms.
struct IndexRow {
  std::string ref, pname, version, tree, manifest, needs, provides;
  bool has_perms = false;
  std::string perms;
};

// Make the store directories under `store` and return the index. `world` (when given) lists the refs of the index's "world" list;
// otherwise every package is. A path installed by several packages with the same bytes keeps one owner; different bytes are an error
// unless allow_conflicts (the first keeps it, and the index lists the conflict). `log` receives what mkindex prints on stderr.
dnix::Json build_index(std::vector<IndexRow> rows, const std::string &store, const std::vector<std::string> *world, bool allow_conflicts,
                       std::string *log);
std::vector<IndexRow> read_rows(const std::string &list_file);
int mkindex_main(const std::vector<std::string> &args);

}  // namespace bt
