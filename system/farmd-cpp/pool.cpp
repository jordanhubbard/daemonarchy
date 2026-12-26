// SPDX-License-Identifier: BSD-2-Clause
#include "pool.hpp"

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <chrono>
#include <fstream>
#include <set>
#include <sstream>


namespace farmd {
namespace pool {

namespace {
double mono() {
  using namespace std::chrono;
  return duration<double>(steady_clock::now().time_since_epoch()).count();
}
const size_t kMaxEvents = 20000;
bool abi_ok(const std::vector<std::string>& abis, const std::string& abi) { return abis.empty() || abi.empty() || std::find(abis.begin(), abis.end(), abi) != abis.end(); }
St st_of(const std::string& s) {
  if (s == "claimed") return St::Claimed;
  if (s == "running") return St::Running;
  if (s == "done") return St::Done;
  if (s == "failed") return St::Failed;
  return St::Pending;
}
}  // namespace

const char* st_name(St s) {
  switch (s) {
    case St::Pending: return "pending";
    case St::Claimed: return "claimed";
    case St::Running: return "running";
    case St::Done: return "done";
    case St::Failed: return "failed";
  }
  return "pending";
}

// ---- JSON ----------------------------------------------------------------------------------------------------------------------------------
Json PoolConfig::to_json() const {
  Json o = Json::object();
  o["claim_ttl"] = claim_ttl; o["lease_ttl"] = lease_ttl; o["min_hold"] = min_hold; o["overcommit"] = overcommit;
  o["max_attempts"] = max_attempts; o["max_lease_losses"] = max_lease_losses; o["steal_saturated"] = steal_saturated;
  return o;
}
PoolConfig PoolConfig::from_json(const Json& j) { return from_json(j, PoolConfig()); }
PoolConfig PoolConfig::from_json(const Json& j, const PoolConfig& b) {
  PoolConfig c = b;
  if (!j.is_object()) return c;
  if (j.has("claim_ttl")) c.claim_ttl = j.get("claim_ttl").as_double(c.claim_ttl);
  if (j.has("lease_ttl")) c.lease_ttl = j.get("lease_ttl").as_double(c.lease_ttl);
  if (j.has("min_hold")) c.min_hold = j.get("min_hold").as_double(c.min_hold);
  if (j.has("overcommit")) c.overcommit = j.get("overcommit").as_int(c.overcommit);
  if (j.has("max_attempts")) c.max_attempts = static_cast<int>(j.get("max_attempts").as_int(c.max_attempts));
  if (j.has("max_lease_losses")) c.max_lease_losses = static_cast<int>(j.get("max_lease_losses").as_int(c.max_lease_losses));
  if (j.has("steal_saturated")) c.steal_saturated = j.get("steal_saturated").as_bool(c.steal_saturated);
  if (c.claim_ttl <= 0) c.claim_ttl = b.claim_ttl;
  if (c.lease_ttl <= 0) c.lease_ttl = b.lease_ttl;
  if (c.overcommit < 0) c.overcommit = 0;
  return c;
}

Json Item::to_json() const {
  Json o = Json::object();
  o["id"] = id; o["kind"] = kind; o["abi"] = abi; o["owner"] = owner; o["priority"] = priority; o["state"] = st_name(st);
  o["seq"] = seq; o["epoch"] = epoch; o["claim_seq"] = claim_seq; o["attempts"] = attempts; o["steals"] = steals;
  o["duplicates"] = duplicates; o["lease_losses"] = lease_losses;
  if (!payload.is_null()) o["payload"] = payload;
  if (!hint.is_null()) o["hint"] = hint;
  if (!result.is_null()) o["result"] = result;
  if (!winner.empty()) { o["winner"] = winner; o["winner_epoch"] = winner_epoch; }
  if (!failure.empty()) o["failure"] = failure;
  return o;
}
bool Item::from_json(const Json& j, Item* it) {
  if (!j.is_object() || !j.get("id").is_string()) return false;
  it->id = j.get("id").str(); it->kind = j.get("kind").str(); it->abi = j.get("abi").str(); it->owner = j.get("owner").str();
  it->priority = static_cast<int>(j.get("priority").as_int()); it->st = st_of(j.get("state").str());
  it->seq = j.get("seq").as_int(); it->epoch = j.get("epoch").as_int(); it->claim_seq = j.get("claim_seq").as_int();
  it->attempts = static_cast<int>(j.get("attempts").as_int()); it->steals = static_cast<int>(j.get("steals").as_int());
  it->duplicates = static_cast<int>(j.get("duplicates").as_int()); it->lease_losses = static_cast<int>(j.get("lease_losses").as_int());
  it->payload = j.get("payload"); it->hint = j.get("hint"); it->result = j.get("result");
  it->winner = j.get("winner").str(); it->winner_epoch = j.get("winner_epoch").as_int(); it->failure = j.get("failure").str();
  return true;
}

Json Claim::to_json() const {
  Json o = Json::object();
  o["item"] = id; o["epoch"] = epoch; o["ttl_s"] = ttl_s; o["kind"] = kind; o["abi"] = abi; o["priority"] = priority;
  o["payload"] = payload; o["hint"] = hint;
  if (stolen) { o["stolen"] = true; o["from"] = from; }
  return o;
}
Claim Claim::from_json(const Json& j) {
  Claim c;
  c.id = j.get("item").str(); c.epoch = j.get("epoch").as_int(); c.ttl_s = j.get("ttl_s").as_double(); c.kind = j.get("kind").str();
  c.abi = j.get("abi").str(); c.priority = static_cast<int>(j.get("priority").as_int()); c.payload = j.get("payload"); c.hint = j.get("hint");
  c.stolen = j.get("stolen").as_bool(); c.from = j.get("from").str();
  return c;
}

// ---- Pool ----------------------------------------------------------------------------------------------------------------------------------
Pool::Pool(std::string id, PoolConfig cfg, Clock clock) : id_(std::move(id)), cfg_(cfg), clock_(clock ? std::move(clock) : Clock(mono)) {}

bool Pool::open(const std::string& path, std::string* err) {
  std::lock_guard<std::mutex> l(mu_);
  {
    std::ifstream in(path);
    std::string line;
    while (in && std::getline(in, line)) {
      Json j;
      if (line.empty() || !Json::parse(line, &j, nullptr) || !j.is_object()) continue;   // a torn last line is skipped
      if (j.get("t").str() == "item") {
        Item it;
        if (Item::from_json(j.get("item"), &it)) {
          next_seq_ = std::max(next_seq_, it.seq + 1);
          claim_seq_ = std::max(claim_seq_, it.claim_seq);
          items_[it.id] = it;
        }
      } else if (j.get("t").str() == "ev") {
        long long s = j.get("seq").as_int();
        ev_seq_ = std::max(ev_seq_, s);
        ev_.push_back(j);
        if (ev_.size() > kMaxEvents) ev_.pop_front();
        const std::string e = j.get("ev").str();
        if (e == "pool_claim") n_.claims++;
        else if (e == "pool_steal") { n_.claims++; n_.steals++; }
        else if (e == "pool_requeue") n_.requeued++;
        else if (e == "pool_duplicate") n_.duplicates++;
        else if (e == "pool_stale_begin") n_.stale_begins++;
        else if (e == "pool_late_win") n_.late_wins++;
      }
    }
  }
  double now = clock_();
  for (auto& kv : items_) { kv.second.claim_at = now; kv.second.lease_at = now; }   // timers restart: a restarted authority never expires anything early
  jpath_ = path;
  jfd_ = ::open(path.c_str(), O_WRONLY | O_CREAT | O_APPEND | O_CLOEXEC, 0600);
  if (jfd_ < 0) { if (err) *err = "cannot open pool journal " + path; return false; }
  return true;
}

void Pool::persist(const Item& it) {
  if (jfd_ < 0) return;
  Json j = Json::object();
  j["t"] = "item"; j["item"] = it.to_json();
  std::string s = j.dump() + "\n";
  if (::write(jfd_, s.data(), s.size()) < 0) {}
}

void Pool::emit(const std::string& ev, const Item& it, Json extra) {
  Json j = extra.is_object() ? extra : Json::object();
  j["seq"] = ++ev_seq_; j["ev"] = ev; j["item"] = it.id; j["epoch"] = it.epoch; j["owner"] = it.owner; j["abi"] = it.abi; j["pool"] = id_;
  Json rec = j; rec["t"] = "ev";
  ev_.push_back(j);
  if (ev_.size() > kMaxEvents) ev_.pop_front();
  if (jfd_ >= 0) { std::string s = rec.dump() + "\n"; if (::write(jfd_, s.data(), s.size()) < 0) {} }
  if (sink_) sink_(ev, j);
}

Item* Pool::find(const std::string& id) {
  auto it = items_.find(id);
  return it == items_.end() ? nullptr : &it->second;
}
bool Pool::item(const std::string& id, Item* out) const {
  std::lock_guard<std::mutex> l(mu_);
  auto it = items_.find(id);
  if (it == items_.end()) return false;
  *out = it->second;
  return true;
}
std::vector<Item> Pool::items() const {
  std::lock_guard<std::mutex> l(mu_);
  std::vector<Item> v;
  for (const auto& kv : items_) v.push_back(kv.second);
  std::sort(v.begin(), v.end(), [](const Item& a, const Item& b) { return a.seq < b.seq; });
  return v;
}

bool Pool::add(const std::vector<NewItem>& items, long long* added) {
  std::lock_guard<std::mutex> l(mu_);
  long long n = 0;
  for (const NewItem& ni : items) {
    if (ni.id.empty() || items_.count(ni.id)) continue;   // idempotent: a driver that restarts adds its ready nodes again
    Item it;
    it.id = ni.id; it.kind = ni.kind; it.abi = ni.abi; it.priority = ni.priority; it.payload = ni.payload; it.hint = ni.hint; it.seq = next_seq_++;
    items_[it.id] = it;
    persist(it);
    n++;
  }
  if (added) *added = n;
  return true;
}

void Pool::reap_locked() {
  double now = clock_();
  for (auto& kv : items_) {
    Item& it = kv.second;
    if (it.st != St::Running || now - it.lease_at <= cfg_.lease_ttl) continue;
    std::string was = it.owner;
    it.lease_losses++;
    it.owner.clear();
    n_.requeued++;
    if (it.lease_losses > cfg_.max_lease_losses) { it.st = St::Failed; it.failure = "lease"; it.result = Json(Json::Obj{{"error", Json("lease expired " + std::to_string(it.lease_losses) + " times")}}); }
    else it.st = St::Pending;
    persist(it);
    emit("pool_requeue", it, Json(Json::Obj{{"was", Json(was)}, {"why", Json("lease expired")}}));
  }
}
void Pool::reap() { std::lock_guard<std::mutex> l(mu_); reap_locked(); }

long long Pool::held_locked(const std::string& w, long long* running) const {
  long long h = 0, r = 0;
  for (const auto& kv : items_) {
    const Item& it = kv.second;
    if (it.owner != w) continue;
    if (it.st == St::Claimed) h++;
    else if (it.st == St::Running) { h++; r++; }
  }
  if (running) *running = r;
  return h;
}

void Pool::take_locked(Item& it, const std::string& w, bool steal, const std::string& from) {
  it.epoch++;
  it.owner = w;
  it.st = St::Claimed;
  it.claim_at = clock_();
  it.claim_seq = ++claim_seq_;
  n_.claims++;
  if (steal) { it.steals++; n_.steals++; }
  persist(it);
  Json x = Json::object();
  if (steal) x["from"] = from;
  emit(steal ? "pool_steal" : "pool_claim", it, x);
}

ClaimReply Pool::claim(const ClaimReq& r) {
  std::lock_guard<std::mutex> l(mu_);
  ClaimReply out;
  reap_locked();
  slots_[r.worker] = std::max(1LL, r.slots);
  long long running = 0, held = held_locked(r.worker, &running);
  if (r.has_holding) {
    std::set<std::string> hold(r.holding.begin(), r.holding.end());
    for (auto& kv : items_) {
      Item& it = kv.second;
      if (it.st != St::Claimed || it.owner != r.worker || hold.count(it.id)) continue;
      it.st = St::Pending; it.owner.clear();
      persist(it);
      emit("pool_release", it, Json(Json::Obj{{"why", Json("forgotten by its claimant")}}));
    }
    held = held_locked(r.worker, &running);
  }
  long long room = std::max(1LL, r.slots) + cfg_.overcommit - held;   // the cap is the authority's own count, not the worker's word
  long long grant = std::min(r.want, std::max(0LL, room));
  out.lease_s = cfg_.lease_ttl;
  if (grant <= 0) return out;
  auto push = [&](const Item& it, bool stolen, const std::string& from) {
    Claim c;
    c.id = it.id; c.kind = it.kind; c.abi = it.abi; c.epoch = it.epoch; c.ttl_s = cfg_.claim_ttl; c.priority = it.priority;
    c.payload = it.payload; c.hint = it.hint; c.stolen = stolen; c.from = from;
    out.claims.push_back(c);
  };
  std::vector<Item*> pend;
  for (auto& kv : items_) if (kv.second.st == St::Pending && abi_ok(r.abis, kv.second.abi)) pend.push_back(&kv.second);
  std::stable_sort(pend.begin(), pend.end(), [](const Item* a, const Item* b) { return a->priority != b->priority ? a->priority > b->priority : a->seq < b->seq; });
  for (Item* it : pend) {
    if (static_cast<long long>(out.claims.size()) >= grant) break;
    take_locked(*it, r.worker, false, "");
    push(*it, false, "");
  }
  // Nothing left in the backlog for this worker and it has room: take what others are sitting on.
  long long got = static_cast<long long>(out.claims.size());
  if (got < grant) {
    double now = clock_();
    long long unstarted_mine = held - running + got;
    long long free_slots = std::max(0LL, std::max(1LL, r.slots) - running - unstarted_mine);
    std::map<std::string, long long> run_of, slot_of;
    for (const auto& kv : items_) if (kv.second.st == St::Running) run_of[kv.second.owner]++;
    std::vector<Item*> expired, saturated;
    for (auto& kv : items_) {
      Item& it = kv.second;
      if (it.st != St::Claimed || it.owner == r.worker || !abi_ok(r.abis, it.abi)) continue;
      double age = now - it.claim_at;
      if (age >= cfg_.claim_ttl) expired.push_back(&it);
      else if (cfg_.steal_saturated && age >= cfg_.min_hold) {
        auto s = slots_.find(it.owner);
        if (s != slots_.end() && run_of[it.owner] >= s->second) saturated.push_back(&it);
      }
    }
    std::sort(expired.begin(), expired.end(), [](const Item* a, const Item* b) { return a->claim_at < b->claim_at; });
    std::sort(saturated.begin(), saturated.end(), [](const Item* a, const Item* b) { return a->claim_seq > b->claim_seq; });   // the tail of its queue first
    for (Item* it : expired) {
      if (got >= grant) break;
      std::string from = it->owner;
      take_locked(*it, r.worker, true, from);
      push(*it, true, from);
      got++;
    }
    for (Item* it : saturated) {
      if (got >= grant || free_slots <= 0) break;   // only into real free slots: stealing from a saturated owner must not stack over-commit on the thief
      std::string from = it->owner;
      take_locked(*it, r.worker, true, from);
      push(*it, true, from);
      got++;
      free_slots--;
    }
  }
  return out;
}

Verdict Pool::begin(const std::string& w, const std::string& id, long long epoch) {
  std::lock_guard<std::mutex> l(mu_);
  reap_locked();
  Verdict v;
  Item* it = find(id);
  if (!it) { v.verdict = "unknown"; return v; }
  if (it->st == St::Done) { v.verdict = "done"; return v; }
  if (it->owner == w && it->epoch == epoch && it->st == St::Running) { v.verdict = "ok"; v.lease_s = cfg_.lease_ttl; it->lease_at = clock_(); return v; }   // a repeated begin
  if (it->owner == w && it->epoch == epoch && it->st == St::Claimed) {
    // the compare-and-swap: still mine, still this epoch
    it->st = St::Running;
    it->lease_at = clock_();
    long long b = ++begins_[id][epoch];
    max_begins_ = std::max(max_begins_, b);
    persist(*it);
    emit("pool_begin", *it);
    v.verdict = "ok"; v.lease_s = cfg_.lease_ttl;
    return v;
  }
  n_.stale_begins++;
  emit("pool_stale_begin", *it, Json(Json::Obj{{"by", Json(w)}, {"by_epoch", Json(epoch)}}));
  v.verdict = "stolen";
  return v;
}

Verdict Pool::heartbeat(const std::string& w, const std::string& id, long long epoch) {
  std::lock_guard<std::mutex> l(mu_);
  reap_locked();
  Verdict v;
  Item* it = find(id);
  if (it && it->st == St::Running && it->owner == w && it->epoch == epoch) { it->lease_at = clock_(); v.verdict = "ok"; v.lease_s = cfg_.lease_ttl; return v; }
  v.verdict = "lost";
  return v;
}

Verdict Pool::complete(const std::string& w, const std::string& id, long long epoch, bool ok, bool retry, const Json& result) {
  std::lock_guard<std::mutex> l(mu_);
  reap_locked();
  Verdict v;
  Item* it = find(id);
  if (!it) { v.verdict = "unknown"; return v; }
  if (it->st == St::Done) { it->duplicates++; n_.duplicates++; persist(*it); emit("pool_duplicate", *it, Json(Json::Obj{{"by", Json(w)}, {"by_epoch", Json(epoch)}})); v.verdict = "duplicate"; return v; }
  bool current = it->owner == w && it->epoch == epoch && (it->st == St::Claimed || it->st == St::Running);
  if (ok) {   // first success wins, whichever epoch it ran in: a build is idempotent and its result is the same
    bool late = !current;
    std::string was = it->owner;
    it->st = St::Done; it->winner = w; it->winner_epoch = epoch; it->result = result; it->owner = w; it->failure.clear();
    if (late) { n_.late_wins++; }
    persist(*it);
    emit("pool_done", *it, Json(Json::Obj{{"by", Json(w)}, {"by_epoch", Json(epoch)}, {"late", Json(late)}}));
    if (late) emit("pool_late_win", *it, Json(Json::Obj{{"was", Json(was)}}));
    v.verdict = "accepted";
    return v;
  }
  if (it->st == St::Failed) { v.verdict = "ignored"; return v; }
  if (!current) { v.verdict = "ignored"; return v; }   // a failure of an epoch that was stolen or expired says nothing about the item
  it->attempts++;
  if (retry && it->attempts < cfg_.max_attempts) {
    it->st = St::Pending; it->owner.clear();
    persist(*it);
    emit("pool_requeue", *it, Json(Json::Obj{{"why", Json("retryable failure")}, {"by", Json(w)}}));
    n_.requeued++;
  } else {
    it->st = St::Failed; it->failure = retry ? "attempts" : "build"; it->result = result;
    persist(*it);
    emit("pool_failed", *it, Json(Json::Obj{{"by", Json(w)}, {"failure", Json(it->failure)}}));
  }
  v.verdict = "accepted";
  return v;
}

Verdict Pool::release(const std::string& w, const std::string& id, long long epoch) {
  std::lock_guard<std::mutex> l(mu_);
  Verdict v;
  Item* it = find(id);
  if (it && it->owner == w && it->epoch == epoch && (it->st == St::Claimed || it->st == St::Running)) {
    it->st = St::Pending; it->owner.clear();
    persist(*it);
    emit("pool_release", *it);
    v.verdict = "ok";
  } else v.verdict = "ignored";
  return v;
}

Pool::Counts Pool::counts() const {
  std::lock_guard<std::mutex> l(mu_);
  Counts c = n_;
  for (const auto& kv : items_) {
    switch (kv.second.st) {
      case St::Pending: c.pending++; break;
      case St::Claimed: c.claimed++; break;
      case St::Running: c.running++; break;
      case St::Done: c.done++; break;
      case St::Failed: c.failed++; break;
    }
  }
  return c;
}

bool Pool::all_terminal() const {
  std::lock_guard<std::mutex> l(mu_);
  for (const auto& kv : items_) if (kv.second.st != St::Done && kv.second.st != St::Failed) return false;
  return true;
}

bool Pool::status(Json* out) {
  Counts c;
  { std::lock_guard<std::mutex> l(mu_); reap_locked(); }
  c = counts();
  std::lock_guard<std::mutex> l(mu_);
  Json o = Json::object();
  o["pool"] = id_; o["total"] = static_cast<long long>(items_.size());
  o["depth"] = c.pending; o["claimed"] = c.claimed; o["running"] = c.running; o["done"] = c.done; o["failed"] = c.failed;
  o["stolen"] = c.steals; o["claims"] = c.claims; o["duplicates"] = c.duplicates; o["requeued"] = c.requeued; o["stale_begins"] = c.stale_begins; o["late_wins"] = c.late_wins;
  Json w = Json::object();
  for (const auto& kv : items_) {
    const Item& it = kv.second;
    if (it.owner.empty() || (it.st != St::Claimed && it.st != St::Running)) continue;
    Json& x = w[it.owner];
    x["held"] = x.get("held").as_int() + 1;
    if (it.st == St::Running) x["running"] = x.get("running").as_int() + 1;
  }
  o["workers"] = w;
  o["config"] = cfg_.to_json();
  o["events"] = ev_seq_;
  *out = o;
  return true;
}

bool Pool::events(long long after, Json* out) {
  std::lock_guard<std::mutex> l(mu_);
  Json a = Json::array();
  for (const Json& e : ev_) if (e.get("seq").as_int() > after) a.push(e);
  Json o = Json::object();
  o["events"] = a; o["last"] = ev_seq_;
  *out = o;
  return true;
}

// ---- the registry and its HTTP face -------------------------------------------------------------------------------------------------------
PoolRegistry::~PoolRegistry() = default;

std::shared_ptr<Pool> PoolRegistry::get(const std::string& id, bool create, const PoolConfig& cfg, std::string* err) {
  std::lock_guard<std::mutex> l(mu_);
  auto it = pools_.find(id);
  if (it != pools_.end()) return it->second;
  bool exists = false;
  if (!dir_.empty()) { std::ifstream f(dir_ + "/" + id + ".jsonl"); exists = f.good(); }
  if (!create && !exists) return nullptr;
  auto p = std::make_shared<Pool>(id, cfg, clock_);
  if (!dir_.empty()) {
    ::mkdir(dir_.c_str(), 0700);
    if (!p->open(dir_ + "/" + id + ".jsonl", err)) return nullptr;
  }
  pools_[id] = p;
  return p;
}

namespace {
bool valid_id(const std::string& s) {
  if (s.empty() || s.size() > 96) return false;
  for (char c : s) if (!(isalnum(static_cast<unsigned char>(c)) || c == '.' || c == '_' || c == '-')) return false;
  return true;
}
Json err_json(const std::string& code, const std::string& msg) { return Json(Json::Obj{{"error", Json(code)}, {"message", Json(msg)}}); }
}  // namespace

Json PoolRegistry::handle(const std::string& method, const std::string& rest, const std::string& query, const Json& body, int* status) {
  *status = 200;
  std::string r = rest;
  if (!r.empty() && r[0] == '/') r = r.substr(1);
  if (r.empty()) {
    if (method != "GET") { *status = 405; return err_json("method_not_allowed", "GET lists the pools"); }
    Json a = Json::array();
    std::lock_guard<std::mutex> l(mu_);
    for (const auto& kv : pools_) a.push(kv.first);
    return Json(Json::Obj{{"pools", a}});
  }
  std::string id = r, sub;
  size_t sl = r.find('/');
  if (sl != std::string::npos) { id = r.substr(0, sl); sub = r.substr(sl + 1); }
  if (!valid_id(id)) { *status = 400; return err_json("bad_request", "bad pool id"); }
  if (sub.empty() && method == "POST") {
    std::string e;
    auto p = get(id, true, PoolConfig::from_json(body.get("config")), &e);
    if (!p) { *status = 500; return err_json("internal", e); }
    Json st; p->status(&st);
    return st;
  }
  auto p = get(id, false);
  if (!p) { *status = 404; return err_json("not_found", "no such pool"); }
  if (sub.empty() && method == "GET") { Json st; p->status(&st); return st; }
  Json o = Json::object();
  if (method == "GET" && sub == "events") {
    long long after = 0;
    size_t q = query.find("after=");
    if (q != std::string::npos) after = atoll(query.c_str() + q + 6);
    p->events(after, &o);
    return o;
  }
  if (method == "GET" && sub == "items") {
    std::string want;
    size_t q = query.find("state=");
    if (q != std::string::npos) { want = query.substr(q + 6); want = want.substr(0, want.find('&')); }
    Json a = Json::array();
    for (const Item& it : p->items()) if (want.empty() || want == st_name(it.st)) a.push(it.to_json());
    return Json(Json::Obj{{"items", a}});
  }
  if (method != "POST") { *status = 404; return err_json("not_found", "no such endpoint"); }
  std::string w = body.get("worker").str();
  std::string item = body.get("item").str();
  long long epoch = body.get("epoch").as_int();
  auto verdict = [&](const Verdict& v) {
    Json j = Json::object();
    j["verdict"] = v.verdict;
    if (v.lease_s > 0) j["lease_s"] = v.lease_s;
    return j;
  };
  if (sub == "items") {
    std::vector<NewItem> v;
    for (const Json& j : body.get("items").arr()) {
      NewItem n;
      n.id = j.get("id").str(); n.kind = j.get("kind").str(); n.abi = j.get("abi").str(); n.priority = static_cast<int>(j.get("priority").as_int());
      n.payload = j.get("payload"); n.hint = j.get("hint");
      if (!valid_id(n.id)) { *status = 400; return err_json("bad_request", "bad item id " + n.id); }
      v.push_back(n);
    }
    long long added = 0;
    p->add(v, &added);
    return Json(Json::Obj{{"added", Json(added)}});
  }
  if (sub == "claim") {
    if (w.empty()) { *status = 400; return err_json("bad_request", "worker required"); }
    ClaimReq cr;
    cr.worker = w; cr.slots = body.get("slots").as_int(1); cr.running = body.get("running").as_int(); cr.queued = body.get("queued").as_int(); cr.want = body.get("want").as_int();
    for (const Json& a : body.get("abis").arr()) cr.abis.push_back(a.str());
    if (body.has("holding")) { cr.has_holding = true; for (const Json& a : body.get("holding").arr()) cr.holding.push_back(a.str()); }
    ClaimReply rep = p->claim(cr);
    Json a = Json::array();
    for (const Claim& c : rep.claims) a.push(c.to_json());
    return Json(Json::Obj{{"claims", a}, {"lease_s", Json(rep.lease_s)}});
  }
  if (sub == "begin") return verdict(p->begin(w, item, epoch));
  if (sub == "heartbeat") return verdict(p->heartbeat(w, item, epoch));
  if (sub == "release") return verdict(p->release(w, item, epoch));
  if (sub == "complete") return verdict(p->complete(w, item, epoch, body.get("ok").as_bool(true), body.get("retry").as_bool(false), body.get("result")));
  *status = 404;
  return err_json("not_found", "no such endpoint");
}

// ---- JsonAuthority -----------------------------------------------------------------------------------------------------------------------
bool JsonAuthority::call(const std::string& method, const std::string& sub, const Json& body, Json* out) {
  int st = 0;
  std::string reply;
  std::string path = "/v1/pool/" + id_ + (sub.empty() ? "" : "/" + sub);
  if (!t_(method, path, method == "GET" ? "" : body.dump(), &st, &reply) || st >= 500) return false;
  Json j;
  if (!Json::parse(reply.empty() ? "{}" : reply, &j, nullptr)) return false;
  if (st >= 400) { *out = j; return false; }
  *out = j;
  return true;
}
bool JsonAuthority::open(const PoolConfig& cfg) {
  Json o;
  return call("POST", "", Json(Json::Obj{{"config", cfg.to_json()}}), &o);
}
bool JsonAuthority::add(const std::vector<NewItem>& items, long long* added) {
  Json a = Json::array();
  for (const NewItem& n : items) {
    Json j = Json::object();
    j["id"] = n.id; j["kind"] = n.kind; j["abi"] = n.abi; j["priority"] = n.priority; j["payload"] = n.payload; j["hint"] = n.hint;
    a.push(j);
  }
  Json o;
  if (!call("POST", "items", Json(Json::Obj{{"items", a}}), &o)) return false;
  if (added) *added = o.get("added").as_int();
  return true;
}
ClaimReply JsonAuthority::claim(const ClaimReq& r) {
  ClaimReply out;
  Json b = Json::object(), o;
  b["worker"] = r.worker; b["slots"] = r.slots; b["running"] = r.running; b["queued"] = r.queued; b["want"] = r.want;
  Json abis = Json::array();
  for (const auto& a : r.abis) abis.push(a);
  b["abis"] = abis;
  if (r.has_holding) { Json h = Json::array(); for (const auto& x : r.holding) h.push(x); b["holding"] = h; }
  if (!call("POST", "claim", b, &o)) { out.reachable = false; return out; }
  for (const Json& c : o.get("claims").arr()) out.claims.push_back(Claim::from_json(c));
  out.lease_s = o.get("lease_s").as_double();
  return out;
}
Verdict JsonAuthority::verdict(const std::string& sub, const Json& body) {
  Verdict v;
  Json o;
  if (!call("POST", sub, body, &o)) { v.reachable = false; return v; }
  v.verdict = o.get("verdict").str();
  v.lease_s = o.get("lease_s").as_double();
  return v;
}
Verdict JsonAuthority::begin(const std::string& w, const std::string& id, long long e) { return verdict("begin", Json(Json::Obj{{"worker", Json(w)}, {"item", Json(id)}, {"epoch", Json(e)}})); }
Verdict JsonAuthority::heartbeat(const std::string& w, const std::string& id, long long e) { return verdict("heartbeat", Json(Json::Obj{{"worker", Json(w)}, {"item", Json(id)}, {"epoch", Json(e)}})); }
Verdict JsonAuthority::release(const std::string& w, const std::string& id, long long e) { return verdict("release", Json(Json::Obj{{"worker", Json(w)}, {"item", Json(id)}, {"epoch", Json(e)}})); }
Verdict JsonAuthority::complete(const std::string& w, const std::string& id, long long e, bool ok, bool retry, const Json& result) {
  return verdict("complete", Json(Json::Obj{{"worker", Json(w)}, {"item", Json(id)}, {"epoch", Json(e)}, {"ok", Json(ok)}, {"retry", Json(retry)}, {"result", result}}));
}
bool JsonAuthority::status(Json* out) { return call("GET", "", Json::object(), out); }
bool JsonAuthority::events(long long after, Json* out) {
  int st = 0;
  std::string reply;
  if (!t_("GET", "/v1/pool/" + id_ + "/events?after=" + std::to_string(after), "", &st, &reply) || st != 200) return false;
  return Json::parse(reply, out, nullptr);
}

// ---- Agent -------------------------------------------------------------------------------------------------------------------------------
std::vector<std::string> Agent::step() {
  std::vector<std::string> started;
  double now = clock_();
  // 0. results the authority could not be told of are told again: a finished item must not be lost to a partition
  for (auto it = pending_.begin(); it != pending_.end();) {
    Verdict v = a_->complete(worker_, it->id, it->epoch, it->ok, it->retry, it->result);
    if (!v.reachable) break;
    if (v.verdict == "duplicate" && h_.note) h_.note("duplicate", it->id);
    it = pending_.erase(it);
  }
  // 1. the claims held unstarted are good for their ttl on THIS clock; past it they may be stolen, so they are given up rather than started blind
  for (auto it = queue_.begin(); it != queue_.end();) {
    if (now - it->at > it->c.ttl_s * 1.5) { a_->release(worker_, it->c.id, it->c.epoch); if (h_.note) h_.note("expired", it->c.id); dropped_++; it = queue_.erase(it); }
    else ++it;
  }
  // 2. heartbeats
  for (auto it = running_.begin(); it != running_.end();) {
    if (now - it->second.hb_at < lease_s_ / 3) { ++it; continue; }
    Verdict v = a_->heartbeat(worker_, it->first, it->second.epoch);
    if (!v.reachable) { ++it; continue; }   // the lease is the authority's to expire; the work goes on while it can
    if (v.verdict == "ok") { it->second.hb_at = now; ++it; continue; }
    if (h_.note) h_.note("lost", it->first);
    if (h_.cancel) h_.cancel(it->first, it->second.epoch);
    it = running_.erase(it);
  }
  // 3. top up the claims: slots plus the over-commit, as the authority counts them
  long long held = static_cast<long long>(queue_.size() + running_.size());
  long long want = slots_ + overcommit_ - held;
  if (want > 0) {
    ClaimReq r;
    r.worker = worker_; r.slots = slots_; r.running = static_cast<long long>(running_.size()); r.queued = static_cast<long long>(queue_.size()); r.want = want; r.abis = abis_;
    r.has_holding = true;
    for (const Held& h : queue_) r.holding.push_back(h.c.id);
    for (const auto& kv : running_) r.holding.push_back(kv.first);
    ClaimReply rep = a_->claim(r);
    if (rep.reachable) {
      if (rep.lease_s > 0) lease_s_ = rep.lease_s;
      for (const Claim& c : rep.claims) {
        bool again = false;   // an item this agent still holds, handed to it again at a new epoch: the old claim is void
        for (Held& h : queue_) if (h.c.id == c.id) { h.c = c; h.at = now; again = true; }
        if (!again) queue_.push_back(Held{c, now});
      }
    }
  }
  // 4. verify, then start, while there is a free slot
  while (static_cast<long long>(running_.size()) < slots_ && !queue_.empty()) {
    Held h = queue_.front();
    queue_.pop_front();
    Verdict v = a_->begin(worker_, h.c.id, h.c.epoch);
    if (!v.reachable) { queue_.push_front(h); break; }   // cannot verify: do not start
    if (v.verdict != "ok") { dropped_++; if (h_.note) h_.note("dropped", h.c.id); continue; }   // stolen or done: dropped, silently
    running_[h.c.id] = Run{h.c.epoch, now};
    started.push_back(h.c.id);
    if (h_.start) h_.start(h.c);
  }
  return started;
}

void Agent::finished(const std::string& id, bool ok, bool retry, const Json& result) {
  auto it = running_.find(id);
  if (it == running_.end()) return;   // it was lost and cancelled
  long long epoch = it->second.epoch;
  running_.erase(it);
  Verdict v = a_->complete(worker_, id, epoch, ok, retry, result);
  if (!v.reachable) { pending_.push_back(Done{id, epoch, ok, retry, result}); return; }
  if (v.verdict == "duplicate" && h_.note) h_.note("duplicate", id);
}

void Agent::release_all() {
  for (const Held& h : queue_) a_->release(worker_, h.c.id, h.c.epoch);
  queue_.clear();
}

}  // namespace pool
}  // namespace farmd
