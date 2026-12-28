// SPDX-License-Identifier: BSD-2-Clause
// The fleet registry and its aggregation: one snapshot of every registered farmd, and the fleet web page server.
#pragma once
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <ctime>
#include <string>
#include <vector>

#include "http.hpp"
#include "json.hpp"

namespace farmd {

struct WorkerEntry {
  std::string name, endpoint, token_file;  // token_file is optional; the token itself is never in the registry
  std::string note;                        // shown for an unreachable worker ("not on farmd yet"); never an endpoint or credential
  bool pin = false;                        // reach it only at this endpoint: the mesh never moves it
};

// How a Fleet keeps its membership current. The registry file is only a list of seeds and overrides: the members are the union of every
// reachable seed's mesh view (GET /v1/mesh/members), each one reached at whichever endpoint answers, so a worker that rebooted, changed address or
// joined is found without anyone editing a file (docs/roadmap/farm-registry-rcca-20261228.md).
struct Discovery {
  bool enabled = true;          // false: the registry is used exactly as written (registry key "discover": false, or FARMD_FLEET_STATIC=1)
  double ttl = 15;              // seconds between refreshes (the registry file is re-read, the seeds' mesh views merged, endpoints re-probed)
  int probe_timeout = 2;        // seconds one probe may take
  double forget_after = 3600;   // a worker known only from the mesh is dropped once it has not answered for this long
  double min_retry = 2;         // a failed query forces a refresh, at most this often
  std::string token_file;       // token for workers found through the mesh (registry key "token_file" at the top level)
};

class Fleet {
 public:
  // Registry: JSON or Lua file returning {workers = { {name=, endpoint=, token_file=, pin=}, ... }, discover=, token_file=}. The file is
  // watched: a changed file is re-read at the next refresh. A worker with "pin": true is only ever reached at its registry endpoint.
  bool load(const std::string& path, std::string* err);
  void add(const WorkerEntry& w);
  void set_workers(std::vector<WorkerEntry> w);
  void set_note(const std::string& name, const std::string& note);
  // The current membership (a copy: it changes under a long-running controller). Refreshes first when the last refresh is older than
  // discovery.ttl. Registry entries come first, then the workers found through the mesh.
  std::vector<WorkerEntry> workers() const;
  bool find(const std::string& name, WorkerEntry* out) const;
  Discovery discovery;
  // Re-read the registry, merge the seeds' mesh views and re-resolve every worker's endpoint now (or when the ttl has passed). True when the
  // membership or an endpoint changed. Single flight: a refresh already running makes this return false at once.
  bool refresh(bool force = false) const;

  // Queries every worker in parallel (short timeouts). An unreachable or refusing worker appears with
  // "reachable": false and an "error"; it never fails the snapshot.
  Json snapshot(int timeout_s = 5) const;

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
  struct Seen { double first = 0, last_ok = 0; std::string mesh_state; bool in_mesh = false; };
  struct State {
    std::mutex mu;
    std::map<std::string, WState> w;
    std::vector<WorkerEntry> base;        // the registry file's workers, then whatever add() put there
    std::vector<WorkerEntry> view;        // base, resolved, plus the workers found through the mesh
    std::map<std::string, Seen> seen;     // per worker
    std::string path;
    long long mtime = 0;
    size_t file_n = 0;                    // how many entries of base came from the file
    double refreshed = -1e18, forced = -1e18;
    bool busy = false;
  };
  std::shared_ptr<State> st_ = std::make_shared<State>();
  double now() const { return clock ? clock() : static_cast<double>(time(nullptr)); }
  bool reresolve_failed(const std::vector<std::string>& names) const;
};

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
