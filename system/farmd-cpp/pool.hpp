// SPDX-License-Identifier: BSD-2-Clause
// The shared task pool: work items any worker may claim, with soft leases, stealing and verify-before-work (docs/farm-pool.md).
//
//   pending --claim--> claimed(W, epoch) --begin (compare-and-swap)--> running(W, epoch) --complete--> done
//                         |  ^                                              |
//                         |  +-- steal by another worker: epoch+1           +-- lease not renewed: back to pending
//                         +-- release / unstarted past claim_ttl: stealable
//
// The Pool is the authority for its items: one record per item, changed only under one lock by compare-and-swap on (owner, epoch). It lives
// in a farmd (PoolRegistry, served at /v1/pool/...), journals every change, and is the only thing the workers and the driver have to agree on.
// Time is the authority's own steady clock; workers are told durations ("you hold this for ttl_s") and measure them on their own clock, so no
// wall-clock is ever compared across hosts.
#pragma once
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "json.hpp"

namespace farmd {
namespace pool {

struct PoolConfig {
  double claim_ttl = 120;      // seconds an unstarted claim is held before another worker may take the item
  double lease_ttl = 60;       // seconds a running item stays owned without a heartbeat
  double min_hold = 10;        // a claim must be this old before it is taken from a saturated worker (no thrash)
  long long overcommit = 2;    // claims a worker may hold beyond its slots
  int max_attempts = 3;        // explicit retryable failures of an item
  int max_lease_losses = 4;    // times an item's lease may expire (worker lost) before it is given up
  bool steal_saturated = true; // an idle worker takes unstarted claims of a worker that has no free slot
  Json to_json() const;
  static PoolConfig from_json(const Json& j, const PoolConfig& base);
  static PoolConfig from_json(const Json& j);
};

enum class St { Pending, Claimed, Running, Done, Failed };
const char* st_name(St s);

struct NewItem {
  std::string id, kind, abi;
  int priority = 0;
  Json payload, hint;          // payload: what to run; hint: the working set (source shards, bases) a thief can prefetch
};

struct Item {
  std::string id, kind, abi, owner, winner, failure;   // failure: "build" (a real result), "attempts" or "lease" (given up: a success still overrides)
  int priority = 0;
  Json payload, hint, result;
  long long seq = 0, epoch = 0, claim_seq = 0, winner_epoch = 0;
  int attempts = 0, steals = 0, duplicates = 0, lease_losses = 0;
  St st = St::Pending;
  double claim_at = 0, lease_at = 0;   // the authority's own clock; never serialized to a worker
  Json to_json() const;
  static bool from_json(const Json& j, Item* out);
};

struct Claim {
  std::string id, kind, abi, from;      // from: the previous owner when stolen
  long long epoch = 0;
  double ttl_s = 0;                     // how long the worker may hold it unstarted, on the worker's clock
  int priority = 0;
  bool stolen = false;
  Json payload, hint;
  Json to_json() const;
  static Claim from_json(const Json& j);
};

struct ClaimReq {
  std::string worker;
  long long slots = 1, running = 0, queued = 0, want = 0;
  std::vector<std::string> abis;        // only items of these ABIs (empty: any)
  // What the claimant says it still holds (unstarted claims and running items). When given, claims it has that are not in the list are forgotten ones
  // (a lost reply, a restart, a release that never arrived): they go back to the pool at once instead of waiting for their deadline.
  bool has_holding = false;
  std::vector<std::string> holding;
};

struct ClaimReply { bool reachable = true; std::vector<Claim> claims; double lease_s = 0; };
struct Verdict { bool reachable = true; std::string verdict; double lease_s = 0; };
// begin: ok | stolen | done | unknown       heartbeat: ok | lost       complete: accepted | duplicate | ignored | unknown       release: ok | ignored

// What a claimer talks to: the Pool itself (in process), or a JsonAuthority (over farmd's HTTP).
class Authority {
 public:
  virtual ~Authority() = default;
  virtual bool add(const std::vector<NewItem>& items, long long* added) = 0;   // idempotent by id
  virtual ClaimReply claim(const ClaimReq& r) = 0;
  virtual Verdict begin(const std::string& worker, const std::string& id, long long epoch) = 0;
  virtual Verdict heartbeat(const std::string& worker, const std::string& id, long long epoch) = 0;
  // ok=false: retry=true is an infrastructure failure (the item goes back to the pool), retry=false is a result (terminal).
  virtual Verdict complete(const std::string& worker, const std::string& id, long long epoch, bool ok, bool retry, const Json& result) = 0;
  virtual Verdict release(const std::string& worker, const std::string& id, long long epoch) = 0;
  virtual bool status(Json* out) = 0;
  virtual bool events(long long after, Json* out) = 0;                         // {events:[{seq,ev,item,...}], last:N}
};

class Pool : public Authority {
 public:
  using Clock = std::function<double()>;
  using Sink = std::function<void(const std::string& ev, const Json& fields)>;
  explicit Pool(std::string id, PoolConfig cfg = PoolConfig(), Clock clock = nullptr);
  // Journal: every item change is appended as one line; open() replays an existing file first (claims and leases restart their timers from now,
  // epochs are kept, so a late original claimer still loses to a thief and still wins against nobody).
  bool open(const std::string& journal_path, std::string* err);
  void on_event(Sink s) { std::lock_guard<std::mutex> l(mu_); sink_ = std::move(s); }
  const std::string& id() const { return id_; }
  PoolConfig config() const { std::lock_guard<std::mutex> l(mu_); return cfg_; }
  void set_config(const PoolConfig& c) { std::lock_guard<std::mutex> l(mu_); cfg_ = c; }

