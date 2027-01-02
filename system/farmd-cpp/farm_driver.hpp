// SPDX-License-Identifier: BSD-2-Clause
// The build farm drivers inside farmctl (replacing scripts/fleet/farm.py, fanout.py and tests/farm.py):
//   farmctl farm sync|targets|plan|run|stop   static partition of the monorepo targets over workers sharing a Bazel cache
//   farmctl fanout                             1:n submit and collect with placement by each worker's own room
// Everything the drivers need from outside (ssh, git, farmd, the clock) goes through Env, so the tests run them against a fake.
#pragma once
#include <csignal>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "farm_exec.hpp"
#include "json.hpp"
#include "pool.hpp"
#include "srcsync.hpp"

namespace farmd {
namespace drv {

// ---- configuration (the untracked farm config, fleet/farm.example.json) -------------------------------------------------------------------
struct Worker {
  std::string name, abi, farmd, cache_url, workdir, out_root, peer_url, mesh, store_endpoint;
  std::string git_url;       // a worker that cannot reach the LAN object store (a cloud node): the whole tree is fetched from here, at the commit, instead of piped over ssh
  std::vector<std::string> ssh, bazel_flags;
  long long cpus = 1;
  long long jobs = -1;       // -1: use the profile's
  double mem_gib = 0;        // 0: unknown
  double gib_per_job = 2;
  long long fanout_slots = 0;
  long long backlog_target = 4;   // chunks the driver keeps queued (not running) on the worker: enough that it is never idle, few enough to stay cancellable and not overload it
};

struct FarmConfig {
  std::string cache_url, workdir = "~/bz/farm", out_root = "~/bz/farm-out";
  long long wall_seconds = 28800, lost_after = 300;
  bool incremental_sync = true, farmd_only = false;
  Json farm;                             // "farm" section: gc_keep (output base names the gc never removes), base_budget_mib (see fanout::build_script)
  Json srcsync;                          // Null: defaults; false: shard path off; object: endpoint, bucket, key files, peers, mesh
  std::vector<Worker> workers;
  // Filled by prepare_shards when an object store is configured.
  bool shards = false;
  std::set<std::string> lazy_extra_base;   // shards every worker has besides the loose ones: what the repository rules read from the workspace (workspace_repo_shards)
  bool lazy_shards = false;              // set by prepare_shards(on_demand) unless "srcsync": {"lazy": false}: a worker is given a baseline tree; a chunk's shards are added when it is placed (LazyTrees)
  Json manifest;                         // the published commit: {version, commit, split?, shards:[{path, sha256, size, nested?}]}
  std::vector<std::string> srcsync_peers, srcsync_mesh;
  std::shared_ptr<srcsync::Store> store; // the object store the shards were published to (per-worker URLs are presigned from it)
};

// false with *err set when the file is malformed (a worker without name, abi or ssh, an unknown abi, a duplicate name).
bool parse_config(const Json& j, FarmConfig* c, std::string* err);
bool load_config(const std::string& path, FarmConfig* c, std::string* err);

// fleet/config.json "bazel" section.
struct Profile {
  std::string config = "freebsd";
  long long jobs = 8;
  std::set<std::string> excluded_tests;
  std::vector<std::string> host_packages;   // fleet/config.json "packages": the baseline every build job requires of its worker (host_reqs.hpp)
};
bool load_profile(const std::string& repo, Profile* p, std::string* err);

// ---- what the drivers need from the outside world ------------------------------------------------------------------------------------------
enum class Sub { Ok, Refused, Error, Away };
struct Submitted { Sub kind = Sub::Away; std::string id, error; };
struct TaskInfo { bool answered = false; std::string state, error; long long quiet_s = -1; };   // quiet_s: seconds since a running task last wrote to its log (-1: not said)

struct FarmdReply { bool answered = false; int status = 0; std::string body, error; };

class Env {
 public:
  virtual ~Env() = default;
  std::string repo;                      // the checkout git runs in
  std::string build_label;               // when set, every task this Env submits carries the label build=<this> (the fleet page's grouping)
  // Runs `sh -c SCRIPT` on the worker over its ssh invocation (stdin: *in).
  virtual ExecResult rsh(const Worker& w, const std::string& script, const std::string* in = nullptr, int timeout_s = 0) = 0;
  // Runs `git -C repo ARGS...` here.
  virtual ExecResult git(const std::vector<std::string>& args, const std::string* in = nullptr) = 0;
  // One call to the worker's farmd (its "farmd" endpoint): the srcsync jobs. answered is false when it could not be reached.
  virtual FarmdReply farmd(const Worker& w, const std::string& method, const std::string& path, const std::string& body = "") = 0;
  // `git archive COMMIT | ssh WORKER sh -c SCRIPT`.
  virtual ExecResult archive_to(const Worker& w, const std::string& commit, const std::string& script) = 0;
  // Free slots the worker would take now; -1 when it does not answer, 0 when it says reject.
  virtual long long room(const Worker& w) = 0;
  // Submits `sh SCRIPT` as a farmd task on the worker's endpoint (key makes a repeated submit the same task).
  virtual Submitted submit(const Worker& w, const std::string& key, long long wall, const std::string& label_key, const std::string& label_val,
                           const std::string& script) = 0;
  // The same with a farmd task priority (higher runs first); an Env that has none ignores it.
  virtual Submitted submit_prio(const Worker& w, const std::string& key, long long wall, const std::string& label_key, const std::string& label_val,
                                const std::string& script, int priority) {
    (void)priority;
    return submit(w, key, wall, label_key, label_val, script);
  }
  // The same with extra labels on the task (the pool claim: pool.home, pool.id, pool.item, pool.epoch, pool.worker; see pool_gate.hpp). An Env that
  // cannot label ignores them.
  virtual Submitted submit_labeled(const Worker& w, const std::string& key, long long wall, const std::string& label_key, const std::string& label_val,
                                   const std::string& script, int priority, const std::map<std::string, std::string>& labels) {
    (void)labels;
    return submit_prio(w, key, wall, label_key, label_val, script, priority);
  }
  // The same with the host packages the task requires: the worker's farmd installs what is missing or refuses the task (package_gate.hpp).
  virtual Submitted submit_requiring(const Worker& w, const std::string& key, long long wall, const std::string& label_key, const std::string& label_val,
                                     const std::string& script, int priority, const std::map<std::string, std::string>& labels, const std::vector<std::string>& packages) {
    (void)packages;
    return submit_labeled(w, key, wall, label_key, label_val, script, priority, labels);
  }
  // Cancels a task this driver submitted (a Ctrl-C); an Env that cannot ignores it.
  virtual void cancel(const Worker& w, const std::string& id) { (void)w; (void)id; }
  // The disk utilization farmd reports for the worker (status.utilization.disk, 0..1); -1 when unknown.
  virtual double disk_utilization(const Worker& w) { return utilization(w).disk; }
  // Disk and memory utilization (0..1) in one call to the worker's farmd; -1 for what it does not say.
  struct Utilization { double disk = -1, mem = -1, cpu = -1; };
  virtual Utilization utilization(const Worker& w) { (void)w; return Utilization(); }
  virtual TaskInfo task(const Worker& w, const std::string& id) = 0;
  // The bytes of a file on the worker from `offset` on (at most 4 MiB); "" when there is none yet or it cannot be read.
  virtual std::string read_from(const Worker&, const std::string& /*path*/, long long /*offset*/) { return ""; }
  virtual std::string task_log(const Worker& w, const std::string& id) = 0;
  virtual double now() = 0;
  virtual void sleep(double seconds) = 0;
  // Completion push: true when the worker's farmd tells this Env which of its tasks ended (GET /v1/events), so the driver need not ask about the others.
  virtual bool watching(const Worker& w) { (void)w; return false; }
  // Waits up to `seconds`, returning early when a watched worker reports a task ended; *finished then holds "worker/task id" ("worker/*": ask about every
  // task of that worker). True when it woke for news, false after the full time (the caller then asks about everything). The default only sleeps.
  virtual bool wait(double seconds, std::set<std::string>* finished) { (void)finished; sleep(seconds); return false; }
  virtual void log(const std::string& line) = 0;
};

// Set by the SIGINT/SIGTERM handler of a command that wants to cancel what it submitted; the real Env's sleep returns early when it is set.
extern volatile std::sig_atomic_t g_interrupted;

// The real thing: ssh and git processes, farmd over HTTP, the wall clock, messages on stderr.
std::unique_ptr<Env> make_real_env(const std::string& repo);

// The disk quota (bytes) a build chunk asks farmd for: 24 GiB, or what the worker advertises as its largest if that is less; 0 (leave the farmd default)
// when the worker advertises nothing above the 4 GiB default.
long long chunk_disk_bytes(const Worker& w, long long advertised_max);

// ---- helpers ---------------------------------------------------------------------------------------------------------------------------
// (tree directory, output root) on the worker for a commit, with ~ spelled $HOME.
std::pair<std::string, std::string> dirs(const FarmConfig& c, const Worker& w, const std::string& commit);
std::string tilde_home(const std::string& p);
// The tree already on the worker that differs least from `commit`: names are the first 12 characters of a commit, newest first.
using LocalCommitFn = std::function<std::string(const std::string&)>;
using ChangedFilesFn = std::function<long long(const std::string&, const std::string&)>;
std::string pick_base(const std::vector<std::string>& have, const std::string& commit, const LocalCommitFn& local_commit, const ChangedFilesFn& changed_files, size_t limit = 6);
std::string resolve_commit(Env& env, const std::string& ref);   // throws std::runtime_error
std::string pretty(const Json& j, int indent = 1);              // JSON as Python's json.dumps(indent=1) laid it out (keys sorted)
long long bazel_jobs(const Worker& w, const Profile& p);
void must_rsh(Env& env, const Worker& w, const std::string& script, const std::string* in = nullptr, int timeout_s = 0);   // throws on a non-zero exit

// ---- farm: static partition --------------------------------------------------------------------------------------------------------------
using Costs = std::map<std::string, double>;
std::map<std::string, std::vector<std::string>> partition(const std::vector<std::string>& targets, const std::vector<Worker>& workers, const Costs& costs = {});
std::map<std::string, std::vector<const Worker*>> group_by_abi(const std::vector<Worker>& workers);
Json parse_log(const std::string& text);
std::pair<std::string, std::string> run_script(const FarmConfig& c, const Worker& w, const Profile& p, const std::string& commit, const std::string& run_id, const std::string& mode);

struct WorkerLost : std::runtime_error { using std::runtime_error::runtime_error; };

Json sync_one(Env& env, const FarmConfig& c, const Worker& w, const std::string& commit);
Json run_one(Env& env, const FarmConfig& c, const Profile& p, const Worker& w, const std::string& commit, const std::string& run_id, const std::vector<std::string>& targets,
             const std::string& mode, double poll);
// Runs fn on every worker in its own thread; results by worker name, failures (the exception text) by worker name.
void parallel(const std::vector<Worker>& workers, const std::function<Json(const Worker&)>& fn, std::map<std::string, Json>* results, std::map<std::string, std::string>* errors);

// Hands the share of a worker that was declared lost to a healthy worker of the same ABI the moment it is declared lost.
class Failover {
 public:
  using RunFn = std::function<Json(const Worker&, const std::string& run_id, const std::vector<std::string>& share)>;
  Failover(const std::vector<Worker>& workers, const std::string& run_id, std::map<std::string, std::vector<std::string>> shares, RunFn run)
      : workers_(workers), run_id_(run_id), shares_(std::move(shares)), run_(std::move(run)) {}
  Json run(const Worker& w);
  std::map<std::string, std::string> moved() const { std::lock_guard<std::mutex> l(mu_); return moved_; }
 private:
  const Worker* heir(const Worker& lost);
  const std::vector<Worker>& workers_;
  std::string run_id_;
  std::map<std::string, std::vector<std::string>> shares_;
  RunFn run_;
  mutable std::mutex mu_;
  std::set<std::string> lost_;
  std::map<std::string, std::string> moved_;
  std::map<std::string, size_t> turn_;
};

// ---- source shards (farm_shards.cpp) ---------------------------------------------------------------------------------------------------
// Publishes the commit as shards to the configured object store (config "srcsync": false turns it off; endpoint, bucket, access_key_file,
// secret_key_file, peers, mesh). false when no store is configured, its key files are missing or the publish fails: the diff and archive paths
// then carry the sync.
// on_demand: the caller (farmctl build) gives each chunk its shards from a graph closure, so workers may be given a baseline tree first (unless the farm config says
// "srcsync": {"lazy": false}). Everything else (farm sync, fanout) needs whole trees and passes false.
bool prepare_shards(Env& env, FarmConfig& c, const std::string& commit, bool on_demand = false);
// Names (comma separated) of the workers whose farmd answers and does not list "srcsync-v2" among its features: it cannot read manifest version 2 (finer, nested
// shards), so the commit is published as version 1 while there is one. "" when all that answer can.
std::string workers_lacking_v2(Env& env, const FarmConfig& c);
// Has the worker's own farmd assemble `tree` (absolute) from the published manifest, with `base` (absolute, "" for none) as the tree to reuse, after a
// gc that keeps the two newest trees. Returns the one-line summary; throws std::runtime_error when the farmd cannot do it (it lacks the srcsync
// endpoint, it is unreachable, the job fails): the caller falls back.
// The worker's farmd drops its old trees (keeping `keep`, those a task builds in, and the shards they use) and trims the shard cache; the result is
// {trees_removed, shards_removed}. Throws std::runtime_error when farmd cannot (unreachable, no srcsync endpoint).
Json srcsync_gc(Env& env, const Worker& w, const std::string& farm_dir, const std::string& cache, int keep);

// With `only` (non-empty) the worker's tree is assembled on demand: just those shards, a partial tree (.synced-partial) that LazyTrees grows.
std::string shard_sync(Env& env, const FarmConfig& c, const Worker& w, const std::string& base_dir, const std::string& commit12, const std::string& base_commit12,
                       const std::set<std::string>& only = {});

// The paths of every shard of the published manifest.
std::set<std::string> srcsync_all_shards(const FarmConfig& c);

// On-demand source trees for one run (config "srcsync": {"lazy": true}). The tree a worker is first given holds only the baseline shards (baseline_shards);
// before a chunk is placed on a worker its farmd is asked to add the shards the chunk's packages live in (one extend job, only what is missing, from the mesh
// or the store), and while a chunk is placed the shards of the next queued chunks are fetched in the background (prefetch: one job in flight per worker,
// bounded by `prefetch_bytes`). Everything is checked by digest and nothing is sent twice: `held` is what the worker is known to have.
// Repository rules that build a repository from the WORKSPACE (build/sysroot/repo.bzl: @freebsd_sysroot symlinks every file of build/sysroot/manifest.txt, and its
// `extras`; pkgs/drivers/systree.bzl: @systree is a symlink forest of pkgs/kernel/core and the linuxabi and linuxdrv overlays) read files no query can see: they
// are not targets of the main repository. A worker that lacks one has dangling links and every C compile fails on a missing header. The shards that hold them,
// for the manifest of the sysroot, the text of MODULE.bazel (its `extras`) and the shards of this commit; every worker needs them whatever its chunks are.
std::set<std::string> workspace_repo_shards(const srcsync::ShardMap& map, const std::string& sysroot_manifest, const std::string& module_bazel);

class LazyTrees {
 public:
  LazyTrees(Env& env, const FarmConfig& c, const std::string& commit);
  // The shards that must be on every worker whatever it builds: the loose files, build/, third_party/, tools/ and the "lazy_base" list of the config.
  static std::set<std::string> baseline_shards(const FarmConfig& c);
  // The shards a chunk needs, given the shards of its labels' closure (the graph query's answer): those plus the baseline, and only ones this commit has.
  std::set<std::string> shards_for(const std::set<std::string>& closure) const;
  // Puts `want` on the worker, waiting for a running prefetch first. "" when done, else why not (the worker is then not given the chunk).
  std::string ensure(const Worker& w, const std::set<std::string>& want);
  // Starts adding what the next queued chunks need on the worker and returns (`queue`: their shard sets, nearest first). One job per worker at a time. Chunks are
  // taken in queue order while what the worker still lacks stays within prefetch_bytes, and a chunk further back in the queue only joins when the ones before it
  // are already there (it is the least likely to run on this worker, so it is the first to be left out); nothing starts while the prefetches in flight on all
  // workers carry inflight_cap or more, so a farm of workers does not take the store's bandwidth for work that may be placed elsewhere.
  void prefetch(const Worker& w, const std::vector<const std::set<std::string>*>& queue);
  // Compressed bytes of `want` the worker does not hold: what placing the chunk there would cost on the network.
  long long missing_bytes(const Worker& w, const std::set<std::string>& want) const;
  long long prefetch_bytes = 256LL << 20;   // one worker's prefetch, compressed
  long long inflight_cap = 1LL << 30;       // all workers' prefetches together
  // Totals for the run summary.
  long long fetched_bytes = 0, ensure_calls = 0, ensure_skipped = 0, prefetch_calls = 0;
 private:
  struct Paths { std::string dir, cache; bool ok = false; };
  struct Inflight { std::string id; std::set<std::string> want; long long bytes = 0; };
  Paths paths(const Worker& w);
  std::string run(const Worker& w, const std::set<std::string>& want, bool wait, std::string* job_id);
  bool settle(const Worker& w, double wait_s);
  Env& env_;
  const FarmConfig& c_;
  std::string c12_;
  std::map<std::string, long long> size_;
  std::map<std::string, std::set<std::string>> held_;
  std::map<std::string, Paths> paths_;
  std::map<std::string, Inflight> inflight_;
};

int farm_command(Env& env, const std::vector<std::string>& args);      // farmctl farm ...

// ---- fanout --------------------------------------------------------------------------------------------------------------------------------
namespace fanout {

// The infrastructure failures a chunk is retried for; the first one found in a log (the earliest position), or "".
std::string find_infra(const std::string& text);
// The Bazel labels that a build log names as failed (ERROR: and FAILED lines), in order of first appearance; only those in `among` when it is not empty.
std::vector<std::string> failed_labels(const std::string& log, const std::vector<std::string>& among = {});
// The first real error of a failed Bazel log: the ERROR: line of the failing action and the first compiler, CMake or script error in its output. "" if none.
std::string first_error(const std::string& log);
// The labels that complete lines of a Bazel --build_event_json_file report as built, and how many bytes those complete lines take.
std::set<std::string> built_targets(const std::string& events, long long* consumed);
// The targets a --build_event_json_file (or lines of one) reports as skipped: incompatible with the platform, so not built.
std::vector<std::string> skipped_targets(const std::string& events);
// The first line a chunk writes into its steps.events: what tells its own records from those left by the chunk that used the output base before.
std::string steps_token(const std::string& label, const std::string& abi, int idx);
// The most chunks of this process on a worker at once: see fanout.cpp.
long long slot_limit(const Worker& w, double mem_utilization);
// The memory (GiB) one chunk of a worker may use: the budget unit of the free-memory check.
double chunk_memory_gib(const Worker& w);
long long slots(const Worker& w, double gib_per_server = 6);
std::vector<std::vector<std::string>> cut(const std::vector<std::string>& targets, size_t count, size_t max_bytes = 2200);
// base empty: the chunk's own output base `<label><idx>`, removed whole when the chunk ends. base set: that directory under out_root, kept (but its
// execroot and install trimmed when it is larger than budget_mib).
std::string build_script(const FarmConfig& c, const Profile& p, const Worker& w, const std::string& c12, const std::string& label, int idx, const std::string& abi,
                         const std::vector<std::string>& targets, const std::string& base = "", long long budget_mib = 6144);

// The text of a `--targets` file: one label per line, or the JSON `farmctl farm targets` prints ({"amd64": [labels], ...}; the labels of the ABIs asked for,
// each once). Lines that are not labels are dropped.
std::vector<std::string> parse_targets_text(const std::string& text, const std::vector<std::string>& abis);

struct Chunk {
  int idx = 0;
  std::string abi;
  std::vector<std::string> targets;
  int attempt = 0;
  const Worker* worker = nullptr;
  std::string tid, state = "queued", note;
  std::vector<std::string> failed;
  std::string error;                        // the first error of a failed build, from its log
  std::set<std::string> done_labels;        // targets Bazel has reported built while the chunk is still running (its build event file)
  std::vector<std::string> skipped;         // of `targets`, those Bazel skipped as incompatible with the ABI: not built
  long long bep_off = 0;                    // how much of that file has been read
  long long steps_off = 0, out_off = 0;     // how much of its steps.events and steps.out has been read
  long long quiet_s = -1;                   // seconds without output, when the task has stalled (-1: not stalled)
  int cancels = 0;                          // times somebody cancelled its task from outside the run
  std::string base;                         // the output base (a directory name under out_root) the chunk builds in
  int priority = 0;                         // the farmd task priority this chunk was fed with (a Feed)
  std::string item;                         // pool mode: the item of the shared pool this chunk is (Hooks::pool), and the epoch of the claim it runs under
  int refusals = 0;                         // attempts a worker refused before running them (host requirements): not counted against the retries
  long long epoch = 0;
  std::vector<std::string> hint;            // the working set a thief can prefetch (source shards, a base), carried in the pool item
  int slot = -1;                            // the worker's output base slot this chunk builds in (stable bases only)
  bool full_tree = false;                   // on-demand source (srcsync.lazy): the chunk found a package missing, so it is given the whole tree
  std::vector<std::string> failed_labels;   // of `targets`, the labels the log of a failed task names as failed (empty: it did not say)
};

struct RunResult {
  std::vector<Chunk> chunks;
  std::map<std::string, double> away;
  std::map<std::string, std::string> excluded;
};

// What a caller can hang on a run: progress after each poll, a stop request (the run cancels its running tasks and returns), a task priority,
// and how much room to leave free on every worker for somebody else (a background run leaves one slot for the blocking one).
// What runs that share one farm tell each other (a blocking run and a background run in one process): how many chunks each has on every worker,
// so that together they never put more Bazel servers on a worker than it has memory for, and how many chunks wait per ABI, so that a background
// run (yield) takes a slot only when the other has nothing queued for that ABI.
struct Shared {
  std::mutex mu;
  std::map<std::string, std::map<std::string, long long>> running, queued;   // run tag -> worker -> chunks, run tag -> abi -> chunks
  std::map<std::string, std::map<std::string, std::set<int>>> slots;         // run tag -> worker -> output base slots in use
  void publish_slots(const std::string& tag, const std::map<std::string, std::set<int>>& s) { std::lock_guard<std::mutex> l(mu); slots[tag] = s; }
  std::set<int> others_slots(const std::string& tag, const std::string& worker) {
    std::lock_guard<std::mutex> l(mu);
    std::set<int> out;
    for (const auto& kv : slots) if (kv.first != tag && kv.second.count(worker)) out.insert(kv.second.at(worker).begin(), kv.second.at(worker).end());
    return out;
  }
  void publish(const std::string& tag, const std::map<std::string, long long>& r, const std::map<std::string, long long>& q) {
    std::lock_guard<std::mutex> l(mu);
    running[tag] = r;
    queued[tag] = q;
  }
  long long others_running(const std::string& tag, const std::string& worker) {
    std::lock_guard<std::mutex> l(mu);
    long long n = 0;
    for (const auto& kv : running) if (kv.first != tag && kv.second.count(worker)) n += kv.second.at(worker);
    return n;
  }
  long long others_queued(const std::string& tag, const std::string& abi) {
    std::lock_guard<std::mutex> l(mu);
    long long n = 0;
    for (const auto& kv : queued) if (kv.first != tag && kv.second.count(abi)) n += kv.second.at(abi);
    return n;
  }
};
// Chunks made while the run goes on, from a dependency graph (release_build.cpp, sched.hpp): only nodes whose dependencies are built are pulled.
struct FedChunk { std::vector<std::string> targets; int priority = 0; std::vector<std::string> hint; };
class Feed {
 public:
  virtual ~Feed() = default;
  virtual std::vector<std::string> abis() = 0;
  // Up to `want` chunks for the ABI, as many as it takes to use `want` free slots; the feed decides their size. May return fewer or none.
  virtual std::vector<FedChunk> pull(const std::string& abi, size_t want) = 0;
  virtual size_t ready(const std::string& abi) = 0;          // nodes that could start now but are not pulled yet
  virtual void done(const Chunk& c) = 0;                     // a chunk ended, built or failed (an infrastructure retry is not an end)
  virtual bool finished() = 0;                               // nothing more will be pulled and nothing is outstanding
  virtual void abandon(const std::string& abi, const std::string& why) = 0;   // no worker can build this ABI
};

struct Hooks {
  std::function<void(const std::deque<Chunk>&, size_t workers_up, const std::map<std::string, std::string>& excluded, const std::set<std::string>& low_disk)> progress;
  // The host packages a chunk of these targets requires (host_reqs.hpp); unset: none.
  std::function<std::vector<std::string>(const std::vector<std::string>& targets)> requirements;
  Feed* feed = nullptr;   // chunks come from the feed as the run goes on (run_abis' `targets` are then not used)
  // Called every round per ABI: free slots on its workers, ready nodes the feed has, the cores busy and in all (from farmd's cpu utilization and the workers' cpus).
  std::function<void(const std::string& abi, size_t free_slots, size_t ready, double cores_busy, double cores_total)> capacity;
  std::function<bool()> stop;
  // The step view: what a chunk's recipes have begun (steps.events) and, with `verbose`, printed (steps.out) since the last call.
  std::function<void(const Chunk& c, const std::string& events, const std::string& output)> step_text;
  bool verbose = false;
  // On-demand source (the default; config srcsync.lazy false turns it off): the shards that hold what a chunk's labels depend on (their closure), for the ABI; false when unknown (the chunk is then given the
  // whole tree). Without it every worker has the whole tree before the run, as ever.
  std::function<bool(const std::string& abi, const std::vector<std::string>& labels, std::set<std::string>* shards)> closure_shards;
  // Output bases: with a prefix, chunk N of a worker builds in `<out_root>/<prefix>-<abi>-<slot>`, the lowest slot not in use on that worker by this or
  // any run of the process, and the base is kept for the next run (the Bazel action cache stays warm; the disk is bounded by one base per concurrent
  // chunk, trimmed to `base_budget_mib`). Without one each chunk has a base of its own that its script removes when it ends.
  std::string base_prefix;
  long long base_budget_mib = 6144;
  // A worker whose disk utilization is at or above this is given no chunk (0: no check) and is reported as "low disk"; low_disk is called for it
  // (the caller cleans it) and the run goes on with the others and with this worker again when it has room.
  double disk_limit = 0.92;
  std::function<void(const Worker&)> low_disk;
  int priority = 0;
  Shared* shared = nullptr;
  std::string tag = "run";
  bool yield = false;   // place a chunk only when no other run sharing `shared` has one queued for that ABI
  // The shared task pool (docs/farm-pool.md). With `pool` set the chunks are items of a pool hosted by one farmd instead of being placed by this run: each
  // worker is claimed for up to its slots plus `pool_overcommit` items, an item a worker has not started can be taken by an idle one, the worker's farmd
  // verifies the claim before it starts the task, and the pool (not this process) is where the truth about every item lives.
  pool::Authority* pool = nullptr;
  std::string pool_home, pool_id;                                              // the authority's endpoint and the pool's id (task labels, so farmds can verify)
  long long pool_overcommit = 2;
  std::function<void(const std::string& ev, const Json& fields)> pool_event;   // every pool event, in order (the release ledger)
  std::function<void(const Json& status)> pool_status;                         // the pool's counts after each round (the progress snapshot)
};

// deadline: absolute time on env.now() after which the run gives up (0: no limit while anything runs; eight hours with nothing running).
RunResult run(Env& env, const FarmConfig& c, const Profile& p, const std::string& commit, const std::vector<std::string>& targets, const std::vector<std::string>& abis,
              size_t chunk, int retries, const std::string& label, double poll, double deadline = 0, const Hooks* hooks = nullptr);
// The same with a target list of its own per ABI (the ABIs are the keys of `targets`).
RunResult run_abis(Env& env, const FarmConfig& c, const Profile& p, const std::string& commit, const std::map<std::string, std::vector<std::string>>& targets, size_t chunk,
                   int retries, const std::string& label, double poll, double deadline = 0, const Hooks* hooks = nullptr);
Json summarize(const std::vector<Chunk>& chunks, const std::vector<std::string>& abis, size_t ntargets);

int command(Env& env, const std::vector<std::string>& args);            // farmctl fanout ...

}  // namespace fanout
}  // namespace drv

// The entry from farmctl: "farm", "fanout" or "scrape" followed by their arguments. Returns the exit status.
int farm_driver_main(const std::string& which, const std::vector<std::string>& args);

// farmctl srcsync publish|fetch|gc (farm_shards.cpp): the shard operations on their own.
int srcsync_main(const std::vector<std::string>& args);

}  // namespace farmd
