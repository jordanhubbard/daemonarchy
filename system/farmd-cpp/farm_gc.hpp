// SPDX-License-Identifier: BSD-2-Clause
// `farmctl farm gc`: keeps the workers' disks (and the dispatcher's) from filling with what builds leave behind: Bazel output bases of finished
// chunks and of trees that are gone, old trees, old shards. Part of the release engineering cycle (docs/release-builds.md).
//
// It also stops orphaned Bazel servers: a cancelled build leaves its server and compilers running, outside the task's process group.
//   farmctl farm gc [--config F] [--worker NAME]... [--max-age S] [--keep-recent N] [--keep-trees N] [--max-used PCT] [--keep GLOB]... [--orphan-minutes N] [--no-reap] [--dry-run]
//   farmctl farm gc --local [--output-user-root DIR] [--yes]
#pragma once
#include <string>
#include <vector>

#include "farm_driver.hpp"

namespace farmd {
namespace drv {
namespace gc {

struct Options {
  double max_age = 3600;          // seconds: an output base younger than this is never removed
  int keep_recent = 2;            // the N most recently used bases of each family (<label>N bases, rel-<abi>-N slots) stay, so a quick rerun is warm
  int keep_trees = 2;             // trees under the farm workdir kept by farmd's srcsync gc
  int max_used_pct = 0;           // 0: no budget. Above it the oldest bases go first (down to 5 minutes old, keep_recent ignored) until the disk is below it
  bool dry_run = false;
  bool reap_orphans = true;       // stop Bazel servers (and what they started) whose output base no running or queued task names and that were idle this long
  double orphan_minutes = 30;
  bool trees = true;              // also srcsync gc of ~/bz/farm and ~/bz/shards
  std::vector<std::string> keep;  // extra protected names (globs); the farm config key farm.gc_keep adds to them
};

struct Removed { std::string name, reason; long long kb = 0; };
struct Result {
  std::string worker, error, trees_note;
  std::vector<std::string> reaped;   // "base: N processes" for each orphaned Bazel server stopped (or that would be, on a dry run)
  std::vector<Removed> removed;
  long long freed_kb = 0;         // the disk's used space before minus after; the sum of what was removed when df cannot say (and for a dry run: what would be)
  int used_before_pct = -1, used_after_pct = -1;
  bool dry_run = false;
};

// Only [A-Za-z0-9._-]+ (and not "." or ".."): names come from `ls` on the worker and go into a command line.
bool valid_name(const std::string& n);
// What is never removed: chromium*, farmd-build*, cache, install, farm.gc_keep and --keep.
bool protected_name(const std::string& n, const std::vector<std::string>& keep);
// The part of a name before its first digit: <label>N bases of one kind of run are one family.
std::string family_of(const std::string& name);

// One worker. Never removes anything when it cannot read the worker's running and queued tasks. Each removal is `rm -rf -- NAME...` with
// every name validated and quoted.
Result gc_worker(Env& env, const FarmConfig& c, const Worker& w, const Options& o);
// Every worker at once.
std::vector<Result> gc_all(Env& env, const FarmConfig& c, const std::vector<Worker>& workers, const Options& o);
Json to_json(const Result& r);
std::string summary_line(const Result& r);   // "name: freed 1.2 GiB (disk 91% -> 62%), 14 output bases removed"

// ---- the dispatcher's own host ------------------------------------------------------------------------------------------------------------
struct LocalOptions {
  std::string output_user_root;   // Bazel's: the output bases of finished worktrees live here
  std::vector<std::string> scratch_dirs;   // ~/bz/farm, ~/bz/shards: entries older than min_age are candidates
  double min_age = 24 * 3600;     // nothing newer is ever touched
  std::string ps_output;          // the command lines of the running processes: a candidate named there is in use
  double now = 0;                 // 0: the clock
  bool yes = false;               // remove; otherwise list only
};
struct Candidate { std::string path, why; long long kb = 0; bool removed = false; };
// Bazel output bases whose workspace no longer exists (a finished worktree), and old entries of the scratch directories.
std::vector<Candidate> local_candidates(const LocalOptions& o);

int command(Env& env, const std::vector<std::string>& args);   // farmctl farm gc ...

}  // namespace gc
}  // namespace drv
}  // namespace farmd
