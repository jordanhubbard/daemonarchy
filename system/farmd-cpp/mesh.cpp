// SPDX-License-Identifier: BSD-2-Clause
#include "mesh.hpp"

#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <iterator>
#include <random>
#include <chrono>
#include <cstdio>
#include <fstream>
#include <sstream>

#include "client.hpp"
#include "farm.hpp"
#include "fleet_job.hpp"

namespace farmd {
namespace {
double mono() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
double wall() { return std::chrono::duration<double>(std::chrono::system_clock::now().time_since_epoch()).count(); }
uint64_t fnv1a(const std::string& s) {
  uint64_t h = 1469598103934665603ULL;
  for (unsigned char c : s) { h ^= c; h *= 1099511628211ULL; }
  return h;
}
void mkdirs(const std::string& p) {
  for (size_t i = 1; i <= p.size(); ++i)
    if (i == p.size() || p[i] == '/') mkdir(p.substr(0, i).c_str(), 0755);
}
bool read_file(const std::string& p, std::string* out) {
  std::ifstream f(p, std::ios::binary);
  if (!f) return false;
  std::ostringstream ss;
  ss << f.rdbuf();
  *out = ss.str();
  return true;
}
bool write_atomic(const std::string& p, const std::string& body) {
  std::string tmp = p + ".tmp";
  { std::ofstream f(tmp, std::ios::binary | std::ios::trunc); if (!f) return false; f << body; if (!f) return false; }
  return rename(tmp.c_str(), p.c_str()) == 0;
}
std::vector<std::string> list_json(const std::string& dir) {
  std::vector<std::string> v;
  if (DIR* d = opendir(dir.c_str())) {
    while (auto* e = readdir(d)) {
      std::string n = e->d_name;
      if (n.size() > 5 && n.compare(n.size() - 5, 5, ".json") == 0) v.push_back(dir + "/" + n);
    }
    closedir(d);
  }
  std::sort(v.begin(), v.end());
  return v;
}
bool valid_key(const std::string& k) {
  if (k.empty() || k.size() > 80) return false;
  for (char c : k) if (!(isalnum(static_cast<unsigned char>(c)) || c == '.' || c == '_' || c == '-')) return false;
  return k[0] != '.';
}
long long epoch_of(const Json& r) { return r.get("epoch").as_int(0); }
// A peer's digest entry against our record: a higher epoch, or the same epoch updated later (a replica that missed the final state).
bool digest_newer(const Json& d, const Json& rec) {
  if (d.get("epoch").as_int() != epoch_of(rec)) return d.get("epoch").as_int() > epoch_of(rec);
  return d.get("updated").as_double() > rec.get("updated").as_double();
}
// Which of two records for the same job is newer: higher epoch, then later update.
bool newer(const Json& a, const Json& b) {
  if (epoch_of(a) != epoch_of(b)) return epoch_of(a) > epoch_of(b);
  return a.get("updated").as_double() > b.get("updated").as_double();
}
}  // namespace

// The incarnation is the wall clock in milliseconds, but never at or below the one this node used before: a host that boots with a clock
// behind its last run would otherwise gossip a lower incarnation than its peers hold for it, and they would ignore every word it says.
long long Mesh::next_incarnation() {
  long long inc = static_cast<long long>(wall() * 1000);
  if (o_.state_dir.empty()) return inc;
  std::string path = o_.state_dir + "/mesh/incarnation", s;
  if (read_file(path, &s)) { long long saved = atoll(s.c_str()); if (inc <= saved) inc = saved + 1; }
  write_atomic(path, std::to_string(inc));
  return inc;
}

Mesh::Mesh(MeshOptions o) : o_(std::move(o)) {
  if (!o_.state_dir.empty()) mkdirs(o_.state_dir + "/mesh/jobs");
  Member me;
  me.name = o_.self; me.endpoint = o_.endpoint;
  me.inc = next_incarnation(); me.hb = 0; me.last_change = mono();
  members_[me.name] = me;
  if (!o_.checkpoint_dir.empty()) mkdirs(o_.checkpoint_dir);
  load_ledger();
  if (o_.sink) writer_ = std::thread([this] { writer_loop(); });
}

Mesh::~Mesh() { stop(); }

std::string Mesh::token() const {
  if (o_.token_file.empty()) return "";
  std::string s;
  if (!read_file(o_.token_file, &s)) return "";
  while (!s.empty() && (s.back() == '\n' || s.back() == '\r')) s.pop_back();
  return s;
}

void Mesh::discover_loop() {
  while (!stopping_) {
    std::string err;
    auto found = mdns_browse(o_.mdns_opt, 0.7, &err);
    {
      Lock g(mu_);
      std::string scheme = o_.endpoint.rfind("https://", 0) == 0 ? "https://" : "http://";
      for (const auto& f : found) {
        if (f.address.empty() || f.port <= 0 || f.instance == o_.self) continue;
        std::string ep = scheme + f.address + ":" + std::to_string(f.port);
        if (ep == o_.endpoint) continue;
        if (discovered_.insert(ep).second) { ++discovered_total_; log_event("mesh.discovered", Json(Json::Obj{{"endpoint", Json(ep)}, {"instance", Json(f.instance)}})); }
      }
    }
    double end = mono() + o_.mdns_interval;
    while (!stopping_ && mono() < end) std::this_thread::sleep_for(std::chrono::milliseconds(50));
  }
}

void Mesh::start() {
  if (loop_.joinable()) return;
  if (o_.mdns && !disc_.joinable()) disc_ = std::thread([this] { discover_loop(); });
  // The heartbeat is its own thread: whatever a gossip call, a DNS lookup or a slow disk does, this node keeps saying it is alive.
  hbloop_ = std::thread([this] {
    while (!stopping_) {
      if (!paused_) { Lock g(mu_); members_[o_.self].hb++; members_[o_.self].last_change = mono(); }
      double end = mono() + o_.interval;
      while (!stopping_ && mono() < end) std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
  });
  loop_ = std::thread([this] {
    while (!stopping_) {
      tick();
      double end = mono() + o_.interval;
      while (!stopping_ && mono() < end) std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
  });
}

void Mesh::stop() {
  stopping_ = true;
  if (disc_.joinable() && std::this_thread::get_id() != disc_.get_id()) disc_.join();
  if (writer_.joinable()) {
    flush_checkpoints(3);                       // best effort: the last records of this node's jobs reach the store before it goes
    { std::lock_guard<std::mutex> g(wmu_); wstop_ = true; }
    wcv_.notify_all();
    writer_.join();
  }
  if (loop_.joinable() && std::this_thread::get_id() != loop_.get_id()) loop_.join();
  if (hbloop_.joinable() && std::this_thread::get_id() != hbloop_.get_id()) hbloop_.join();
  {   // gossip calls still in flight (each is bounded by probe_timeout)
    std::unique_lock<std::mutex> g(imu_);
    icv_.wait_for(g, std::chrono::seconds(o_.probe_timeout + 5), [this] { return inflight_n_ == 0; });
  }
  std::map<std::string, std::thread> t;
  { Lock g(mu_); t.swap(sup_); }
  for (auto& kv : t) if (kv.second.joinable()) kv.second.join();
}

// ---------------------------------------------------------------- membership

Json Mesh::member_json(const Member& m) const {
  Json j(Json::Obj{{"name", Json(m.name)}, {"endpoint", Json(m.endpoint)}, {"inc", Json(m.inc)}, {"hb", Json(m.hb)}});
  if (!o_.src_dir.empty() || m.src_n) j["src"] = Json(Json::Obj{{"gen", Json(m.src_gen)}, {"n", Json(m.src_n)}});
  return j;
}

// What a peer is told about a member: its record and how long ago this node last heard it advance, so that a node that learns of a member only by
// hearsay does not take it for alive just because the news is new.
Json Mesh::gossip_json(const Member& m) const {
  Json j = member_json(m);
  j["age"] = m.name == o_.self ? 0.0 : std::max(0.0, mono() - m.last_change);
  return j;
}

std::string Mesh::state_locked(const Member& m, double t) const {
  if (m.name == o_.self) return "alive";
  double age = t - m.last_change;
  return age < o_.suspect_after ? "alive" : age < o_.dead_after ? "suspect" : "dead";
}

std::string Mesh::state_of_locked(const std::string& name) {
  auto it = members_.find(name);
  if (it == members_.end()) return "unknown";
  return state_locked(it->second, mono());
}

std::string Mesh::state_of(const std::string& name) { Lock g(mu_); return state_of_locked(name); }

void Mesh::merge_members_locked(const Json& list, const std::string& from) {
  double t = mono();
  for (const auto& e : list.arr()) {
    std::string name = e.get("name").str();
    if (name.empty()) continue;
    long long inc = e.get("inc").as_int(), hb = e.get("hb").as_int();
    const double heard = t - std::max(0.0, e.get("age").as_double(0));   // when the sender last heard it advance
    if (name == o_.self) {
      // A peer holds a newer (or equal, further on) word about us than we do: we restarted behind it, or its clock ran ahead. Outbid it, so
      // that what we say is not ignored (the incarnation is how a returning node supersedes its old self).
      Member& me = members_[o_.self];
      if (inc > me.inc) { me.inc = inc + 1; ++refuted_; log_event("mesh.refuted", Json(Json::Obj{{"seen", Json(inc)}, {"inc", Json(me.inc)}})); }
      else if (inc == me.inc && hb > me.hb) me.hb = hb + 1;
      continue;
    }
    auto tb = tomb_.find(name);
    bool lagging = false;
    if (tb != tomb_.end()) {
      if (inc < tb->second.first || (inc == tb->second.first && hb <= tb->second.second)) continue;   // news of a peer we gave up on, not a return
      lagging = inc == tb->second.first;   // the same incarnation, a few beats further than we had: a peer's older news, not a return (that has a new incarnation)
      tomb_.erase(tb);
    }
    auto it = members_.find(name);
    if (it == members_.end()) {
      Member m; m.name = name; m.endpoint = e.get("endpoint").str(); m.inc = inc; m.hb = hb; m.last_change = lagging ? std::min(heard, t - o_.dead_after) : heard;
      m.src_gen = e.get("src").get("gen").as_int(); m.src_n = e.get("src").get("n").as_int();
      members_[name] = m;
    } else if (inc > it->second.inc) {
      it->second.inc = inc; it->second.hb = hb; it->second.last_change = heard;
      it->second.src_gen = e.get("src").get("gen").as_int(); it->second.src_n = e.get("src").get("n").as_int();
      if (!e.get("endpoint").str().empty()) it->second.endpoint = e.get("endpoint").str();
    } else if (inc == it->second.inc && hb > it->second.hb) {
      it->second.hb = hb; it->second.last_change = heard;
      it->second.src_gen = e.get("src").get("gen").as_int(); it->second.src_n = e.get("src").get("n").as_int();
      if (!e.get("endpoint").str().empty()) it->second.endpoint = e.get("endpoint").str();
    }
  }
  auto f = members_.find(from);
  if (f != members_.end() && from != o_.self) f->second.last_change = t;   // we heard from it directly just now
}

Json Mesh::digest_locked() {
  Json d = Json::array();
  for (const auto& kv : jobs_) {
    const Json& r = kv.second;
    Json e = Json::object();
    e["key"] = r.get("key"); e["epoch"] = r.get("epoch"); e["updated"] = r.get("updated"); e["owner"] = r.get("owner"); e["state"] = r.get("state"); e["replicas"] = r.get("replicas");
    d.push(e);
  }
  return d;
}

Json Mesh::members() {
  Lock g(mu_);
  double t = mono();
  Json arr = Json::array();
  for (const auto& kv : members_) {
    Json m = member_json(kv.second);
    m["state"] = state_locked(kv.second, t);
    m["age"] = kv.first == o_.self ? 0.0 : t - kv.second.last_change;
    arr.push(m);
  }
  return Json(Json::Obj{{"self", Json(o_.self)}, {"members", arr}});
}

Json Mesh::gossip(const Json& in) {
  std::vector<std::pair<std::string, std::string>> pulls;   // key, endpoint to pull it from
  Json reply = Json::object();
  {
    Lock g(mu_);
    std::string from = in.get("from").get("name").str();
    Json list = in.get("members");
    if (in.get("from").is_object()) { Json l = Json::array(); l.push(in.get("from")); for (const auto& m : list.arr()) l.push(m); list = l; }
    merge_members_locked(list, from);
    std::string ep = in.get("from").get("endpoint").str();
    for (const auto& d : in.get("jobs").arr()) {
      std::string key = d.get("key").str();
      auto it = jobs_.find(key);
      bool im_replica = false;
      for (const auto& r : d.get("replicas").arr()) im_replica = im_replica || r.str() == o_.self;
      if ((it == jobs_.end() && im_replica) || (it != jobs_.end() && digest_newer(d, it->second))) pulls.push_back({key, ep});
    }
    reply["from"] = gossip_json(members_[o_.self]);
    Json ms = Json::array();
    for (const auto& kv : members_) ms.push(gossip_json(kv.second));
    reply["members"] = ms;
    reply["jobs"] = digest_locked();
  }
  for (const auto& p : pulls) if (!p.second.empty()) pull_job(p.second, p.first);
  return reply;
}

void Mesh::gossip_one(const std::string& name, const std::string& endpoint) {
  if (paused_) return;
  Json body = Json::object();
  {
    Lock g(mu_);
    body["from"] = gossip_json(members_[o_.self]);
    Json ms = Json::array();
    for (const auto& kv : members_) ms.push(gossip_json(kv.second));
    body["members"] = ms;
    body["jobs"] = digest_locked();
  }
  FarmClient c(endpoint, token(), o_.probe_timeout);
  Reply r = c.call("POST", "/v1/mesh/gossip", body.dump());
  ++gossip_rounds_;
  if (!r.ok()) { ++gossip_failures_; return; }
  std::vector<std::pair<std::string, std::string>> pulls;
  {
    Lock g(mu_);
    std::string from = r.body.get("from").get("name").str();
    Json list = Json::array();
    list.push(r.body.get("from"));
    for (const auto& m : r.body.get("members").arr()) list.push(m);
    merge_members_locked(list, from);
    for (const auto& d : r.body.get("jobs").arr()) {
      std::string key = d.get("key").str();
      auto it = jobs_.find(key);
      bool im_replica = false;
      for (const auto& rr : d.get("replicas").arr()) im_replica = im_replica || rr.str() == o_.self;
      if ((it == jobs_.end() && im_replica) || (it != jobs_.end() && digest_newer(d, it->second))) pulls.push_back({key, endpoint});
    }
  }
  for (const auto& p : pulls) pull_job(p.second, p.first);
  (void)name;
}

void Mesh::pull_job(const std::string& endpoint, const std::string& key) {
  FarmClient c(endpoint, token(), o_.probe_timeout);
  Reply r = c.call("GET", "/v1/mesh/jobs/" + key + "?local=1");
  if (r.ok() && r.body.get("record").is_object()) replicate(r.body.get("record"));
}

void Mesh::launch_gossip(const std::string& name, const std::string& endpoint) {
  {
    std::lock_guard<std::mutex> g(imu_);
    if (stopping_ || !inflight_.insert(endpoint).second) return;   // one call per peer at a time: a stuck one is not piled onto
    ++inflight_n_;
  }
  std::thread([this, name, endpoint] {
    gossip_one(name, endpoint);
    std::lock_guard<std::mutex> g(imu_);
    inflight_.erase(endpoint);
    --inflight_n_;
    icv_.notify_all();
  }).detach();
}

void Mesh::tick() {
  if (paused_) return;
  std::vector<std::pair<std::string, std::string>> targets;
  std::set<std::string> owners;                 // endpoints of the owners of jobs this node holds but does not own
  {
    Lock g(mu_);
    ++ticks_;
    double t = mono();
    std::set<std::string> known;
    for (auto it = members_.begin(); it != members_.end();) {
      Member& m = it->second;
      if (it->first != o_.self && o_.forget_after > 0 && state_locked(m, t) == "dead" && t - m.last_change > o_.forget_after &&
          std::find(o_.seeds.begin(), o_.seeds.end(), m.endpoint) == o_.seeds.end()) {
        log_event("mesh.forgotten", Json(Json::Obj{{"member", Json(m.name)}}));
        tomb_[m.name] = {m.inc, m.hb}; ++forgotten_;
        it = members_.erase(it);
        continue;
      }
      known.insert(m.endpoint);
      if (it->first != o_.self && !m.endpoint.empty()) {
        // a peer that looks dead is still probed, every dead_probe seconds: whatever answers is alive again from that moment
        if (state_locked(m, t) != "dead") targets.push_back({it->first, m.endpoint});
        else if (t >= m.next_probe) { m.next_probe = t + std::max(o_.interval, o_.dead_probe); targets.push_back({it->first, m.endpoint}); }
      }
      ++it;
    }
    for (const auto& s : o_.seeds) if (!known.count(s) && s != o_.endpoint) targets.push_back({"", s});
    for (const auto& s : discovered_) if (!known.count(s) && s != o_.endpoint) targets.push_back({"", s});
    for (const auto& kv : jobs_) {
      if (terminal(kv.second.get("state").str()) || kv.second.get("owner").str() == o_.self) continue;
      auto m = members_.find(kv.second.get("owner").str());
      if (m != members_.end() && !m->second.endpoint.empty()) owners.insert(m->second.endpoint);
    }
  }
  for (const auto& t : targets) launch_gossip(t.first, t.second);
  if (!owners.empty()) {
    // A job's owner that looks dead is judged only after the call to it has ended: a node that just came back (or whose partition healed) has then
    // answered before takeover_check decides to take its job. Nothing else waits: a slow or wedged peer delays neither the heartbeat nor the gossip
    // to the others.
    std::unique_lock<std::mutex> g(imu_);
    icv_.wait_for(g, std::chrono::duration<double>(o_.probe_timeout + 0.5), [&] {
      for (const auto& ep : owners) if (inflight_.count(ep)) return false;
      return true;
    });
  }
  scan_src();
  refresh_holdings();
  takeover_check();
}

// ---------------------------------------------------------------- source shard holders

static bool is_sha256(const std::string& s) {
  if (s.size() != 64) return false;
  for (char c : s) if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) return false;
  return true;
}

// The shard cache is a flat directory of files named by their digest. Rescanned when the directory changes (its mtime), not every round.
void Mesh::scan_src() {
  if (o_.src_dir.empty()) return;
  struct stat st;
  if (::stat(o_.src_dir.c_str(), &st) != 0) return;
  long long stamp = (long long)st.st_mtime * 1000000000LL + (long long)st.st_mtim.tv_nsec;
  { Lock g(mu_); if (stamp == src_dir_stamp_) return; }
  std::set<std::string> now;
  if (DIR* d = ::opendir(o_.src_dir.c_str())) {
    while (dirent* e = ::readdir(d)) if (is_sha256(e->d_name)) now.insert(e->d_name);
    ::closedir(d);
  }
  Lock g(mu_);
  src_dir_stamp_ = stamp;
  if (now != src_local_) {
    SrcChange ch;
    std::set_difference(now.begin(), now.end(), src_local_.begin(), src_local_.end(), std::back_inserter(ch.add));
    std::set_difference(src_local_.begin(), src_local_.end(), now.begin(), now.end(), std::back_inserter(ch.del));
    src_local_ = std::move(now);
    ch.gen = ++src_gen_;
    src_log_.push_back(std::move(ch));
    while (src_log_.size() > 256) src_log_.pop_front();
  }
  members_[o_.self].src_gen = src_gen_;
  members_[o_.self].src_n = (long long)src_local_.size();
}

// Pulls the digest list of every live member whose announced generation differs from the one held, at most once every few seconds per member.
void Mesh::refresh_holdings() {
  std::vector<std::pair<std::string, std::string>> todo;
  {
    Lock g(mu_);
    double t = mono();
    for (auto& kv : members_) {
      if (kv.first == o_.self || kv.second.endpoint.empty() || state_locked(kv.second, t) != "alive") continue;
      Holding& h = holdings_[kv.first];
      if (kv.second.src_n == 0) { h.gen = kv.second.src_gen; h.shards.clear(); continue; }
      if (h.gen != kv.second.src_gen && t - h.tried > 3) { h.tried = t; todo.push_back({kv.first, kv.second.endpoint}); }
    }
  }
  for (const auto& w : todo) {
    FarmClient c(w.second, token(), o_.probe_timeout + 4);
    long long have_gen = -1;
    std::string have_inst;
    { Lock g(mu_); auto it = holdings_.find(w.first); if (it != holdings_.end() && !it->second.inst.empty()) { have_gen = it->second.gen; have_inst = it->second.inst; } }
    Reply r = c.call("GET", have_gen >= 0 ? "/v1/src/index?since=" + std::to_string(have_gen) + "&inst=" + have_inst + "&packed=1" : "/v1/src/index?packed=1", "");
    if (!r.ok()) continue;
    ++src_index_pulls_;
    src_index_bytes_ += static_cast<long long>(r.body.dump().size());
    Lock g(mu_);
    Holding& cur = holdings_[w.first];
    Holding h;
    h.gen = r.body.get("gen").as_int();
    h.inst = r.body.get("inst").str();
    h.tried = cur.tried;
    if (r.body.get("delta").as_bool(false) && !have_inst.empty() && cur.inst == have_inst && cur.gen == have_gen) {   // only against the list it was made from
      ++src_index_deltas_;
      h.shards = cur.shards;
      for (const auto& e : r.body.get("del").arr()) h.shards.erase(e.str());
      for (const auto& e : r.body.get("add").arr()) if (is_sha256(e.str())) h.shards.insert(e.str());
    } else {
      for (const auto& e : r.body.get("shards").arr()) if (is_sha256(e.str())) h.shards.insert(e.str());
      const std::string& pk = r.body.get("packed").str();
      for (size_t i = 0; i + 64 <= pk.size(); i += 64) if (is_sha256(pk.substr(i, 64))) h.shards.insert(pk.substr(i, 64));
    }
    cur = std::move(h);
  }
}

Json Mesh::src_index(long long since, const std::string& inst, bool packed) {
  Lock g(mu_);
  if (src_inst_.empty()) { std::random_device rd; char b[32]; snprintf(b, sizeof b, "%08x%08x", rd(), rd()); src_inst_ = b; }
  if (since >= 0 && inst == src_inst_ && since <= src_gen_) {
    Json o = Json::object();
    o["gen"] = src_gen_; o["inst"] = src_inst_;
    if (since == src_gen_) { o["delta"] = true; o["add"] = Json::array(); o["del"] = Json::array(); return o; }
    if (!src_log_.empty() && src_log_.front().gen <= since + 1) {   // the log reaches back to the first change after `since`: replay it
      std::set<std::string> add, del;
      for (const auto& ch : src_log_) {
        if (ch.gen <= since) continue;
        for (const auto& x : ch.add) { add.insert(x); del.erase(x); }
        for (const auto& x : ch.del) { del.insert(x); add.erase(x); }
      }
      Json a = Json::array(), d = Json::array();
      for (const auto& x : add) a.push(Json(x));
      for (const auto& x : del) d.push(Json(x));
      o["delta"] = true; o["add"] = a; o["del"] = d;
      return o;
    }
  }
  if (packed) {   // 64 bytes a shard instead of 68, and one value for the JSON parser instead of thousands
    std::string all;
    all.reserve(src_local_.size() * 64);
    for (const auto& s : src_local_) all += s;
    return Json(Json::Obj{{"gen", Json(src_gen_)}, {"inst", Json(src_inst_)}, {"packed", Json(all)}});
  }
  Json a = Json::array();
  for (const auto& s : src_local_) a.push(Json(s));
  return Json(Json::Obj{{"gen", Json(src_gen_)}, {"inst", Json(src_inst_)}, {"shards", a}});
}

Json Mesh::src_holders(const Json& body) {
  Lock g(mu_);
  double t = mono();
  Json out = Json::object();
  for (const auto& e : body.get("sha").arr()) {
    const std::string sha = e.str();
    Json who = Json::array();
    for (const auto& kv : members_) {
      if (kv.first == o_.self || kv.second.endpoint.empty() || state_locked(kv.second, t) != "alive") continue;
      auto h = holdings_.find(kv.first);
      if (h != holdings_.end() && h->second.shards.count(sha)) who.push(Json(kv.second.endpoint));
    }
    if (!who.arr().empty()) out[sha] = who;
  }
  return Json(Json::Obj{{"holders", out}});
}

std::string Mesh::src_path(const std::string& sha) {
  if (o_.src_dir.empty() || !is_sha256(sha)) return "";
  std::string p = o_.src_dir + "/" + sha;
  struct stat st;
  if (::stat(p.c_str(), &st) != 0 || !S_ISREG(st.st_mode)) return "";
  ++src_served_; src_served_bytes_ += (long long)st.st_size;
  return p;
}

// ---------------------------------------------------------------- the ledger

std::vector<std::string> Mesh::pick_replicas_locked(const std::string& key, const std::string& exclude) {
  std::vector<std::pair<uint64_t, std::string>> c;
  for (const auto& kv : members_)
    if (kv.first != o_.self && kv.first != exclude && state_locked(kv.second, mono()) == "alive") c.push_back({fnv1a(key + "/" + kv.first), kv.first});
  std::sort(c.begin(), c.end());
  std::vector<std::string> out;
  for (const auto& p : c) { if (static_cast<int>(out.size()) >= o_.replicas) break; out.push_back(p.second); }
  return out;
}

void Mesh::persist_locked(const Json& rec) {
  std::string key = rec.get("key").str();
  if (!valid_key(key)) return;
  std::string body = rec.dump();
  if (!o_.state_dir.empty()) write_atomic(o_.state_dir + "/mesh/jobs/" + key + ".json", body);
  if (!o_.checkpoint_dir.empty()) write_atomic(o_.checkpoint_dir + "/" + key + ".json", body);
  if (o_.sink && rec.get("owner").str() == o_.self) {   // only the owner writes: a replica's older copy must not overwrite the owner's newer state
    { std::lock_guard<std::mutex> g(wmu_); wq_[key] = {epoch_of(rec), body}; }   // a newer record replaces one still waiting
    wcv_.notify_all();
  }
}

void Mesh::writer_loop() {
  std::unique_lock<std::mutex> lk(wmu_);
  while (true) {
    wcv_.wait(lk, [&] { return wstop_ || !wq_.empty(); });
    if (wq_.empty()) { if (wstop_) return; continue; }
    auto batch = std::move(wq_);
    wq_.clear();
    wbusy_ = true;
    lk.unlock();
    std::map<std::string, std::pair<long long, std::string>> failed;
    for (const auto& kv : batch) {
      std::string err;
      if (o_.sink->put(kv.first, kv.second.first, kv.second.second, &err)) { ++ckpt_ok_; ckpt_bytes_ += static_cast<long long>(kv.second.second.size()); ckpt_last_ok_ = wall(); continue; }
      ++ckpt_fail_;
      {
        fprintf(stderr, "farmd mesh: checkpoint of %s failed: %s\n", kv.first.c_str(), err.c_str());
        failed[kv.first] = kv.second;
      }
    }
    lk.lock();
    wbusy_ = false;
    for (auto& kv : failed) {
      auto it = wq_.find(kv.first);
      if (it == wq_.end()) wq_[kv.first] = kv.second;   // not superseded meanwhile: try again
    }
    if (!failed.empty() && !wstop_) wcv_.wait_for(lk, std::chrono::seconds(1), [&] { return wstop_; });   // back off while the store is down
    else if (!failed.empty() && wstop_) { wq_.clear(); return; }
  }
}

bool Mesh::flush_checkpoints(double seconds) {
  if (!o_.sink) return true;
  double end = mono() + seconds;
  while (mono() < end) {
    { std::lock_guard<std::mutex> g(wmu_); if (wq_.empty() && !wbusy_) return true; }
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
  }
  std::lock_guard<std::mutex> g(wmu_);
  return wq_.empty() && !wbusy_;
}

void Mesh::load_ledger() {
  auto load = [&](const std::string& dir) {
    for (const auto& f : list_json(dir)) {
      std::string text;
      Json rec;
      std::string err;
      if (!read_file(f, &text) || !Json::parse(text, &rec, &err) || !valid_key(rec.get("key").str())) continue;
      auto it = jobs_.find(rec.get("key").str());
      if (it == jobs_.end() || newer(rec, it->second)) jobs_[rec.get("key").str()] = rec;
    }
  };
  if (!o_.state_dir.empty()) load(o_.state_dir + "/mesh/jobs");
  if (!o_.checkpoint_dir.empty()) load(o_.checkpoint_dir);
  if (o_.sink) {
    std::vector<std::string> bodies;
    std::string err;
    if (!o_.sink->load(&bodies, &err)) fprintf(stderr, "farmd mesh: reading the checkpoint store failed: %s\n", err.c_str());
    for (const auto& text : bodies) {
      Json rec;
      std::string perr;
      if (!Json::parse(text, &rec, &perr) || !valid_key(rec.get("key").str())) continue;
      auto it = jobs_.find(rec.get("key").str());
      if (it == jobs_.end() || newer(rec, it->second)) jobs_[rec.get("key").str()] = rec;
    }
  }
  for (const auto& kv : jobs_)
    if (kv.second.get("owner").str() == o_.self && !terminal(kv.second.get("state").str())) resume_.insert(kv.first);
}

int Mesh::replicate_out(const Json& rec) {
  if (paused_) return 0;
  std::vector<std::string> targets;
  {
    Lock g(mu_);
    for (const auto& r : rec.get("replicas").arr()) {
      auto it = members_.find(r.str());
      if (it != members_.end() && r.str() != o_.self && state_locked(it->second, mono()) != "dead") targets.push_back(it->second.endpoint);
    }
  }
  int acks = 0;
  std::vector<std::thread> ts;
  std::mutex m;
  for (const auto& ep : targets)
    ts.emplace_back([&, ep] {
      FarmClient c(ep, token(), o_.probe_timeout);
      Reply r = c.call("POST", "/v1/mesh/replicate", Json(Json::Obj{{"record", rec}}).dump());
      if (r.ok() && r.body.get("ok").as_bool()) { std::lock_guard<std::mutex> g(m); ++acks; ++repl_acks_; }
      else if (!r.ok()) ++repl_failures_;
      else if (r.ok() && r.body.get("stale").as_bool()) {          // a peer already has a higher epoch: this node is no longer the owner
        if (r.body.get("record").is_object()) replicate(r.body.get("record"));
      }
    });
  for (auto& t : ts) t.join();
  return acks;
}

Json Mesh::replicate(const Json& rec) {
  std::string key = rec.get("key").str();
  if (!valid_key(key)) throw ApiError{400, "bad_request", "bad job key"};
  Lock g(mu_);
  auto it = jobs_.find(key);
  if (it != jobs_.end()) {
    const Json& local = it->second;
    long long le = epoch_of(local), re = epoch_of(rec);
    bool local_wins = le > re;
    if (le == re && local.get("owner").str() != rec.get("owner").str()) local_wins = local.get("owner").str() < rec.get("owner").str();   // lower name wins a tie
    else if (le == re && local.get("updated").as_double() > rec.get("updated").as_double()) local_wins = true;
    if (local_wins) {
      Json o = Json::object();
      o["ok"] = false; o["stale"] = true; o["epoch"] = local.get("epoch"); o["owner"] = local.get("owner"); o["record"] = local;
      return o;
    }
  }
  jobs_[key] = rec;
  persist_locked(rec);
  Json o = Json::object();
  o["ok"] = true; o["epoch"] = rec.get("epoch");
  return o;
}

Json Mesh::submit(const Json& body) {
  Json spec = body.get("spec");
  if (!spec.is_object() || spec.get("kind").str().empty()) throw ApiError{400, "bad_request", "spec.kind is required"};
  std::string key = body.get("key").str();
  Json rec;
  {
    Lock g(mu_);
    if (key.empty()) {
      static std::atomic<unsigned> seq{0};
      char b[64];
      snprintf(b, sizeof b, "j%lld-%x", static_cast<long long>(wall() * 1000), ++seq);
      key = b;
    }
    if (!valid_key(key)) throw ApiError{400, "bad_request", "bad job key"};
    auto ex = jobs_.find(key);
    if (ex != jobs_.end()) return ex->second;      // the same key is the same job: a retried submit does not run it twice
    rec = Json::object();
    rec["key"] = key; rec["spec"] = spec;
    rec["retries"] = body.has("retries") ? body.get("retries") : Json(2);
    rec["unreachable_after"] = body.has("unreachable_after") ? body.get("unreachable_after") : Json(30.0);
    rec["arch"] = body.get("arch").str();
    rec["owner"] = o_.self; rec["epoch"] = 1;
    Json reps = Json::array();
    for (const auto& r : pick_replicas_locked(key, o_.self)) reps.push(r);
    rec["replicas"] = reps;
    rec["state"] = "running"; rec["attempts"] = Json::array();
    rec["created"] = wall(); rec["updated"] = wall();
    jobs_[key] = rec;
    persist_locked(rec);
    spawn_supervisor_locked(key);
  }
  replicate_out(rec);
  return rec;
}

Json Mesh::job(const std::string& key) {
  Lock g(mu_);
  auto it = jobs_.find(key);
  if (it == jobs_.end()) throw ApiError{404, "not_found", "no such job"};
  Json o = Json::object();
  o["record"] = it->second;
  o["held_as"] = it->second.get("owner").str() == o_.self ? "owner" : "replica";
  return o;
}

Json Mesh::jobs(bool local_only) {
  std::map<std::string, Json> merged;
  std::vector<std::string> peers;
  {
    Lock g(mu_);
    for (const auto& kv : jobs_) merged[kv.first] = kv.second;
    if (!local_only)
      for (const auto& kv : members_)
        if (kv.first != o_.self && state_locked(kv.second, mono()) != "dead") peers.push_back(kv.second.endpoint);
  }
  for (const auto& ep : peers) {
    FarmClient c(ep, token(), o_.probe_timeout);
    Reply r = c.call("GET", "/v1/mesh/jobs?local=1");
    if (!r.ok()) continue;
    for (const auto& rec : r.body.get("jobs").arr()) {
      std::string key = rec.get("key").str();
      auto it = merged.find(key);
      if (it == merged.end() || newer(rec, it->second)) merged[key] = rec;
    }
  }
  Json arr = Json::array();
  for (const auto& kv : merged) arr.push(kv.second);
  return Json(Json::Obj{{"jobs", arr}, {"complete", Json(!local_only)}});
}

// ---------------------------------------------------------------- owning a job

bool Mesh::owns(const std::string& key) {
  Lock g(mu_);
  if (stopping_) return false;
  auto it = jobs_.find(key);
  return it != jobs_.end() && it->second.get("owner").str() == o_.self && !terminal(it->second.get("state").str());
}

void Mesh::spawn_supervisor_locked(const std::string& key) {
  auto it = sup_.find(key);
  if (it != sup_.end()) {
    if (active_.count(key)) return;
    if (it->second.joinable()) it->second.join();   // an earlier supervisor of this job has finished
    sup_.erase(it);
  }
  active_.insert(key);
  sup_[key] = std::thread([this, key] {
    supervise(key);
    Lock g(mu_);
    active_.erase(key);
  });
}

void Mesh::refresh_fleet(Fleet* f) {
  std::vector<WorkerEntry> w;
  Lock g(mu_);
  double t = mono();
  for (const auto& kv : members_) {
    if (state_locked(kv.second, t) == "dead" || kv.second.endpoint.empty()) continue;
    WorkerEntry e;
    e.name = kv.first; e.endpoint = kv.second.endpoint; e.token_file = o_.token_file;
    w.push_back(e);
  }
  f->set_workers(std::move(w));
}

void Mesh::record_attempt(const std::string& key, const Json& attempt) {
  Json rec;
  {
    Lock g(mu_);
    auto it = jobs_.find(key);
    if (it == jobs_.end() || it->second.get("owner").str() != o_.self) return;
    Json arr = Json::array();
    bool found = false;
    for (const auto& a : it->second.get("attempts").arr()) {
      if (a.get("n").as_int() == attempt.get("n").as_int()) { arr.push(attempt); found = true; } else arr.push(a);
    }
    if (!found) arr.push(attempt);
    it->second["attempts"] = arr;
    it->second["updated"] = wall();
    persist_locked(it->second);
    rec = it->second;
  }
  replicate_out(rec);
}

void Mesh::supervise(const std::string& key) {
  Json rec;
  {
    Lock g(mu_);
    auto it = jobs_.find(key);
    if (it == jobs_.end()) return;
    rec = it->second;
  }
  RetryOptions o;
  o.retries = static_cast<int>(rec.get("retries").as_int(2));
  o.unreachable_after = rec.get("unreachable_after").as_double(30);
  o.poll = std::max(0.1, std::min(1.0, o_.interval));
  o.min_interval = 0.1;
  // A new owner re-attaches to the attempt the old one placed instead of submitting it again.
  const auto& atts = rec.get("attempts").arr();
  if (!atts.empty()) {
    const Json& last = atts.back();
    if (last.get("state").str().empty() || last.get("state").str() == "running") {
      o.resume_n = static_cast<int>(last.get("n").as_int());
      o.resume_worker = last.get("worker").str(); o.resume_id = last.get("id").str();
    } else {
      o.resume_n = static_cast<int>(last.get("n").as_int()) + 1;
    }
  }
  o.on_attempt = [this, key](const Attempt& a) {
    Json j = Json::object();
    j["n"] = a.n; j["worker"] = a.worker; j["id"] = a.id; j["cause"] = a.cause; j["state"] = a.state;
    record_attempt(key, j);
  };
  o.still_owner = [this, key] { return owns(key); };
  PlaceOptions place;
  place.arch = rec.get("arch").str();
  place.min_disk_free = 0;
  Fleet fleet;
  refresh_fleet(&fleet);
  JobResult r = run_job_with_retries(fleet, place, rec.get("spec"), key, o, [&](const std::string& e) {
    if (e.rfind("waiting", 0) == 0 || e.find("lost the job") != std::string::npos) refresh_fleet(&fleet);
    log_event("mesh.job", Json(Json::Obj{{"job", Json(key)}, {"event", Json(e)}}));
  });
  if (r.state == "superseded") return;            // another node owns it now, or the mesh is stopping
  Json out;
  {
    Lock g(mu_);
    auto it = jobs_.find(key);
    if (it == jobs_.end() || it->second.get("owner").str() != o_.self || terminal(it->second.get("state").str())) return;
    it->second["state"] = r.state;
    it->second["exit_code"] = r.exit_code;
    if (!r.reason.empty()) it->second["reason"] = r.reason;
    it->second["updated"] = wall();
    persist_locked(it->second);
    out = it->second;
  }
  replicate_out(out);
}

Json Mesh::cancel(const std::string& key) {
  Json rec;
  std::string worker_ep, id;
  {
    Lock g(mu_);
    auto it = jobs_.find(key);
    if (it == jobs_.end()) throw ApiError{404, "not_found", "no such job"};
    if (it->second.get("owner").str() != o_.self) {
      ApiError e{409, "not_owner", "this node does not own the job"};
      e.extra["owner"] = it->second.get("owner");
      throw e;
    }
    if (terminal(it->second.get("state").str())) return it->second;
    const auto& atts = it->second.get("attempts").arr();
    if (!atts.empty() && atts.back().get("state").str().empty()) {
      auto m = members_.find(atts.back().get("worker").str());
      if (m != members_.end()) { worker_ep = m->second.endpoint; id = atts.back().get("id").str(); }
    }
    it->second["state"] = "cancelled"; it->second["updated"] = wall();
    persist_locked(it->second);
    rec = it->second;
  }
  if (!worker_ep.empty()) FarmClient(worker_ep, token(), o_.probe_timeout).cancel(id);
  replicate_out(rec);
  return rec;
}

// ---------------------------------------------------------------- takeover

void Mesh::takeover_check() {
  std::vector<std::string> claims;
  {
    Lock g(mu_);
    if (ticks_ >= 2) {                                  // jobs this node owned before a restart: resume once the peers' view is known
      for (const auto& key : resume_) {
        auto it = jobs_.find(key);
        if (it != jobs_.end() && it->second.get("owner").str() == o_.self && !terminal(it->second.get("state").str())) spawn_supervisor_locked(key);
      }
      resume_.clear();
    }
    for (const auto& kv : jobs_) {
      const Json& rec = kv.second;
      std::string owner = rec.get("owner").str();
      if (owner == o_.self || terminal(rec.get("state").str())) continue;
      std::string st = state_of_locked(owner);
      if (st == "unknown" ? ticks_ < 3 : st != "dead") continue;       // the owner is alive or merely suspect in this view
      // Priority: the first live replica in the record's order; this node goes last when it is not in the list (a recovered checkpoint).
      std::vector<std::string> order;
      for (const auto& r : rec.get("replicas").arr()) order.push_back(r.str());
      if (std::find(order.begin(), order.end(), o_.self) == order.end()) order.push_back(o_.self);
      std::string first;
      for (const auto& n : order) {
        if (n == owner) continue;
        if (n == o_.self || state_of_locked(n) == "alive") { first = n; break; }
      }
      if (first == o_.self) claims.push_back(kv.first);
    }
  }
  for (const auto& key : claims) try_claim(key);
}

void Mesh::try_claim(const std::string& key) {
  Json rec;
  long long epoch;
  std::vector<std::string> targets;
  {
    Lock g(mu_);
    auto it = jobs_.find(key);
    if (it == jobs_.end()) return;
    rec = it->second;
    epoch = epoch_of(rec) + 1;
    pending_[key] = epoch;
    for (const auto& r : rec.get("replicas").arr()) {
      auto m = members_.find(r.str());
      if (m != members_.end() && r.str() != o_.self && r.str() != rec.get("owner").str() && state_locked(m->second, mono()) != "dead") targets.push_back(m->second.endpoint);
    }
  }
  bool objected = false;
  for (const auto& ep : targets) {
    FarmClient c(ep, token(), o_.probe_timeout);
    Reply r = c.call("POST", "/v1/mesh/jobs/" + key + "/claim",
                     Json(Json::Obj{{"epoch", Json(epoch)}, {"claimant", Json(o_.self)}}).dump());
    if (r.status == 409) { objected = true; break; }       // a replica still sees the owner alive, or has a claim that wins
  }
  Json out;
  {
    Lock g(mu_);
    pending_.erase(key);
    auto it = jobs_.find(key);
    if (objected || it == jobs_.end() || epoch_of(it->second) >= epoch) {
      if (objected) ++claims_refused_;
      if (objected) log_event("mesh.claim_refused", Json(Json::Obj{{"job", Json(key)}, {"epoch", Json(epoch)}}));
      return;
    }
    it->second["owner"] = o_.self;
    it->second["epoch"] = epoch;
    Json reps = Json::array();
    for (const auto& r : pick_replicas_locked(key, o_.self)) reps.push(r);
    it->second["replicas"] = reps;
    it->second["updated"] = wall();
    persist_locked(it->second);
    out = it->second;
    ++takeovers_;
    log_event("mesh.takeover", Json(Json::Obj{{"job", Json(key)}, {"epoch", Json(epoch)}, {"from", rec.get("owner")}}));
    spawn_supervisor_locked(key);
  }
  replicate_out(out);
}

Json Mesh::claim(const std::string& key, const Json& body) {
  long long epoch = body.get("epoch").as_int();
  std::string claimant = body.get("claimant").str();
  Lock g(mu_);
  auto it = jobs_.find(key);
  if (it == jobs_.end()) throw ApiError{404, "not_found", "this node does not hold the job"};
  Json& rec = it->second;
  ApiError no{409, "refused", ""};
  no.extra["epoch"] = rec.get("epoch");
  if (epoch_of(rec) >= epoch) { no.message = "a claim at this epoch or higher was already accepted"; throw no; }
  std::string owner = rec.get("owner").str();
  if (owner != claimant && state_of_locked(owner) != "dead" && !(state_of_locked(owner) == "unknown" && ticks_ >= 3)) {
    no.message = "the owner is alive in this node's view";
    throw no;
  }
  auto p = pending_.find(key);
  if (p != pending_.end() && p->second >= epoch && o_.self < claimant) { no.message = "this node has a claim in flight that wins the tie"; throw no; }
  if (p != pending_.end()) pending_.erase(p);
  rec["owner"] = claimant;
  rec["epoch"] = epoch;
  rec["updated"] = wall();
  persist_locked(rec);
  Json o = Json::object();
  o["ok"] = true; o["epoch"] = epoch;
  return o;
}


std::string Mesh::metrics() {
  std::ostringstream m;
  std::map<std::string, int> ms{{"alive", 0}, {"suspect", 0}, {"dead", 0}}, js;
  long long owned = 0, epoch_max = 0, replicated = 0;
  {
    Lock g(mu_);
    double t = mono();
    for (const auto& kv : members_) if (kv.first != o_.self) ++ms[state_locked(kv.second, t)];
    for (const auto& kv : jobs_) {
      ++js[kv.second.get("state").str()];
      epoch_max = std::max(epoch_max, epoch_of(kv.second));
      if (kv.second.get("owner").str() == o_.self) { if (!terminal(kv.second.get("state").str())) ++owned; }
      else ++replicated;
    }
  }
  long long pending = 0;
  { std::lock_guard<std::mutex> g(wmu_); pending = static_cast<long long>(wq_.size()) + (wbusy_ ? 1 : 0); }
  double last = ckpt_last_ok_;
  m << "# HELP farmd_mesh_members Peers this node knows, by its own view of their liveness (self excluded).\n# TYPE farmd_mesh_members gauge\n";
  for (const auto& kv : ms) m << "farmd_mesh_members{state=\"" << kv.first << "\"} " << kv.second << "\n";
  m << "# TYPE farmd_mesh_jobs gauge\n";
  for (const auto& kv : js) m << "farmd_mesh_jobs{state=\"" << kv.first << "\"} " << kv.second << "\n";
  m << "# TYPE farmd_mesh_jobs_owned gauge\nfarmd_mesh_jobs_owned " << owned
    << "\n# TYPE farmd_mesh_jobs_replicated gauge\nfarmd_mesh_jobs_replicated " << replicated
    << "\n# TYPE farmd_mesh_epoch_max gauge\nfarmd_mesh_epoch_max " << epoch_max
    << "\n# TYPE farmd_mesh_gossip_rounds_total counter\nfarmd_mesh_gossip_rounds_total " << gossip_rounds_.load()
    << "\n# TYPE farmd_mesh_gossip_failures_total counter\nfarmd_mesh_gossip_failures_total " << gossip_failures_.load()
    << "\n# TYPE farmd_mesh_replicate_acks_total counter\nfarmd_mesh_replicate_acks_total " << repl_acks_.load()
    << "\n# TYPE farmd_mesh_replicate_failures_total counter\nfarmd_mesh_replicate_failures_total " << repl_failures_.load()
    << "\n# TYPE farmd_mesh_takeovers_total counter\nfarmd_mesh_takeovers_total " << takeovers_.load()
    << "\n# TYPE farmd_mesh_refuted_total counter\nfarmd_mesh_refuted_total " << refuted_.load()
    << "\n# TYPE farmd_mesh_forgotten_total counter\nfarmd_mesh_forgotten_total " << forgotten_.load()
    << "\n# TYPE farmd_mesh_discovered_total counter\nfarmd_mesh_discovered_total " << discovered_total_.load()
    << "\n# TYPE farmd_mesh_claims_refused_total counter\nfarmd_mesh_claims_refused_total " << claims_refused_.load() << "\n";
  if (!o_.src_dir.empty()) {
    long long held = 0, known = 0;
    { Lock g(mu_); held = (long long)src_local_.size(); for (const auto& kv : holdings_) known += (long long)kv.second.shards.size(); }
    m << "# HELP farmd_src_shards Source shards in this node's cache.\n# TYPE farmd_src_shards gauge\nfarmd_src_shards " << held
      << "\n# HELP farmd_src_peer_shards Source shard copies announced by live and dead peers together.\n# TYPE farmd_src_peer_shards gauge\nfarmd_src_peer_shards " << known
      << "\n# TYPE farmd_src_served_total counter\nfarmd_src_served_total " << src_served_.load()
      << "\n# TYPE farmd_src_served_bytes_total counter\nfarmd_src_served_bytes_total " << src_served_bytes_.load()
      << "\n# TYPE farmd_src_index_pulls_total counter\nfarmd_src_index_pulls_total " << src_index_pulls_.load()
      << "\n# HELP farmd_src_index_deltas_total Holder-list pulls answered with only the change since the last one.\n# TYPE farmd_src_index_deltas_total counter\nfarmd_src_index_deltas_total " << src_index_deltas_.load()
      << "\n# HELP farmd_src_index_bytes_total Bytes of holder lists pulled from peers.\n# TYPE farmd_src_index_bytes_total counter\nfarmd_src_index_bytes_total " << src_index_bytes_.load() << "\n";
  }
  if (o_.sink)
    m << "# TYPE farmd_mesh_checkpoint_pending gauge\nfarmd_mesh_checkpoint_pending " << pending
      << "\n# TYPE farmd_mesh_checkpoint_writes_total counter\nfarmd_mesh_checkpoint_writes_total " << ckpt_ok_.load()
      << "\n# HELP farmd_mesh_checkpoint_bytes_total Bytes of job records written to the checkpoint sink.\n# TYPE farmd_mesh_checkpoint_bytes_total counter\nfarmd_mesh_checkpoint_bytes_total " << ckpt_bytes_.load()
      << "\n# TYPE farmd_mesh_checkpoint_failures_total counter\nfarmd_mesh_checkpoint_failures_total " << ckpt_fail_.load()
      << "\n# TYPE farmd_mesh_checkpoint_last_success_age_seconds gauge\nfarmd_mesh_checkpoint_last_success_age_seconds "
      << (last > 0 ? static_cast<long long>(wall() - last) : -1) << "\n";
  return m.str();
}

}  // namespace farmd
