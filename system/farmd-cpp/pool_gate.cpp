// SPDX-License-Identifier: BSD-2-Clause
#include "pool_gate.hpp"

#include <algorithm>

#include "http.hpp"
#include "json.hpp"

namespace farmd {

PoolGate::PoolGate(Hooks h) : h_(std::move(h)) { th_ = std::thread([this] { loop(); }); }
PoolGate::~PoolGate() { stop(); }

void PoolGate::stop() {
  {
    std::lock_guard<std::mutex> l(mu_);
    if (stop_) return;
    stop_ = true;
  }
  cv_.notify_all();
  if (th_.joinable()) th_.join();
}

PoolGate::Out PoolGate::check(const TaskPtr& t, int budget) {
  std::lock_guard<std::mutex> l(mu_);
  double now = h_.clock();
  auto it = tasks_.find(t->id);
  if (it == tasks_.end()) {
    S s;
    s.home = t->labels.at("pool.home"); s.item = t->labels.at("pool.item");
    s.pool = t->labels.count("pool.id") ? t->labels.at("pool.id") : "default";
    s.worker = t->labels.count("pool.worker") ? t->labels.at("pool.worker") : "";
    s.epoch = atoll(t->labels.count("pool.epoch") ? t->labels.at("pool.epoch").c_str() : "0");
    it = tasks_.emplace(t->id, s).first;
  }
  S& s = it->second;
  switch (s.ph) {
    case Ph::Ok: s.ph = Ph::Running; s.next_hb = now + s.lease / 3; return Out::Start;
    case Ph::Refused: tasks_.erase(it); return Out::Drop;
    case Ph::Want: case Ph::Asking: return Out::Defer;
    case Ph::Running: return Out::Start;
    case Ph::Idle: break;
  }
  if (now < s.retry_at) return Out::Defer;
  int pending = 0;   // verifications in flight or answered but not yet started count against the free slots
  for (const auto& kv : tasks_) if (kv.second.ph == Ph::Want || kv.second.ph == Ph::Asking || kv.second.ph == Ph::Ok) pending++;
  if (pending >= budget) return Out::Defer;
  s.ph = Ph::Want;
  cv_.notify_all();
  return Out::Defer;
}

void PoolGate::adopt(const TaskPtr& t) {
  if (!is_pool_task(*t)) return;
  std::lock_guard<std::mutex> l(mu_);
  S s;
  s.home = t->labels.at("pool.home"); s.item = t->labels.at("pool.item");
  s.pool = t->labels.count("pool.id") ? t->labels.at("pool.id") : "default";
  s.worker = t->labels.count("pool.worker") ? t->labels.at("pool.worker") : "";
  s.epoch = atoll(t->labels.count("pool.epoch") ? t->labels.at("pool.epoch").c_str() : "0");
  s.ph = Ph::Running; s.next_hb = 0;
  tasks_[t->id] = s;
  cv_.notify_all();
}

void PoolGate::finished(const TaskPtr& t) {
  if (!is_pool_task(*t)) return;
  std::lock_guard<std::mutex> l(mu_);
  auto it = tasks_.find(t->id);
  if (it == tasks_.end()) return;
  if (t->state == "succeeded" && it->second.ph == Ph::Running) {
    Job j; j.task = t->id; j.home = it->second.home; j.pool = it->second.pool; j.item = it->second.item; j.worker = it->second.worker; j.epoch = it->second.epoch;
    done_.push_back(j);
  }   // a task that failed or was cancelled just stops heartbeating: its lease runs out and the item goes back to the pool (or the driver, which reads the log, reports it)
  tasks_.erase(it);
  cv_.notify_all();
}

bool PoolGate::call(const std::string& home, const std::string& path, const std::string& body, int* status, std::string* reply) {
  Response r;
  std::string err;
  std::map<std::string, std::string> hd{{"Content-Type", "application/json"}};
  std::string tok = h_.token ? h_.token() : "";
  if (!tok.empty()) hd["Authorization"] = "Bearer " + tok;
  if (!http_request(home, "POST", path, hd, body, &r, &err, 3)) return false;
  *status = r.status;
  *reply = r.body;
  return true;
}

void PoolGate::loop() {
  for (;;) {
    struct Ask { std::string task, home, pool, item, worker, kind; long long epoch; };
    std::vector<Ask> asks;
    std::vector<Job> dones;
    {
      std::unique_lock<std::mutex> l(mu_);
      cv_.wait_for(l, std::chrono::milliseconds(500));
      if (stop_) return;
      double now = h_.clock();
      for (auto& kv : tasks_) {
        S& s = kv.second;
        if (s.ph == Ph::Want) { s.ph = Ph::Asking; asks.push_back({kv.first, s.home, s.pool, s.item, s.worker, "begin", s.epoch}); }
        else if (s.ph == Ph::Running && now >= s.next_hb) { s.next_hb = now + s.lease / 3; asks.push_back({kv.first, s.home, s.pool, s.item, s.worker, "heartbeat", s.epoch}); }
      }
      for (auto it = done_.begin(); it != done_.end();) { if (it->due <= now) { dones.push_back(*it); it = done_.erase(it); } else ++it; }
    }
    bool kick = false;
    std::vector<std::string> cancels;
    for (const Ask& a : asks) {
      Json b = Json(Json::Obj{{"worker", Json(a.worker)}, {"item", Json(a.item)}, {"epoch", Json(a.epoch)}});
      int st = 0;
      std::string reply;
      bool ok = call(a.home, "/v1/pool/" + a.pool + "/" + a.kind, b.dump(), &st, &reply) && st == 200;
      Json j;
      if (ok) ok = Json::parse(reply, &j, nullptr);
      std::lock_guard<std::mutex> l(mu_);
      auto it = tasks_.find(a.task);
      if (it == tasks_.end()) continue;
      S& s = it->second;
      if (a.kind == "begin") {
        if (!ok) { s.ph = Ph::Idle; s.retry_at = h_.clock() + 3; continue; }   // cannot verify: the task waits (never starts blind)
        if (j.get("verdict").str() == "ok") { s.ph = Ph::Ok; if (j.get("lease_s").as_double() > 0) s.lease = j.get("lease_s").as_double(); verified_++; }
        else { s.ph = Ph::Refused; refused_++; }
        kick = true;
      } else if (ok && j.get("verdict").str() != "ok") {   // the lease was lost (the worker was cut off and the item given to another): this run is a duplicate
        lost_++;
        cancels.push_back(a.task);
        tasks_.erase(it);
      } else if (ok && j.get("lease_s").as_double() > 0) s.lease = j.get("lease_s").as_double();
    }
    for (const std::string& id : cancels) if (h_.cancel) h_.cancel(id, "pool item lost to another worker");
    for (Job j : dones) {
      Json b = Json(Json::Obj{{"worker", Json(j.worker)}, {"item", Json(j.item)}, {"epoch", Json(j.epoch)}, {"ok", Json(true)},
                              {"result", Json(Json::Obj{{"task", Json(j.task)}, {"via", Json("farmd")}})}});
      int st = 0;
      std::string reply;
      if (!call(j.home, "/v1/pool/" + j.pool + "/complete", b.dump(), &st, &reply) || st >= 500) {   // tell it again later: a finished build must not be lost to a blip
        if (++j.tries < 200) { j.due = h_.clock() + std::min(30.0, 1.0 + j.tries); std::lock_guard<std::mutex> l(mu_); done_.push_back(j); }
      }
    }
    if (kick && h_.kick) h_.kick();
  }
}

}  // namespace farmd
