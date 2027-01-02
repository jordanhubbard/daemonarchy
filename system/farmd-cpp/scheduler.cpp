// SPDX-License-Identifier: BSD-2-Clause
#include "scheduler.hpp"

#include <algorithm>
#include <chrono>
#include <cstdlib>

namespace farmd {

static double mono() {
  using namespace std::chrono;
  return duration<double>(steady_clock::now().time_since_epoch()).count();
}

Scheduler::Scheduler(SchedConfig cfg, std::function<Util()> util, std::function<double()> clock, std::function<Totals()> totals, std::recursive_mutex* shared_mu)
    : cfg_(cfg), util_(std::move(util)), clock_(clock ? std::move(clock) : std::function<double()>(mono)), totals_(std::move(totals)), mu_(shared_mu ? *shared_mu : own_mu_) {}

void Scheduler::sort() {
  std::stable_sort(queue_.begin(), queue_.end(), [](const TaskPtr& a, const TaskPtr& b) {
    return a->priority != b->priority ? a->priority > b->priority : a->seq < b->seq;
  });
}

bool Scheduler::would_run(double u) const {
  return queue_.empty() && u < cfg_.run && static_cast<int>(running_.size()) < cfg_.max_running;
}

// The node's own sense of capacity: queued tasks per running task it will take before it says no.  A node that measures more CPUs takes a deeper queue.
double Scheduler::ratio_limit() const {
  if (cfg_.backlog_ratio > 0) return cfg_.backlog_ratio;
  return totals_ ? std::max(1, totals_().cpus) : 4;
}

bool Scheduler::ratio_full() const {
  return static_cast<double>(queue_.size()) >= ratio_limit() * static_cast<double>(std::max<size_t>(1, running_.size()));
}

std::optional<Rejection> Scheduler::admit(const TaskPtr& t) {
  std::lock_guard<std::recursive_mutex> g(mu_);
  Util u = util_();
  Rejection r;
  r.util = u; r.retry_after = cfg_.retry_after; r.backlog_length = static_cast<int>(queue_.size()); r.backlog_max = cfg_.max_backlog;
  if (draining_) { r.code = "draining"; r.status = 503; r.reason = "node is draining for an update"; return r; }
  if (gate(u) >= cfg_.reject) { r.code = "overloaded"; r.status = 503; r.reason = "utilization (mean over the reject window for cpu and io) >= reject threshold"; return r; }
  if (static_cast<int>(queue_.size()) >= cfg_.max_backlog && !would_run(u.max)) {
    r.code = "backlog_full"; r.status = 429; r.reason = "backlog is full"; return r;
  }
  if (ratio_full() && !would_run(u.max)) {
    r.code = "backlog_full"; r.status = 429; r.reason = "queued tasks reached this node's capacity per running task"; return r;
  }
  t->enqueued = clock_();
  queue_.push_back(t);
  sort();
  return std::nullopt;
}

void Scheduler::reprioritize() { std::lock_guard<std::recursive_mutex> g(mu_); sort(); }

TaskPtr Scheduler::remove_queued(const std::string& id) {
  std::lock_guard<std::recursive_mutex> g(mu_);
  for (auto it = queue_.begin(); it != queue_.end(); ++it)
    if ((*it)->id == id) { TaskPtr t = *it; queue_.erase(it); return t; }
  return nullptr;
}

bool Scheduler::fits(const TaskPtr& t) {
  if (!totals_) return true;
  Totals tot = totals_();
  long long used_mem = 0;
  int used_cpu = 0;
  for (const auto& r : running_) { used_mem += r->res.mem_bytes; used_cpu += r->res.cpus; }
  bool mem_ok = !tot.mem_total || used_mem + t->res.mem_bytes <= tot.mem_total;
  if (mem_ok && tot.mem_avail > 0 && !running_.empty()) {   // the sense loop: what is free now, minus what running tasks have yet to claim
    long long need = mem_need_ ? mem_need_(t) : t->res.mem_bytes;
    mem_ok = need + tot.mem_growth <= tot.mem_avail;
  }
  bool cpu_ok = running_.empty() || used_cpu + t->res.cpus <= std::max(tot.cpus, cfg_.max_running);
  return mem_ok && cpu_ok;
}

static int label_int(const TaskPtr& t, const char* key) {
  auto it = t->labels.find(key);
  return it == t->labels.end() ? 0 : std::max(0, std::atoi(it->second.c_str()));
}

int Scheduler::share_grant(const TaskPtr& t, double now) {
  const int asked = label_int(t, kShareSlots);
  if (asked == 0) return -1;
  const int slots = std::min(256, cfg_.build_slots > 0 ? cfg_.build_slots : asked);
  if (now - t->enqueued < cfg_.share_settle) return 0;
  int used = 0, waiting = 0;
  for (const auto& r : running_) if (label_int(r, kShareSlots) > 0) used += std::max(1, label_int(r, kShareTokens));
  for (const auto& q : queue_) if (label_int(q, kShareSlots) > 0) waiting++;
  const int free = slots - used;
  if (free < 1) return 0;
  const int most = std::max(1, slots - (slots >= 3 ? cfg_.build_reserve : 0));
  return std::max(1, std::min(most, free / std::max(1, waiting)));
}

std::vector<TaskPtr> Scheduler::pump(const std::function<void(const TaskPtr&)>& start, const std::function<void(const TaskPtr&)>& drop) {
  std::vector<TaskPtr> started;
  std::lock_guard<std::recursive_mutex> g(mu_);
  if (draining_) return started;
  size_t i = 0;   // the head, unless the start gate defers it (a pool claim being verified): then the next one is looked at, without overtaking on resources
  while (i < queue_.size()) {
    double u = util_().max;
    if (u >= cfg_.run || static_cast<int>(running_.size()) >= cfg_.max_running) break;
    double now = clock_();
    if (last_start_ && now - *last_start_ < cfg_.start_settle) break;
    TaskPtr head = queue_[i];
    const int share = share_grant(head, now);
    if (share == 0) { i++; continue; }   // its tokens are taken (or it has just arrived): what does not share the node may still start
    if (gate_) {
      int v = gate_(head, cfg_.max_running - static_cast<int>(running_.size()));
      if (v == 2) { queue_.erase(queue_.begin() + static_cast<long>(i)); if (drop) drop(head); continue; }
      if (v == 1) { i++; continue; }
    }
    if (!fits(head)) break;  // strict: never skip a task that is ready to start
    queue_.erase(queue_.begin() + static_cast<long>(i));
    running_.push_back(head);
    last_start_ = now;
    if (share > 0) {
      head->labels[kShareTokens] = std::to_string(share);
      if (cfg_.build_slots > 0) head->labels[kShareSlots] = std::to_string(std::min(256, cfg_.build_slots));
    }
    started.push_back(head);
    start(head);
  }
  return started;
}

void Scheduler::finished(const std::string& id) {
  std::lock_guard<std::recursive_mutex> g(mu_);
  running_.erase(std::remove_if(running_.begin(), running_.end(), [&](const TaskPtr& t) { return t->id == id; }), running_.end());
}

void Scheduler::add_queued(const TaskPtr& t) { std::lock_guard<std::recursive_mutex> g(mu_); t->enqueued = clock_(); queue_.push_back(t); sort(); }

void Scheduler::add_running(const TaskPtr& t) { std::lock_guard<std::recursive_mutex> g(mu_); running_.push_back(t); }

std::string Scheduler::accepting() {
  std::lock_guard<std::recursive_mutex> g(mu_);
  double u = util_().max;
  if (draining_ || gate(util_()) >= cfg_.reject) return "reject";
  if (static_cast<int>(queue_.size()) >= cfg_.max_backlog && !would_run(u)) return "reject";
  if (ratio_full() && !would_run(u)) return "reject";
  if (u < cfg_.run && static_cast<int>(running_.size()) < cfg_.max_running && queue_.empty()) return "run";
  return "backlog";
}

void Scheduler::set_draining(bool d) { std::lock_guard<std::recursive_mutex> g(mu_); draining_ = d; }
bool Scheduler::draining() { std::lock_guard<std::recursive_mutex> g(mu_); return draining_; }
std::vector<TaskPtr> Scheduler::queue() { std::lock_guard<std::recursive_mutex> g(mu_); return queue_; }
size_t Scheduler::running_count() { std::lock_guard<std::recursive_mutex> g(mu_); return running_.size(); }
std::vector<TaskPtr> Scheduler::running() { std::lock_guard<std::recursive_mutex> g(mu_); return running_; }

}  // namespace farmd
