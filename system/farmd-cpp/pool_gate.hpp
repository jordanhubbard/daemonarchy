// SPDX-License-Identifier: BSD-2-Clause
// The farmd side of the shared task pool (pool.hpp, docs/farm-pool.md): a task submitted with pool labels is a claim on a pool item. It is verified
// against the pool's authority at the moment it would move from queued to running (a compare-and-swap on the item's claim; a stolen or finished item is
// dropped without running), a running one heartbeats its lease, and a successful one reports the item done. All calls to the authority are made by
// one background thread; nothing here blocks the farm's lock.
//
// Labels: pool.home (endpoint of the authority farmd), pool.id, pool.item, pool.epoch, pool.worker (the name the claim was made under).
#pragma once
#include <atomic>
#include <condition_variable>
#include <functional>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "task.hpp"

namespace farmd {

class PoolGate {
 public:
  struct Hooks {
    std::function<void()> kick;                                                          // something changed: run the scheduler's pump
    std::function<void(const std::string& task_id, const std::string& why)> cancel;      // stop a running task (its item was lost)
    std::function<std::string()> token;                                                  // bearer token for the authority ("" for none)
    std::function<double()> clock;                                                       // steady seconds
  };
  enum class Out { Start, Defer, Drop };
  explicit PoolGate(Hooks h);
  ~PoolGate();
  static bool is_pool_task(const Task& t) { return t.labels.count("pool.item") != 0 && t.labels.count("pool.home") != 0; }
  // Called by the scheduler for a queued task that has a free slot to start in; `budget` is how many more tasks may start.
  Out check(const TaskPtr& t, int budget);
  void adopt(const TaskPtr& t);     // a running task re-adopted after a restart: keep its lease alive
  void finished(const TaskPtr& t);  // a task reached a terminal state
  void stop();
  long long verified() const { return verified_; }
  long long refused() const { return refused_; }
  long long lost() const { return lost_; }

 private:
  enum class Ph { Idle, Want, Asking, Ok, Refused, Running };
  struct S {
    std::string home, pool, item, worker;
    long long epoch = 0;
    Ph ph = Ph::Idle;
    double retry_at = 0, next_hb = 0, lease = 60;
  };
  struct Job { std::string task, home, pool, item, worker; long long epoch = 0; double due = 0; int tries = 0; };
  void loop();
  bool call(const std::string& home, const std::string& path, const std::string& body, int* status, std::string* reply);
  Hooks h_;
  std::mutex mu_;
  std::condition_variable cv_;
  std::map<std::string, S> tasks_;
  std::vector<Job> done_;
  bool stop_ = false;
  std::thread th_;
  std::atomic<long long> verified_{0}, refused_{0}, lost_{0};
};

}  // namespace farmd
