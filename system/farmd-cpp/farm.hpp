// SPDX-License-Identifier: BSD-2-Clause
// The farm core: tasks, limits, process groups, re-adoption, GC, leases. The HTTP layer (api.cpp) only translates.
#pragma once
#include <atomic>
#include <condition_variable>
#include <deque>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <vector>

#include "config.hpp"
#include "events.hpp"
#include "pool.hpp"
#include "pool_gate.hpp"
#include "resources.hpp"
#include "runner.hpp"
#include "scheduler.hpp"
#include "task.hpp"
#include "version.hpp"

namespace farmd {

class Updater;
class Mesh;
class SrcService;

struct ApiError {
  int status;
  std::string code, message;
  Json extra = Json::object();
  Json body() const {
    Json o = Json::object();
    o["error"] = code; o["message"] = message;
    for (const auto& kv : extra.obj()) o[kv.first] = kv.second;
    return o;
  }
};

struct Client {
  std::string name = "anonymous";
  std::set<std::string> scopes{"admin"};
  std::set<std::string> kinds{"*"};
  long uid = -1;                      // unix-socket peers: the peer uid
  std::set<std::string> root_kinds;   // root kinds this client may submit ("*" for all): unix-socket peers only; a token must name the kind in `kinds`
  bool admin() const { return scopes.count("admin") != 0; }
  bool has_scope(const std::string& s) const { return admin() || scopes.count(s) || (s == "read" && scopes.count("submit")); }
  bool kind_ok(const std::string& k) const { return kinds.count("*") || kinds.count(k); }
};

void log_event(const std::string& name, const Json& fields = Json::object());
void log_configure(bool json);

class Farm {
 public:
  using UtilFn = std::function<Util()>;
  using ClockFn = std::function<double()>;
  explicit Farm(const Config& cfg, UtilFn util = nullptr, ClockFn clock = nullptr);
  ~Farm();

  // ---- API operations (throw ApiError) ----
  Json submit(const Client& c, const Json& body);
  Json list(const Client& c, const std::string& state, const std::string& label, int limit);
  // The event stream (events.hpp; docs/roadmap/farm-service.md, "Event stream"): GET /v1/events as JSON or SSE.
  EventBus& bus() { return bus_; }
  void set_node_name(const std::string& n) { bus_.set_node(n); }
  Json get(const Client& c, const std::string& id);
  Json update(const Client& c, const std::string& id, const Json& body);
  Json cancel(const Client& c, const std::string& id);
  void remove(const Client& c, const std::string& id);
  Json heartbeat(const Client& c, const std::string& id);
  std::string logs(const Client& c, const std::string& id, long long offset, long long limit, long long* size);
  Json artifacts(const Client& c, const std::string& id);
  std::string artifact_path(const Client& c, const std::string& id, const std::string& rel);
  Json capabilities(const Client& c);
  // The identity of a unix-socket peer, from the kernel's credentials (never from a header). Root and farmd's own user are admins and
  // may run every root kind; other peers run ordinary kinds and the root kinds whose allow_unix_groups contain one of their groups.
  Client unix_client(long uid) const;
  bool may_run(const Client& c, const std::string& kind) const;
  Json status();
  Json storage();
  Json drain(bool on);
  bool ready(Json* body);
  std::string metrics();

  // ---- service loop ----
  void start_loop();                 // background tick thread
  void tick();
  bool keeps_tasks() const { return cfg_.shutdown_tasks == "keep"; }   // a restart leaves running tasks to be re-adopted
  void shutdown();                   // stops the loop; with shutdown_tasks=stop also terminates running tasks
  std::vector<std::string> collect();  // garbage-collect finished task directories
  void pump();
  void set_auth_open(bool v) { auth_open_ = v; }
  void set_tls(bool tls, bool mtls) { tls_ = tls; mtls_ = mtls; }
  void set_mdns(bool v) { mdns_ = v; }
  void set_updater(Updater* u) { updater_ = u; }
  void set_mesh(Mesh* m) { mesh_ = m; }
  void set_version(const std::string& v) { version_ = v; }   // the installed release, when it differs from the build
  const std::string& version() const { return version_; }
  Updater* updater() const { return updater_; }
  Mesh* mesh() const { return mesh_; }
  pool::PoolRegistry& pools() { return *pools_; }   // the shared task pools this farmd is the authority for (pool.hpp, /v1/pool)
  SrcService& srcsync();                       // the worker half of source shard distribution (srcsync_service.hpp)
  Scheduler& scheduler() { return sched_; }
  const Config& config() const { return cfg_; }
  TaskPtr find(const std::string& id);
  double grace_for(const std::string& task_id);   // seconds between TERM and KILL: the kind's kill_grace_seconds or the node value
  std::string task_dir(const std::string& id) const;
  double now() const { return clock_(); }

