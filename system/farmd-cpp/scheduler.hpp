// SPDX-License-Identifier: BSD-2-Clause
// Queue, admission and back-pressure. Pure logic: utilization and the clock are injected.
#pragma once
#include <functional>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

#include "task.hpp"

namespace farmd {

// A task that carries the label share.slots=N (a fan-out build chunk) shares the node: the running ones hold at most N tokens in all, and each is told at
// its start how many it got (FARMD_SHARE_TOKENS of FARMD_SHARE_SLOTS) to size its jobs and memory by. A task alone in the queue takes what is free.
constexpr const char* kShareSlots = "share.slots";
constexpr const char* kShareTokens = "share.tokens";   // set by the scheduler when the task starts

struct SchedConfig {
  double run = 0.80, reject = 0.95;
  int max_backlog = 64, max_running = 4, retry_after = 30;
  double backlog_ratio = 0;   // refuse work once queued tasks reach this many per running task; 0: the number of CPUs the node measures
  double start_settle = 0;
  // Shared tasks. build_slots: this node's own N (0: what the task's label says, the submitter's configuration of this worker). build_reserve: tokens one
  // task never takes (from N = 3 up), so that work arriving behind a long build is not stuck behind it. share_settle: how long such a task waits in the
  // queue before it starts, so that a burst of submissions is seen whole before the node is divided.
  int build_slots = 0, build_reserve = 1;
  double share_settle = 2;
  // Seconds over which cpu and disk-io utilization are averaged for admission (a short spike, as Bazel starts, must not refuse work), and the
  // windows of the two means the status reports.  Memory and disk space are always judged as they are now.
  double reject_window = 60, mean_window_1m = 60, mean_window_5m = 300;
};

struct Rejection {
  std::string code, reason;  // overloaded | backlog_full | draining
  int status = 503, retry_after = 30;
  Util util;
  int backlog_length = 0, backlog_max = 0;
};

struct Totals {
  long long mem_total = 0; int cpus = 0;
  long long mem_avail = 0;    // measured free memory now (0: the host cannot tell)
  long long mem_growth = 0;   // what running tasks are still expected to claim (their kind's observed peak minus what they use now)
};

class Scheduler {
 public:
  Scheduler(SchedConfig cfg, std::function<Util()> util, std::function<double()> clock = nullptr,
            std::function<Totals()> totals = nullptr, std::recursive_mutex* shared_mu = nullptr);

  // Enqueue; never starts the task (the pump starts the head, so a new task cannot overtake the backlog).
  std::optional<Rejection> admit(const TaskPtr& t);
  void reprioritize();
  TaskPtr remove_queued(const std::string& id);
  // Start queued tasks, head first, while utilization allows. Returns started tasks.
  // `drop` is called for a task the start gate refuses for good (it is removed from the queue and never started).
  std::vector<TaskPtr> pump(const std::function<void(const TaskPtr&)>& start, const std::function<void(const TaskPtr&)>& drop = nullptr);
  // The gate is asked about a queued task at the moment it could start (a free slot, utilization allows): 0 start it, 1 not now (the next one is
  // looked at), 2 drop it. Its second argument is how many more tasks may start. Used by the pool claims (pool_gate.hpp).
  using GateFn = std::function<int(const TaskPtr&, int budget)>;
  void set_start_gate(GateFn g) { gate_ = std::move(g); }
  void finished(const std::string& id);
  void add_running(const TaskPtr& t);
  // What a task is expected to use at its peak, from what its kind has used before; the node starts it only when it has that much free beyond
  // what running tasks have yet to claim.  Without it the declared memory limit is the estimate.
  void set_mem_need(std::function<long long(const TaskPtr&)> f) { mem_need_ = std::move(f); }
  void add_queued(const TaskPtr& t);  // restart recovery: no admission checks
  std::string accepting();  // run | backlog | reject
  double ratio_limit() const;   // queued tasks per running task this node accepts before refusing more
  bool ratio_full() const;
  void set_draining(bool d);
  bool draining();
  std::vector<TaskPtr> queue();
  size_t running_count();
  std::vector<TaskPtr> running();
  SchedConfig& config() { return cfg_; }

 private:
  static double gate(const Util& u) { return u.gate >= 0 ? u.gate : u.max; }   // what admission compares to the reject threshold
  bool would_run(double u) const;
  bool fits(const TaskPtr& t);
  int share_grant(const TaskPtr& t, double now);   // tokens to start a shared task with; 0: not now; -1: not a shared task
  void sort();
  SchedConfig cfg_;
  std::function<Util()> util_;
  std::function<long long(const TaskPtr&)> mem_need_;
  std::function<double()> clock_;
  GateFn gate_;
  std::function<Totals()> totals_;
  std::vector<TaskPtr> queue_, running_;
  bool draining_ = false;
  std::optional<double> last_start_;
  std::recursive_mutex own_mu_;
  std::recursive_mutex& mu_;  // may be the owner's mutex so callbacks cannot invert lock order
};

}  // namespace farmd