  bool add(const std::vector<NewItem>& items, long long* added) override;
  ClaimReply claim(const ClaimReq& r) override;
  Verdict begin(const std::string& worker, const std::string& id, long long epoch) override;
  Verdict heartbeat(const std::string& worker, const std::string& id, long long epoch) override;
  Verdict complete(const std::string& worker, const std::string& id, long long epoch, bool ok, bool retry, const Json& result) override;
  Verdict release(const std::string& worker, const std::string& id, long long epoch) override;
  bool status(Json* out) override;
  bool events(long long after, Json* out) override;

  bool item(const std::string& id, Item* out) const;
  std::vector<Item> items() const;
  void reap();                                   // expired running leases go back to the pool (every call of the others does this too)
  bool all_terminal() const;
  // Counters (also in status()).
  struct Counts { long long pending = 0, claimed = 0, running = 0, done = 0, failed = 0, claims = 0, steals = 0, stale_begins = 0, duplicates = 0, requeued = 0, late_wins = 0; };
  Counts counts() const;
  // Test hook: the most first-time begins ever granted for one (item, epoch); it must be 1 (one item is one record, so it is RUNNING under
  // one epoch at a time as the authority sees it).
  long long max_begins_per_epoch() const { std::lock_guard<std::mutex> l(mu_); return max_begins_; }

