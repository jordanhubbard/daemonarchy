// SPDX-License-Identifier: BSD-2-Clause
// The fleet registry and its aggregation: one snapshot of every registered farmd, and the fleet web page server.
#pragma once
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "http.hpp"
#include "json.hpp"

namespace farmd {

struct WorkerEntry {
  std::string name, endpoint, token_file;  // token_file is optional; the token itself is never in the registry
  std::string note;                        // shown for an unreachable worker ("not on farmd yet"); never an endpoint or credential
};

class Fleet {
 public:
  // Registry: JSON or Lua file returning {workers = { {name=, endpoint=, token_file=}, ... }}.
  bool load(const std::string& path, std::string* err);
  void add(const WorkerEntry& w);
  void set_workers(std::vector<WorkerEntry> w);
  std::vector<WorkerEntry> workers() const;   // a copy: the list can change between polls

  // A dynamic worker list.  When set, every poll round (and every detail or action request) first calls it; a true result replaces the list
  // (joins, leaves and endpoint changes appear without a restart), a false one keeps the last good list and is reported in the snapshot as
  // "registry_error".  The state of a worker that left is forgotten.
  using WorkerSource = std::function<bool(std::vector<WorkerEntry>*, std::string*)>;
  void set_source(WorkerSource s);
  void refresh() const;
  std::string source_error() const { std::lock_guard<std::mutex> g(st_->wmu); return st_->source_error; }

  // Queries every worker in parallel (short timeouts). An unreachable or refusing worker appears with
  // "reachable": false and an "error"; it never fails the snapshot.
  Json snapshot(int timeout_s = 3) const;

  // The snapshot the fleet page and `farmctl fleet monitor` serve: tolerant of delays.  Each worker is polled with poll_timeout and retried once at
  // once; a failed poll keeps the LAST GOOD data (the row is never blanked), marked "stale": seconds since it was good, and the worker is shown
  // unreachable only after fail_polls consecutive failed polls AND more than unreachable_after seconds without a success.  A success clears it.
  // Per worker it adds: stale, fail_polls, refusing_for (seconds the worker has answered "reject" without a break), and state (accepting | busy |
  // overloaded | full | draining | connecting | unreachable) where overloaded needs refusing_for >= refuse_after and busy a mean above busy_above.
  Json monitor_snapshot() const;
  int poll_timeout = 10;
  int fail_polls = 3;
  double unreachable_after = 30, refuse_after = 60, busy_above = 0.80;
  std::function<double()> clock;   // seconds; the wall clock unless a test sets it

  // One worker in detail (capabilities, running, queued and recent finished tasks); {"error":...} when unknown.
  Json worker_detail(const std::string& name, int timeout_s = 3) const;

  // cancel (needs id), drain, undrain on one worker. Returns {"ok":bool,...}.
  Json action(const std::string& worker, const std::string& op, const std::string& id) const;

  // HTTP handler for `farmctl fleet serve`: GET / (page), GET /api/fleet, POST /api/fleet/action (only with controls).
  Response handle(const Request& rq) const;
  bool controls = false;
  std::string controls_token;   // when set, actions need `Authorization: Bearer <token>`
  std::string title = "farm fleet";
  // Build progress (release_progress.hpp): where the release driver's snapshots are (directories of RUN_ID.json; files: a snapshot, a release.err or a
  // run directory). Served at GET /api/progress; with neither set the well-known directory ($FARM_PROGRESS_DIR, ~/.local/state/farmd/progress) is read.
  std::vector<std::string> progress_dirs, progress_files;
  Json progress() const;
  std::vector<std::string> caches;   // shared Bazel cache URLs (bazel-remote); shown with their disk and S3-tier use on the fleet page

 private:
  struct WState { Json last_good; double last_ok = 0, first_fail = 0; int fails = 0; double refusing_since = -1; };
  struct State { std::mutex mu; std::map<std::string, WState> w; std::mutex wmu; std::string source_error; };
  std::shared_ptr<State> st_ = std::make_shared<State>();
  mutable std::vector<WorkerEntry> workers_;   // guarded by st_->wmu
  WorkerSource source_;
};

// The workers of a registry file (JSON or Lua), merged with the ones only a farm config knows.  The registry is the authority: a worker in
// both is reached at the registry's endpoint and token; `base` (the farm config's workers, endpoints already resolved) fills in a note and adds
// the workers the registry does not list.  `notes` (--note NAME=TEXT) win over both.  Registry order first, then the base-only workers.
bool read_registry(const std::string& path, std::vector<WorkerEntry>* out, std::string* err);   // an empty list is valid
std::vector<WorkerEntry> merge_workers(const std::vector<WorkerEntry>& registry, const std::vector<WorkerEntry>& base,
                                       const std::map<std::string, std::string>& notes);
Fleet::WorkerSource registry_source(const std::string& registry_path, std::vector<WorkerEntry> base, std::map<std::string, std::string> notes);

}  // namespace farmd

namespace farmd {
// Least-loaded placement. rank_workers() works on a Fleet::snapshot() (so tests can feed fake status).
struct PlaceOptions {
  std::string arch;                    // "", "amd64" or "aarch64" (x86_64 and arm64 are accepted as spellings)
  std::vector<std::string> exclude;    // worker names never chosen
  long long min_disk_free = 20LL << 30;  // bytes; a worker that reports less free disk is skipped
};
struct Candidate {
  std::string name;
  long long free_slots = 0;            // max_running - running - queued; may be negative when jobs wait
  double cpu = 0, mem = 0;
};
// Best first: more free slots, then lower cpu, then lower mem, then name. Skipped workers (unreachable, draining,
// not accepting, backlog full, wrong arch, excluded, low disk) are described in *skipped as "NAME: reason".
std::vector<Candidate> rank_workers(const Json& snapshot, const PlaceOptions& opt, std::vector<std::string>* skipped);
std::string normalize_arch(const std::string& a);
// A signal of a worker's status.utilization as the pages chart it: the 1-minute mean when the worker reports it, the instantaneous value for an
// older farmd.  fleet_peak is the instantaneous value (status.utilization.now.X, or the plain key).
double fleet_mean(const Json& utilization, const std::string& signal);
double fleet_peak(const Json& utilization, const std::string& signal);
// Task arguments and label values as shown on the pages: anything that looks like a credential is replaced by ***.
std::string redact_arg(const std::string& arg, const std::string& previous);
}  // namespace farmd
