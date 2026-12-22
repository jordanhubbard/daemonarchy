// Migrating an installed machine from the separate /usr/src and /usr/ports trees to the monorepo (migrate.py).
// Never destroys: the old trees are surveyed, snapshotted, renamed to <pool>/usr-src.pre-mono and <pool>/usr-ports.pre-mono and mounted
// read-only at /usr/old/src and /usr/old/ports (a plain directory is moved there instead); then <pool>/monorepo is created and filled from a
// signed set (or a git clone) and the compatibility view is generated. No step destroys anything that existed before.
#pragma once
#include <functional>
#include <string>
#include <utility>
#include <vector>

#include "config.h"
#include "model.h"

namespace dinst {

struct MigrateError : std::runtime_error { using std::runtime_error::runtime_error; };

struct Tree {
  std::string kind, path;                 // "src"/"ports", /usr/src or /usr/ports
  bool exists = false;
  std::string dataset, mountpoint;        // the ZFS dataset mounted there ("" for a plain directory) and its mountpoint
  std::string method = "none";            // "git status", "checksum scan" or "none"
  std::vector<std::string> modified, untracked;
  int64_t files = 0;
  std::string digest, note;
  bool already = false;                   // <pool>/usr-*.pre-mono exists: migrated before
  bool dirty() const { return !modified.empty() || !untracked.empty(); }
};

struct Survey {
  std::string pool;
  std::vector<Tree> trees;
  bool has_monorepo_dataset = false;
};

using RunFn = std::function<std::pair<int, std::string>(const std::vector<std::string> &argv)>;
std::pair<int, std::string> default_run(const std::vector<std::string> &argv);

std::vector<std::pair<std::string, std::string>> zfs_datasets(const RunFn &run);     // (name, mountpoint) of every file system dataset
std::pair<std::vector<std::string>, std::vector<std::string>> parse_porcelain(const std::string &text);   // (modified, untracked)
std::pair<int64_t, std::string> checksum_scan(const std::string &path);              // (files, SHA-256 over the sorted (path, digest) lines)
Survey survey(const std::string &root = "/", const std::string &pool = "", const RunFn &run = nullptr);   // changes nothing
std::string report_text(const Survey &sv);
InstallConfig migrate_config(const Json &data);                                       // unknown fields are refused
Plan migrate_plan(const InstallConfig &config, const Survey &sv, const SetInfo *source_info, const std::string &arch, const std::string &root = "/");
std::string migrate_plan_text(const Plan &plan, const Survey &sv);

int migrate_main(const std::vector<std::string> &args, FILE *out, FILE *err);

}  // namespace dinst
