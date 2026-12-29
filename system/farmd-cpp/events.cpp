// SPDX-License-Identifier: BSD-2-Clause
#include "events.hpp"

#include <unistd.h>

#include <chrono>
#include <ctime>
#include <vector>

namespace farmd {

namespace {
double wall() { return std::chrono::duration<double>(std::chrono::system_clock::now().time_since_epoch()).count(); }

std::string sse(const std::string& type, long long id, const std::string& data) {
  std::string s;
  if (id >= 0) s += "id: " + std::to_string(id) + "\n";
  s += "event: " + type + "\ndata: " + data + "\n\n";
  return s;
}
}  // namespace

void EventBus::set_node(const std::string& n) { std::lock_guard<std::mutex> l(mu_); node_ = n; }
void EventBus::set_hello(const Json& extra) { std::lock_guard<std::mutex> l(mu_); hello_ = extra; }

void EventBus::ensure_epoch_locked() {
  if (epoch_.empty()) epoch_ = std::to_string(static_cast<long long>(getpid())) + "-" + std::to_string(static_cast<long long>(time(nullptr)));
}

long long EventBus::last() const { std::lock_guard<std::mutex> l(mu_); return seq_; }

long long EventBus::publish(const std::string& type, const std::string& client, const Json& data) {
  std::lock_guard<std::mutex> l(mu_);
  ring_.push_back({++seq_, wall(), type, client, data});
  if (ring_.size() > cap_) ring_.pop_front();
  cv_.notify_all();
  return seq_;
}

Json EventBus::envelope(const Ev& e) const {
  Json o = Json::object();
  o["seq"] = e.seq; o["time"] = e.time; o["node"] = node_; o["type"] = e.type;
  if (!e.client.empty()) o["client"] = e.client;
  o["data"] = e.data;
  return o;
}

bool EventBus::wanted(const std::string& types, const std::string& type) {
  if (types.empty()) return true;
  size_t i = 0;
  while (i <= types.size()) {
    size_t j = types.find(',', i);
    if (j == std::string::npos) j = types.size();
    std::string p = types.substr(i, j - i);
    if (!p.empty() && (p == type || (p.back() == '.' && type.compare(0, p.size(), p) == 0))) return true;
    i = j + 1;
  }
  return false;
}

Json EventBus::read(const Who& who, long long after, double wait_s, int limit, const std::string& types) {
  std::unique_lock<std::mutex> l(mu_);
  ensure_epoch_locked();
  if (after >= 0 && wait_s > 0 && seq_ <= after) cv_.wait_for(l, std::chrono::duration<double>(std::min(wait_s, 60.0)), [&] { return seq_ > after || stop_; });
  Json arr = Json::array();
  if (after >= 0) {
    bool reset = after > seq_;
    long long from = reset ? oldest_locked() - 1 : after;
    if (reset || from + 1 < oldest_locked()) {   // the ring does not reach back that far (or this is another process)
      arr.push(Json(Json::Obj{{"seq", Json(seq_)}, {"time", Json(wall())}, {"node", Json(node_)}, {"type", Json("stream.gap")},
                              {"data", Json(Json::Obj{{"requested", Json(after)}, {"oldest", Json(oldest_locked())}, {"last", Json(seq_)}, {"reset", Json(reset)}})}}));
      from = oldest_locked() - 1;
    }
    for (const Ev& e : ring_) {
      if (e.seq <= from || !visible(who, e) || !wanted(types, e.type)) continue;
      if (static_cast<int>(arr.arr().size()) >= limit) break;
      arr.push(envelope(e));
    }
  }
  Json o = Json::object();
  o["events"] = arr; o["last"] = seq_; o["oldest"] = oldest_locked(); o["epoch"] = epoch_;
  return o;
}

bool EventBus::stream(const Who& who, long long after, const std::string& types, const std::function<bool(const std::string&)>& write, double ping_seconds) {
  if (streams_.fetch_add(1) >= kMaxStreams) { streams_.fetch_sub(1); return false; }
  struct Guard { std::atomic<int>& n; ~Guard() { n.fetch_sub(1); } } guard{streams_};
 long long cursor;
  std::vector<std::string> first;   // written after the lock is released: a slow peer must never hold up the publishers
  {
    std::unique_lock<std::mutex> l(mu_);
    ensure_epoch_locked();
    Json h = hello_;
    h["epoch"] = epoch_; h["last"] = seq_; h["oldest"] = oldest_locked(); h["node"] = node_;
    first.push_back(sse("hello", -1, h.dump()));
    cursor = after < 0 ? seq_ : after;
    if (after >= 0 && (after > seq_ || after + 1 < oldest_locked())) {
      Json g = Json::object();
      g["requested"] = after; g["oldest"] = oldest_locked(); g["last"] = seq_; g["reset"] = after > seq_;
      Json e = Json::object();
      e["seq"] = seq_; e["time"] = wall(); e["node"] = node_; e["type"] = "stream.gap"; e["data"] = g;
      first.push_back(sse("stream.gap", -1, e.dump()));
      cursor = oldest_locked() - 1;
    }
  }
  for (const auto& s : first) if (!write(s)) return true;
  for (;;) {
    std::vector<std::string> out;
    bool idle = false;
    {
      std::unique_lock<std::mutex> l(mu_);
      if (!cv_.wait_for(l, std::chrono::duration<double>(ping_seconds), [&] { return seq_ > cursor || stop_; })) idle = true;
      if (stop_) return true;
      if (cursor + 1 < oldest_locked() && seq_ > cursor) {   // fell more than a ring behind while it was being written to
        Json g = Json::object();
        g["requested"] = cursor; g["oldest"] = oldest_locked(); g["last"] = seq_; g["reset"] = false;
        Json e = Json::object();
        e["seq"] = seq_; e["time"] = wall(); e["node"] = node_; e["type"] = "stream.gap"; e["data"] = g;
        out.push_back(sse("stream.gap", -1, e.dump()));
        cursor = oldest_locked() - 1;
      }
      size_t n = 0;
      for (const Ev& e : ring_) {
        if (e.seq <= cursor) continue;
        if (n >= 256) break;   // a batch; the loop comes back for the rest
        cursor = e.seq;
        ++n;
        if (visible(who, e) && wanted(types, e.type)) out.push_back(sse(e.type, e.seq, envelope(e).dump()));
      }
    }
    if (out.empty() && idle) out.push_back(": ping\n\n");
    for (const auto& s : out) if (!write(s)) return true;
  }
}

void EventBus::shutdown() { std::lock_guard<std::mutex> l(mu_); stop_ = true; cv_.notify_all(); }

}  // namespace farmd
