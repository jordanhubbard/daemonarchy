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

struct SchedConfig {
  double run = 0.80, reject = 0.95;
  int max_backlog = 64, max_running = 4, retry_after = 30;
  double backlog_ratio = 0;   // refuse work once queued tasks reach this many per running task; 0: the number of CPUs the node measures
  double start_settle = 0;
};

struct Rejection {
  std::string code, reason;  // overloaded | backlog_full | draining
  int status = 503, retry_after = 30;
  Util util;
  int backlog_length = 0, backlog_max = 0;
};

struct Totals { long long mem_total = 0; int cpus = 0; };

class Scheduler {
 public:
  Scheduler(SchedConfig cfg, std::function<Util()> util, std::function<double()> clock = nullptr,
            std::function<Totals()> totals = nullptr, std::recursive_mutex* shared_mu = nullptr);

  // Enqueue; never starts the task (the pump starts the head, so a new task cannot overtake the backlog).
  std::optional<Rejection> admit(const TaskPtr& t);
  void reprioritize();
  TaskPtr remove_queued(const std::string& id);
  // Start queued tasks, head first, while utilization allows. Returns started tasks.
  std::vector<TaskPtr> pump(const std::function<void(const TaskPtr&)>& start);
  void finished(const std::string& id);
  void add_running(const TaskPtr& t);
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
  bool would_run(double u) const;
  bool fits(const TaskPtr& t);
  void sort();
  SchedConfig cfg_;
  std::function<Util()> util_;
  std::function<double()> clock_;
  std::function<Totals()> totals_;
  std::vector<TaskPtr> queue_, running_;
  bool draining_ = false;
  std::optional<double> last_start_;
  std::recursive_mutex own_mu_;
  std::recursive_mutex& mu_;  // may be the owner's mutex so callbacks cannot invert lock order
};

}  // namespace farmd
