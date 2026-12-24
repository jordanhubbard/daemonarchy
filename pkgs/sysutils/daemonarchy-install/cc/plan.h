// Catalog, layout, boot entries, source steps, the plan and its rendering (catalog.py, layout.py, bootentry.py, source.py, plan.py, render.py).
#pragma once
#include <functional>
#include <string>
#include <vector>

#include "config.h"
#include "model.h"

namespace dinst {

// ---- catalog
std::vector<Profile> parse_catalog(const Json &data);
const Profile &select_profile(const std::vector<Profile> &profiles, const std::string &id, const std::string &arch);

// ---- layout
constexpr int64_t ZFS_FLOOR = 8 * GIB;
constexpr const char *ESP_LABEL = "daemonarchy-efi", *SWAP_LABEL = "daemonarchy-swap", *ZFS_LABEL = "daemonarchy-zfs", *DEFAULT_ALTROOT = "/mnt",
                    *SOURCE_PARENT = "opt", *SOURCE_DATASET = "opt/daemonarchy", *SOURCE_MOUNT = "/opt/daemonarchy",
                    *MAP_PATH = "build/fetch/taxonomy-map.tsv", *USR_SRC = "/usr/src", *USR_PORTS = "/usr/ports";
// The monorepo lives in its own dataset, mounted at SOURCE_MOUNT. /usr/src and /usr/ports are views of it (symlink trees with generated shim
// Makefiles, built by tools/mkviews from the installed tree), never the tree itself.
struct PartitionSpec {
  int index;
  std::string type, label;
  int64_t size;   // bytes; 0: the rest
};
struct Dataset {
  std::string name, mountpoint, canmount = "on";
  std::vector<std::string> options;
  bool in_boot_environment = true;
};
struct Layout {
  std::string disk;
  std::vector<PartitionSpec> partitions;
  std::string pool;
  std::vector<Dataset> datasets;
  std::vector<std::string> warnings;
};
Layout plan_layout(const InstallConfig &c, const Disk &disk, int64_t min_disk);
std::string part_dev(const std::string &disk, int index);

// ---- boot entries
constexpr const char *ENTRY_FORMAT = "daemonarchy-boot-entry/1", *ENTRY_DIR = "EFI/daemonarchy/entries", *DEFAULT_FILE = "EFI/daemonarchy/default";
struct BootEntry {
  std::string profile;
  int generation = 1;
  std::string title, set_digest, kernel, root;
  std::vector<std::string> modules;
  std::vector<std::pair<std::string, std::string>> env;
  std::string dtb;
  bool interim = false;
  void check() const;             // throws EntryError
  std::string name() const;
  std::string path() const;
  std::string render() const;
};

BootEntry parse_boot_entry(const std::string &text);   // the inverse of render(); throws EntryError

// ---- the plan
using Adder = std::function<Step &(const std::string &id, const std::string &title, const std::string &phase, const std::string &stage)>;
Plan build_plan(const InstallConfig &config, const Disk &disk, const std::vector<Profile> &profiles, const SetInfo &set_info,
                const std::string &arch, int64_t ram_bytes, const std::string &altroot = DEFAULT_ALTROOT, const SetInfo *source_info = nullptr);

// The steps that put the source tree into the mounted <pool>/monorepo (shared by the install and the migration plans).
void source_steps(const InstallConfig &config, const std::string &pool, const std::string &altroot, const SetInfo *source_info, const Adder &add);

// ---- output
Json plan_json_value(const Plan &p);
std::string plan_json(const Plan &p);
std::string plan_text(const Plan &p);

}  // namespace dinst
