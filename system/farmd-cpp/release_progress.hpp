// SPDX-License-Identifier: BSD-2-Clause
// The driver-to-UI channel of `farmctl build`: what stage a release (or world, or ports) build is in and how far it is from its goal.
//
// The driver (release_build.cpp) writes a small JSON snapshot, schema "daemonarchy-progress/1", atomically, every progress interval and at every stage
// change: to DIR/RUN_ID.json in the well-known progress directory ($FARM_PROGRESS_DIR, else ~/.local/state/farmd/progress) and, with --report DIR,
// to DIR/release.progress.json. The fleet page server (`farmctl fleet monitor|serve`) reads those files (load_progress) and serves them as JSON at
// /api/progress. It is tolerant: a missing or unreadable file shows nothing, a snapshot that has not been rewritten for a while is marked stale
// (the driver died, or its host is away) and keeps its last numbers, and a finished run is shown for a few hours. A run that has no snapshot (an
// older driver) can still be shown from the progress lines of its release.err (parse_release_err), read only.
//
// Snapshot fields (all but schema, run_id, stage and updated may be missing):
//   run_id, command (world|ports|release), commit, host, pid, report, started, updated (epoch seconds), resumed, already_built
//   stage      starting | gc | sync | graph | building | finished | failed | interrupted
//   phase      while building: blockers (a blocking manifest is not built yet) | advisory (only advisory manifests are left)
//   detail     one line about the stage
//   stages     [{name, t}] in order
//   workers    {up, total, excluded: {NAME: why}, low_disk: [NAME]}
//   manifests  [{name, gate, abi, targets, built, running, ready, failed, blocked, waiting, rate_per_min, eta_s}]   (null rate/eta: not known yet)
//   gates      {blocking|advisory: {targets, built, running, failed, blocked, waiting, eta_s}}      (derived from manifests)
//   parallelism {ABI: {cores_busy, cores_total, ready_width, free_slots, chunks_running, running_nodes, waiting}}
//   pool, pool_background   with --pool, the task pool of the blocking and of the background run: {depth, claimed, running, done, failed, stolen, claims, duplicates,
//                            requeued, stale_begins, late_wins, workers: {NAME: {held, running}}} (docs/farm-pool.md); absent without --pool
//   failed_roots [{abi, label, worker, task, blocks, examples, note}]    (a failed node and how many dependents it blocks)
//   exit_status   at the end
#pragma once
#include <condition_variable>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "json.hpp"

namespace farmd {
namespace drv {
namespace release {

constexpr const char* kProgressSchema = "daemonarchy-progress/1";

// The built count of a series over time; the rate is read from a trailing window, so it follows the recent speed, not the average of the run.
class RateTracker {
 public:
  explicit RateTracker(double window_s = 600, double keep_s = 1800) : window_(window_s), keep_(keep_s) {}
  void add(const std::string& key, double t, double built);
  // Items built per minute over the window; -1 until the series spans a minute.
  double rate_per_min(const std::string& key, double now) const;
 private:
  double window_, keep_;
  std::map<std::string, std::vector<std::pair<double, double>>> s_;
};

// Seconds to build `remaining` at `per_min`; -1 when the rate is not known or is zero.
double eta_seconds(double remaining, double per_min);

// Adds rate_per_min and eta_s to every row of a manifests array (samples at time t), remaining = ready + running + waiting.
void annotate_rates(Json* manifests, RateTracker* rt, double t);

// Adds "gates" (sums per gate, eta = the slowest manifest of it) and "phase" to a snapshot, from its manifests and stage.
void summarize(Json* run);

std::string default_progress_dir();

// The writer the driver holds. Every change rewrites the files whole (rename), so a reader never sees half a snapshot; a failed write is ignored.
// The body `POST /v1/builds/RUN_ID` of the farmd-fleet service takes for this snapshot (docs/fleet-ui-and-metrics.md): state, per-ABI totals summed over the
// manifest rows, and the failed roots. Pure; the driver publishes it with Progress::set_fleet.
Json fleet_body(const Json& snapshot);

class Progress {
 public:
  Progress() = default;
  // Also publish every snapshot to the fleet service at `url` (best effort, at most one request in flight and one every few seconds, never blocking the run).
  // `token_file` (optional) holds the bearer token the service wants for publishing. Empty url: off.
  void set_fleet(const std::string& url, const std::string& token_file);
  // `paths` are the files to write; empty disables the writer. `base` carries run_id, command, commit, ...
  void open(std::vector<std::string> paths, Json base);
  bool enabled() const { return !paths_.empty(); }
  void stage(const std::string& name, const std::string& detail = "");   // records the change (once per name) and writes
  void merge(const Json& fields);                                         // sets each key of fields and writes
  Json snapshot() const;
 private:
  void write_locked();
  mutable std::mutex mu_;
  std::vector<std::string> paths_;
  Json j_ = Json::object();
  std::string fleet_url_, fleet_token_file_, fleet_stage_;
  double fleet_last_ = 0;
};

// Rewrites the snapshot every `every_s` seconds for as long as it lives, so that a driver busy with something that reports nothing (a disk clean-up on a
// slow worker) is not shown as "not heard from".
class Heartbeat {
 public:
  explicit Heartbeat(Progress& p, double every_s = 15);
  ~Heartbeat();
  Heartbeat(const Heartbeat&) = delete;
  Heartbeat& operator=(const Heartbeat&) = delete;

 private:
  std::mutex mu_;
  std::condition_variable cv_;
  bool stop_ = false;
  std::thread th_;
};

// ---- reading ------------------------------------------------------------------------------------------------------------------------------
// The snapshot a driver would have written, built from the text of a release.err: the latest line of each manifest and ABI, the latest parallelism
// lines, the workers up and the stage the last lines show. The lines carry no time: the progress blocks are taken as one per `interval` seconds ending
// at `mtime` (the rate and ETA are from those). `report_json` (the sibling release.json, "" if none) adds the failed roots and says when the run ended.
Json parse_release_err(const std::string& text, const std::string& report_json, double interval, double mtime, const std::string& run_id);

struct FeedOptions {
  std::vector<std::string> dirs;     // directories of RUN_ID.json snapshots
  std::vector<std::string> files;    // a snapshot, a release.err, or a run directory (release.progress.json, else release.err)
  double stale_after = 90;           // seconds without a rewrite before a running snapshot is marked stale
  double keep_finished = 6 * 3600;   // a finished run is listed this long
  double keep_stale = 24 * 3600;     // a snapshot of a run that is not heard from is listed this long
  double err_interval = 15;
};
// {"schema":"daemonarchy-progress-feed/1","now":T,"runs":[snapshot + age_s, stale, live, source]} newest first. Never fails.
Json load_progress(const FeedOptions& o, double now);

}  // namespace release
}  // namespace drv
}  // namespace farmd
