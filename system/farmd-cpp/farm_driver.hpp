// SPDX-License-Identifier: BSD-2-Clause
// The build farm drivers inside farmctl (replacing scripts/fleet/farm.py, fanout.py and tests/farm.py):
//   farmctl farm sync|targets|plan|run|stop   static partition of the monorepo targets over workers sharing a Bazel cache
//   farmctl fanout                             1:n submit and collect with placement by each worker's own room
// Everything the drivers need from outside (ssh, git, farmd, the clock) goes through Env, so the tests run them against a fake.
#pragma once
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
#include "srcsync.hpp"

namespace farmd {
namespace drv {

// ---- configuration (the untracked farm config, fleet/farm.example.json) -------------------------------------------------------------------
struct Worker {
  std::string name, abi, farmd, cache_url, workdir, out_root, peer_url, mesh, store_endpoint;
  std::vector<std::string> ssh, bazel_flags;
  long long cpus = 1;
  long long jobs = -1;       // -1: use the profile's
  double mem_gib = 0;        // 0: unknown
  double gib_per_job = 2;
  long long fanout_slots = 0;
};

struct FarmConfig {
  std::string cache_url, workdir = "~/bz/farm", out_root = "~/bz/farm-out";
  long long wall_seconds = 28800, lost_after = 300;
  bool incremental_sync = true, farmd_only = false;
  Json srcsync;                          // Null: defaults; false: shard path off; object: endpoint, bucket, key files, peers, mesh
  std::vector<Worker> workers;
  // Filled by prepare_shards when an object store is configured.
  bool shards = false;
  Json manifest;                         // the published commit: {version, commit, shards:[{path, sha256, size}]}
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
};
bool load_profile(const std::string& repo, Profile* p, std::string* err);

// ---- what the drivers need from the outside world ------------------------------------------------------------------------------------------
enum class Sub { Ok, Refused, Error, Away };
struct Submitted { Sub kind = Sub::Away; std::string id, error; };
struct TaskInfo { bool answered = false; std::string state, error; };

struct FarmdReply { bool answered = false; int status = 0; std::string body, error; };

class Env {
 public:
  virtual ~Env() = default;
  std::string repo;                      // the checkout git runs in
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
  virtual TaskInfo task(const Worker& w, const std::string& id) = 0;
  virtual std::string task_log(const Worker& w, const std::string& id) = 0;
  virtual double now() = 0;
  virtual void sleep(double seconds) = 0;
  virtual void log(const std::string& line) = 0;
};

// The real thing: ssh and git processes, farmd over HTTP, the wall clock, messages on stderr.
std::unique_ptr<Env> make_real_env(const std::string& repo);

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
bool prepare_shards(Env& env, FarmConfig& c, const std::string& commit);
// Has the worker's own farmd assemble `tree` (absolute) from the published manifest, with `base` (absolute, "" for none) as the tree to reuse, after a
// gc that keeps the two newest trees. Returns the one-line summary; throws std::runtime_error when the farmd cannot do it (it lacks the srcsync
// endpoint, it is unreachable, the job fails): the caller falls back.
std::string shard_sync(Env& env, const FarmConfig& c, const Worker& w, const std::string& base_dir, const std::string& commit12, const std::string& base_commit12);

int farm_command(Env& env, const std::vector<std::string>& args);      // farmctl farm ...

// ---- fanout --------------------------------------------------------------------------------------------------------------------------------
namespace fanout {

// The infrastructure failures a chunk is retried for; the first one found in a log (the earliest position), or "".
std::string find_infra(const std::string& text);
long long slots(const Worker& w, double gib_per_server = 6);
std::vector<std::vector<std::string>> cut(const std::vector<std::string>& targets, size_t count, size_t max_bytes = 2800);
std::string build_script(const FarmConfig& c, const Profile& p, const Worker& w, const std::string& c12, const std::string& label, int idx, const std::string& abi,
                         const std::vector<std::string>& targets);

struct Chunk {
  int idx = 0;
  std::string abi;
  std::vector<std::string> targets;
  int attempt = 0;
  const Worker* worker = nullptr;
  std::string tid, state = "queued", note;
  std::vector<std::string> failed;
};

struct RunResult {
  std::vector<Chunk> chunks;
  std::map<std::string, double> away;
  std::map<std::string, std::string> excluded;
};

// deadline: absolute time on env.now() after which the run gives up (0: eight hours from now).
RunResult run(Env& env, const FarmConfig& c, const Profile& p, const std::string& commit, const std::vector<std::string>& targets, const std::vector<std::string>& abis,
              size_t chunk, int retries, const std::string& label, double poll, double deadline = 0);
Json summarize(const std::vector<Chunk>& chunks, const std::vector<std::string>& abis, size_t ntargets);

int command(Env& env, const std::vector<std::string>& args);            // farmctl fanout ...

}  // namespace fanout
}  // namespace drv

// The entry from farmctl: "farm", "fanout" or "scrape" followed by their arguments. Returns the exit status.
int farm_driver_main(const std::string& which, const std::vector<std::string>& args);
// farmctl srcsync publish|fetch|gc (farm_shards.cpp): the shard operations on their own.
int srcsync_main(const std::vector<std::string>& args);

}  // namespace farmd
