// SPDX-License-Identifier: BSD-2-Clause
// The event stream of one farmd (docs/roadmap/farm-service.md, "Event stream"): a bounded ring of events with one sequence per process, read as JSON (long-poll)
// or followed as Server-Sent Events. A subscriber is a position in the ring; nothing is buffered per subscriber.
#pragma once
#include <atomic>
#include <condition_variable>
#include <deque>
#include <functional>
#include <mutex>
#include <string>

#include "json.hpp"

namespace farmd {

class EventBus {
 public:
  explicit EventBus(std::string node = "", size_t capacity = 4096) : node_(std::move(node)), cap_(capacity) {}
  void set_node(const std::string& n);
  void set_hello(const Json& extra);   // version and features shown in the hello event
  // Appends an event and wakes the subscribers. `client` is the owner of a task event ("" for a node event: every subscriber sees it). Returns its sequence.
  long long publish(const std::string& type, const std::string& client, const Json& data);

  // Who is asking: a client sees its own task events and every node event; an admin sees all.
  struct Who { std::string client; bool admin = false; };

  // The JSON form: events after `after` (waiting up to wait_s for one), {events, last, oldest, epoch}. after < 0: the current sequence at once.
  Json read(const Who& who, long long after, double wait_s, int limit, const std::string& types);

  // The SSE form: writes hello, a stream.gap if `after` is older than the ring (or newer than anything issued), the replay, then follows. `write` gets
  // complete SSE text and returns false when the peer is gone or too slow (a send timeout), which ends the stream. Returns when the stream ends.
  // false (nothing written) when max_streams are already open.
  bool stream(const Who& who, long long after, const std::string& types, const std::function<bool(const std::string&)>& write, double ping_seconds = 15);

  void shutdown();                       // ends every stream and long-poll
  int open_streams() const { return streams_.load(); }
  long long last() const;
  static constexpr int kMaxStreams = 64;

 private:
  struct Ev { long long seq; double time; std::string type, client; Json data; };
  Json envelope(const Ev& e) const;
  static bool wanted(const std::string& types, const std::string& type);
  static bool visible(const Who& w, const Ev& e) { return w.admin || e.client.empty() || e.client == w.client; }
  mutable std::mutex mu_;
  std::condition_variable cv_;
  std::deque<Ev> ring_;
  long long seq_ = 0;
  std::string node_, epoch_;
  Json hello_ = Json::object();
  size_t cap_;
  bool stop_ = false;
  std::atomic<int> streams_{0};
  long long oldest_locked() const { return ring_.empty() ? seq_ + 1 : ring_.front().seq; }
  void ensure_epoch_locked();
};

}  // namespace farmd