 private:
  Item* find(const std::string& id);
  void reap_locked();
  void emit(const std::string& ev, const Item& it, Json extra = Json::object());
  void persist(const Item& it);
  long long held_locked(const std::string& w, long long* running) const;
  void take_locked(Item& it, const std::string& w, bool steal, const std::string& from);
  mutable std::mutex mu_;
  std::string id_;
  PoolConfig cfg_;
  Clock clock_;
  Sink sink_;
  std::map<std::string, Item> items_;
  std::map<std::string, std::map<long long, long long>> begins_;   // item -> epoch -> grants
  std::map<std::string, long long> slots_;                         // worker -> slots it reported at its last claim
  long long next_seq_ = 0, claim_seq_ = 0, ev_seq_ = 0, max_begins_ = 0;
  Counts n_;
  std::deque<Json> ev_;
  int jfd_ = -1;
  std::string jpath_;
  friend class PoolRegistry;
};

// The pools a farmd hosts, by id, each journaled in `dir` (if not empty). handle() serves /v1/pool/...: `rest` is the path after "/v1/pool".
class PoolRegistry {
 public:
  explicit PoolRegistry(std::string dir = "", Pool::Clock clock = nullptr) : dir_(std::move(dir)), clock_(std::move(clock)) {}
  ~PoolRegistry();
  std::shared_ptr<Pool> get(const std::string& id, bool create, const PoolConfig& cfg = PoolConfig(), std::string* err = nullptr);
  // GET  ""                 the pools          POST /ID {config?} create or open       GET /ID status
  // POST /ID/items {items}  POST /ID/claim  POST /ID/begin  POST /ID/heartbeat  POST /ID/complete  POST /ID/release
  // GET  /ID/items?state=S  GET /ID/events?after=N
  Json handle(const std::string& method, const std::string& rest, const std::string& query, const Json& body, int* status);
 private:
  std::mutex mu_;
  std::string dir_;
  Pool::Clock clock_;
  std::map<std::string, std::shared_ptr<Pool>> pools_;
};

// An Authority over a transport (farmd HTTP, or an Env's farmd call): one request, false when it could not be made.
using Transport = std::function<bool(const std::string& method, const std::string& path, const std::string& body, int* status, std::string* reply)>;
class JsonAuthority : public Authority {
 public:
  JsonAuthority(Transport t, std::string pool_id) : t_(std::move(t)), id_(std::move(pool_id)) {}
  bool open(const PoolConfig& cfg);          // creates the pool on the host when it is not there
  bool add(const std::vector<NewItem>& items, long long* added) override;
  ClaimReply claim(const ClaimReq& r) override;
  Verdict begin(const std::string& worker, const std::string& id, long long epoch) override;
  Verdict heartbeat(const std::string& worker, const std::string& id, long long epoch) override;
  Verdict complete(const std::string& worker, const std::string& id, long long epoch, bool ok, bool retry, const Json& result) override;
  Verdict release(const std::string& worker, const std::string& id, long long epoch) override;
  bool status(Json* out) override;
  bool events(long long after, Json* out) override;
 private:
  bool call(const std::string& method, const std::string& sub, const Json& body, Json* out);
  Verdict verdict(const std::string& sub, const Json& body);
  Transport t_;
  std::string id_;
};

// The worker side: holds claims, verifies each before it starts it, heartbeats what runs, drops what was stolen. Pure logic over an Authority
// and two callbacks, so a farmd, the driver (for a worker it places on) and the simulation use the same code.  The clock is the worker's own.
class Agent {
 public:
  struct Hooks {
    std::function<void(const Claim&)> start;                         // the item passed verification: run it (the item is running until finished())
    std::function<void(const std::string& id, long long epoch)> cancel;   // a running item was lost (stolen after a lease expiry, or done elsewhere)
    std::function<void(const std::string& ev, const std::string& id)> note;   // dropped | lost | duplicate ...
  };
  Agent(std::string worker, Authority* a, long long slots, std::function<double()> clock, Hooks h, std::vector<std::string> abis = {})
      : worker_(std::move(worker)), a_(a), slots_(slots), clock_(std::move(clock)), h_(std::move(h)), abis_(std::move(abis)) {}
  void set_slots(long long n) { slots_ = n; }
  void set_overcommit(long long n) { overcommit_ = n; }
  // One round: claim up to slots + overcommit, start verified items while slots are free, heartbeat what runs. Returns the items started.
  std::vector<std::string> step();
  // The executor reports an item ended. ok=false with retry means an infrastructure failure.
  void finished(const std::string& id, bool ok, bool retry = false, const Json& result = Json::object());
  size_t queued() const { return queue_.size(); }
  size_t running() const { return running_.size(); }
  long long dropped() const { return dropped_; }
  size_t unreported() const { return pending_.size(); }
  // Give back everything unstarted (a drain).
  void release_all();
 private:
  struct Held { Claim c; double at = 0; };
  struct Run { long long epoch = 0; double hb_at = 0; };
  std::string worker_;
  Authority* a_;
  long long slots_, overcommit_ = 2, dropped_ = 0;
  std::function<double()> clock_;
  Hooks h_;
  std::vector<std::string> abis_;
  struct Done { std::string id; long long epoch = 0; bool ok = true, retry = false; Json result; };
  std::deque<Held> queue_;
  std::vector<Done> pending_;
  std::map<std::string, Run> running_;
  double lease_s_ = 60;
};

}  // namespace pool
}  // namespace farmd