 private:
  struct Runtime {
    int pid = 0;
    bool adopted = false, stopping = false;
    std::string reason, final_state;
    double kill_at = 0;
    Json usage = Json::object();
    long long peak_rss = 0, rss_now = 0;   // the largest and the latest resident size of the task's process group
    // stall detection (the waiter thread only): when it last wrote or used CPU, what it has used since, and the CPU already seen per process
    double active_at = 0, stall_next = 0;
    long long log_seen = -1, cpu_since = 0;
    std::map<int, long long> cpu_seen;
    std::vector<int> outside;              // its processes outside its group, at the time it was found stuck
  };
  void recover();
  void reconcile(const TaskPtr& t);
  TaskPtr owned(const Client& c, const std::string& id);
  void save(const TaskPtr& t);
  Limits limits_from(const Json& req, const Limits& base, const Limits& max);
  void start_task(const TaskPtr& t);
  void spawn_waiter(const TaskPtr& t, const std::shared_ptr<Runtime>& rt);
  void waiter(TaskPtr t, std::shared_ptr<Runtime> rt);
  void waiter_inner(const TaskPtr& t, const std::shared_ptr<Runtime>& rt);
  void stop_task(const std::string& id, const std::string& reason, const std::string& final_state);
  void expire_leases();
  Json public_view(const TaskPtr& t);
  long long task_disk(const std::string& dir);
  static int read_exit(const std::string& dir);

  Config cfg_;
  ClockFn clock_;
  std::recursive_mutex mu_;
  Resources res_;
  UtilFn util_;
  Updater* updater_ = nullptr;
  Mesh* mesh_ = nullptr;
  std::string version_ = kVersion;
  std::unique_ptr<SrcService> srcsync_;
  std::mutex srcsync_mu_;
  Scheduler sched_;
  std::map<std::string, TaskPtr> tasks_;
  std::map<std::string, std::shared_ptr<Runtime>> rt_;
  std::string root_, tasks_dir_;
  long long seq_ = 0;
  bool auth_open_ = true, tls_ = false, mtls_ = false, mdns_ = false;
  std::unique_ptr<Runner> runner_;
  double started_at_, last_tick_, last_gc_ = 0;
  long long submitted_ = 0, rejected_ = 0;
  // Accounting for metrics(): updated when a task reaches a terminal state in this process (save() is the one place every transition passes).
  struct Hist { long long b[9] = {0, 0, 0, 0, 0, 0, 0, 0, 0}; double sum = 0; long long count = 0; };
  std::mutex stat_mu_;
  std::map<std::string, Hist> run_hist_, wait_hist_;           // by kind
  std::map<std::string, long long> finished_total_;            // "kind|state"
  std::map<std::string, double> cpu_user_, cpu_sys_;           // by kind
  std::map<std::string, long long> io_read_bytes_, io_write_bytes_, out_bytes_;   // by kind: block I/O of finished tasks (512-byte blocks), bytes a task left in its dir
  // The size of the task store is measured by the maintenance thread, never by a request: state_size() returns the last published value at once,
  // however slow the disk, and nudges the thread when the value is older than cfg_.state_scan_interval.
  std::atomic<long long> state_bytes_{0};
  std::atomic<double> state_at_{-1e9};                          // mono() of the last published measurement
  long long state_size();
  void maintenance();                                           // thread: store size scans and task GC; the only place the store is walked off the waiters
  std::thread maint_;
  std::mutex maint_mu_, gc_mu_;                                 // gc_mu_ serialises collect(); no request path ever takes it
  std::condition_variable maint_cv_;
  bool gc_due_ = false, scan_due_ = false;                      // under maint_mu_
  std::map<std::string, std::deque<long long>> peak_by_kind_;   // the last peaks (bytes) of finished tasks, per kind: what the next one will probably need
  long long mem_estimate(const std::string& kind, long long declared);
  std::set<std::string> accounted_;
  long long lease_expired_total_ = 0, adopted_total_ = 0, lost_total_ = 0;
  bool account(const TaskPtr& t);   // false when the task was already counted
  EventBus bus_;
  void publish_task(const char* type, const TaskPtr& t);
  void publish_tick();               // node.status every 10 s, node.accepting and mesh.member on a change
  double status_at_ = 0;
  std::string accepting_seen_;
  std::map<std::string, std::string> member_seen_;   // mesh member -> last state published
  std::atomic<bool> halt_{false};
  std::thread loop_;
  std::mutex save_mu_;
  std::atomic<int> active_waiters_{0};
  std::unique_ptr<pool::PoolRegistry> pools_;
  std::unique_ptr<PackageGate> package_gate_;
  std::unique_ptr<PoolGate> pool_gate_;   // last: its thread calls back into the farm and must stop first
};

// Validates an input or artifact name: relative, no traversal, safe characters.
bool safe_relpath(const std::string& p);

}  // namespace farmd
