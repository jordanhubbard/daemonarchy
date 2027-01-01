// SPDX-License-Identifier: BSD-2-Clause
#include "fleet_model.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <ctime>
#include <sstream>

namespace farmd {
namespace {

int rank_of(const std::string& s) { return s == "queued" ? 0 : s == "running" ? 1 : 2; }
bool terminal(const std::string& s) { return rank_of(s) == 2; }

std::string redact_error(const std::string& e) { return e.empty() ? e : redact_arg(e.substr(0, 200), ""); }

std::map<std::string, std::string> safe_labels(const Json& l) {
  std::map<std::string, std::string> out;
  size_t n = 0;
  for (const auto& kv : l.obj()) {
    if (++n > 24) break;
    std::string k = kv.first.substr(0, 64);
    std::string lk = k;
    for (auto& ch : lk) ch = static_cast<char>(tolower(static_cast<unsigned char>(ch)));
    bool secret = false;
    for (const char* w : {"token", "secret", "passw", "key", "auth", "credential", "bearer", "cookie", "session"}) secret = secret || lk.find(w) != std::string::npos;
    out[k] = secret ? "***" : redact_arg(kv.second.str(), "");
  }
  return out;
}

std::vector<std::string> safe_args(const Json& a) {
  std::vector<std::string> out;
  std::string prev;
  for (const auto& x : a.arr()) {
    if (out.size() >= 16) { out.push_back("..."); break; }
    out.push_back(redact_arg(x.str(), prev));
    prev = x.str();
  }
  return out;
}

Json labels_json(const std::map<std::string, std::string>& l) {
  Json o = Json::object();
  for (const auto& kv : l) o[kv.first] = kv.second;
  return o;
}

bool valid_build_name(const std::string& n) {
  if (n.empty() || n.size() > 80) return false;
  for (unsigned char c : n) if (!isalnum(c) && !strchr("._:-", c)) return false;
  return true;
}

Json clamp_counts(const Json& j) {
  Json o = Json::object();
  for (const char* k : {"total", "done", "running", "queued", "failed_count", "skipped"})
    if (j.get(k).is_number()) o[k] = std::max(0LL, std::min(1000000000LL, j.get(k).as_int()));
  return o;
}

}  // namespace

double FleetModel::now() const { return clock ? clock() : static_cast<double>(std::time(nullptr)); }

void FleetModel::set_nodes(const std::vector<WorkerEntry>& nodes, const std::map<std::string, std::string>& source, std::vector<std::string>* added, std::vector<std::string>* removed) {
  std::lock_guard<std::mutex> g(mu_);
  std::set<std::string> want;
  for (const auto& n : nodes) {
    want.insert(n.name);
    auto it = w_.find(n.name);
    auto sit = source.find(n.name);
    std::string src = sit == source.end() ? "registry" : sit->second;
    if (it == w_.end()) {
      WorkerRec w;
      w.name = n.name; w.endpoint = n.endpoint; w.token_file = n.token_file; w.note = n.note; w.source = src; w.added = now(); w.resync = true;
      w_[n.name] = w;
      if (added) added->push_back(n.name);
      touch();
    } else if (it->second.endpoint != n.endpoint || it->second.note != n.note || it->second.source != src || it->second.token_file != n.token_file) {
      bool moved = it->second.endpoint != n.endpoint;
      it->second.endpoint = n.endpoint; it->second.token_file = n.token_file; it->second.note = n.note; it->second.source = src;
      if (moved) {   // a worker that moved: forget what the old address said; the node thread reconnects
        it->second.fails = 0; it->second.first_fail = 0; it->second.last_ok = 0; it->second.seq = -1; it->second.stream_up = false; it->second.resync = true;
        if (added) added->push_back(n.name);
        if (removed) removed->push_back(n.name);
      }
      touch();
    }
  }
  for (auto it = w_.begin(); it != w_.end();) {
    if (!want.count(it->first)) {
      if (removed) removed->push_back(it->first);
      tasks_.erase(it->first);
      it = w_.erase(it);
      touch();
    } else ++it;
  }
}

std::vector<std::string> FleetModel::names() const {
  std::lock_guard<std::mutex> g(mu_);
  std::vector<std::string> n;
  for (const auto& kv : w_) n.push_back(kv.first);
  return n;
}

bool FleetModel::endpoint_of(const std::string& name, WorkerEntry* out) const {
  std::lock_guard<std::mutex> g(mu_);
  auto it = w_.find(name);
  if (it == w_.end()) return false;
  out->name = name; out->endpoint = it->second.endpoint; out->token_file = it->second.token_file; out->note = it->second.note;
  return true;
}

void FleetModel::sample(WorkerRec& w, const Json& status, const Json* instantaneous) {
  const Json& u = instantaneous ? *instantaneous : status.get("utilization");
  SampleRec s;
  s.t = now();
  if (instantaneous) { s.cpu = u.get("cpu").as_double(); s.mem = u.get("mem").as_double(); s.io = u.get("io").as_double(); }   // a stream sample: the raw values, the mean is taken over these
  else { s.cpu = fleet_mean(u, "cpu"); s.mem = fleet_mean(u, "mem"); s.io = fleet_mean(u, "io"); }
  s.running = status.get("running").as_int(); s.backlog = status.get("backlog").get("length").as_int();
  w.samples.push_back(s);
  while (w.samples.size() > policy_.samples) w.samples.pop_front();
}

void FleetModel::trim(const std::string& node) {
  auto& m = tasks_[node];
  std::vector<std::pair<double, std::string>> fin;
  for (const auto& kv : m) if (terminal(kv.second.state)) fin.push_back({kv.second.finished > 0 ? kv.second.finished : kv.second.seen, kv.first});
  if (fin.size() <= policy_.finished_per_node) return;
  std::sort(fin.begin(), fin.end());
  for (size_t i = 0; i + policy_.finished_per_node < fin.size(); i++) m.erase(fin[i].second);
}

void FleetModel::put_task(const std::string& node, TaskRec t, bool from_list) {
  auto& m = tasks_[node];
  auto it = m.find(t.id);
  if (it == m.end()) { t.seen = now(); m[t.id] = std::move(t); return; }
  TaskRec& old = it->second;
  if (rank_of(t.state) < rank_of(old.state)) {   // older news: only details may be added
    if (from_list && !old.detail) { old.args = t.args; if (t.created > 0) old.created = t.created; old.detail = true; }
    return;
  }
  if (!from_list) {   // an event repeats what it needs; never lose what an earlier one said
    if (t.labels.empty()) t.labels = old.labels;
    if (t.kind.empty()) t.kind = old.kind;
    if (t.started <= 0) t.started = old.started;
    if (t.created <= 0) t.created = old.created;
  }
  bool keep_detail = old.detail && !from_list;
  std::vector<std::string> args = old.args;
  double created = old.created, seen = old.seen;
  old = std::move(t);
  old.seen = seen;
  if (keep_detail) { old.args = args; old.detail = true; if (created > 0) old.created = created; }
  else if (!from_list && old.created <= 0) old.created = created;
}

bool FleetModel::on_event(const std::string& node, const std::string& type, const Json& env) {
  std::lock_guard<std::mutex> g(mu_);
  auto wit = w_.find(node);
  if (wit == w_.end()) return true;
  WorkerRec& w = wit->second;
  if (!env.is_object() || !env.get("data").is_object() || !env.get("seq").is_int()) { w.malformed++; return true; }
  long long seq = env.get("seq").as_int();
  if (seq <= w.seq) { dup_events_++; return false; }
  w.seq = seq;
  w.events++;
  w.last_ok = now(); w.fails = 0; w.first_fail = 0;
  const Json& d = env.get("data");
  double t = env.get("time").as_double();
  if (t <= 0) t = now();
  if (type.rfind("task.", 0) == 0) {
    std::string id = d.get("id").str();
    if (id.empty()) { w.malformed++; return true; }
    TaskRec r;
    r.id = id; r.node = node; r.kind = d.get("kind").str().substr(0, 64); r.client = env.get("client").str().substr(0, 64);
    r.labels = safe_labels(d.get("labels"));
    double created = d.get("created").as_double();   // the farmd's own creation time when the event carries it
    if (type == "task.queued") { r.state = "queued"; r.created = created > 0 ? created : t; }
    else if (type == "task.started") { r.state = "running"; r.started = t; r.created = created; }
    else if (type == "task.finished") {
      r.state = d.get("state").str("failed");
      if (r.state != "succeeded" && r.state != "failed" && r.state != "cancelled") r.state = "failed";
      r.finished = t; r.wall = d.get("wall_seconds").as_double(); r.exit_code = d.get("exit_code").is_number() ? d.get("exit_code").as_int() : -1;
      r.error = redact_error(d.get("error").str());
      auto old = tasks_[node].find(id);
      if (old != tasks_[node].end()) {   // keep what the events before it said
        if (r.started <= 0) r.started = old->second.started;
        if (r.kind.empty()) r.kind = old->second.kind;
        if (r.labels.empty()) r.labels = old->second.labels;
      }
    } else { w.malformed++; return true; }
    put_task(node, std::move(r), false);
    if (type == "task.finished") trim(node);
  } else if (type == "node.status" || type == "node.accepting" || type == "node.drain") {
    if (!w.status.is_object()) w.status = Json::object();
    Json& st = w.status;
    for (const auto& kv : d.obj()) {
      if (kv.first == "utilization" && st.get("utilization").is_object()) {
        Json u = st.get("utilization");
        for (const auto& uk : kv.second.obj()) u[uk.first] = uk.second;
        st["utilization"] = u;
      } else if (type == "node.accepting" && (kv.first == "to")) st["accepting"] = kv.second;
      else if (type != "node.accepting" || kv.first == "utilization") st[kv.first] = kv.second;
    }
    if (type == "node.status") {
      // The stream carries instantaneous values; the pages chart a 1-minute mean, so keep one here when the node did not send it.
      Json u = st.get("utilization");
      if (u.is_object() && !d.get("utilization").has("mean_1m")) {
        double c = 0, m = 0, io = 0;
        size_t n = 0;
        double cut = now() - 60;
        for (const auto& s : w.samples) if (s.t >= cut) { c += s.cpu; m += s.mem; io += s.io; n++; }
        double cur_c = u.get("cpu").as_double(), cur_m = u.get("mem").as_double(), cur_io = u.get("io").as_double();
        Json mean = Json::object();
        mean["cpu"] = (c + cur_c) / (n + 1); mean["mem"] = (m + cur_m) / (n + 1); mean["io"] = (io + cur_io) / (n + 1);
        u["mean_1m"] = mean;
        st["utilization"] = u;
      }
      Json raw = d.get("utilization");
      sample(w, st, raw.is_object() ? &raw : nullptr);
    }
    bool refusing = st.get("accepting").str() == "reject" && !st.get("draining").as_bool();
    if (refusing) { if (w.refusing_since < 0) w.refusing_since = now(); } else w.refusing_since = -1;
  } else if (type == "mesh.member") {
    mesh_changed_ = true;
  }
  touch();
  return true;
}

bool FleetModel::on_hello(const std::string& node, const Json& data) {
  std::lock_guard<std::mutex> g(mu_);
  auto it = w_.find(node);
  if (it == w_.end()) return false;
  WorkerRec& w = it->second;
  w.last_ok = now(); w.fails = 0; w.first_fail = 0;
  long long epoch = data.get("epoch").as_int();
  bool changed = w.epoch != 0 && epoch != w.epoch;
  if (data.get("last").is_int() && w.seq > data.get("last").as_int()) changed = true;   // the sequence went backwards: a restart
  if (changed) { w.seq = -1; w.resync = true; w.resyncs++; }
  // Everything up to `last` is covered by the snapshot the caller takes next: replay on a reconnect starts there, not at "now" (which would lose what happens in between).
  if (w.seq < 0 && data.get("last").is_int()) w.seq = data.get("last").as_int();
  w.epoch = epoch;
  touch();
  return changed;
}

void FleetModel::on_gap(const std::string& node, const Json& data) {
  std::lock_guard<std::mutex> g(mu_);
  auto it = w_.find(node);
  if (it == w_.end()) return;
  it->second.gaps++; it->second.resync = true;
  if (data.get("reset").as_bool()) it->second.seq = -1;   // a restarted farmd: its numbers start over
  else if (data.get("oldest").is_int()) it->second.seq = std::max(it->second.seq, data.get("oldest").as_int() - 1);
  touch();
}

void FleetModel::on_stream(const std::string& node, bool up) {
  std::lock_guard<std::mutex> g(mu_);
  auto it = w_.find(node);
  if (it == w_.end()) return;
  if (up) { if (!it->second.stream_up) it->second.stream_since = now(); it->second.last_ok = now(); } else if (it->second.stream_up) it->second.reconnects++;
  it->second.stream_up = up;
  touch();
}

void FleetModel::set_mode(const std::string& node, const std::string& mode) {
  std::lock_guard<std::mutex> g(mu_);
  auto it = w_.find(node);
  if (it == w_.end() || it->second.mode == mode) return;
  it->second.mode = mode;
  touch();
}

void FleetModel::on_snapshot(const std::string& node, const Json& status, const Json& caps, const Json& active, const Json& finished, double taken) {
  std::lock_guard<std::mutex> g(mu_);
  auto it = w_.find(node);
  if (it == w_.end()) return;
  WorkerRec& w = it->second;
  w.last_ok = now(); w.fails = 0; w.first_fail = 0; w.last_error.clear(); w.snapshots++;
  w.status = status;
  if (status.is_object()) {
    bool refusing = status.get("accepting").str() == "reject" && !status.get("draining").as_bool();
    if (refusing) { if (w.refusing_since < 0) w.refusing_since = now(); } else w.refusing_since = -1;
    sample(w, status);
  }
  if (caps.is_object()) {
    w.version = caps.get("farmd_version").str(w.version); w.os = caps.get("os").str(w.os); w.arch = caps.get("arch").str(w.arch);
    w.abi = normalize_arch(w.arch); w.node_name = caps.get("node").str(w.node_name);
    w.features = caps.get("features"); w.resources = caps.get("resources");
  }
  auto conv = [&](const Json& t) {
    TaskRec r;
    r.id = t.get("id").str(); r.node = node; r.kind = t.get("kind").str().substr(0, 64); r.state = t.get("state").str("queued"); r.client = t.get("client").str().substr(0, 64);
    r.labels = safe_labels(t.get("labels")); r.args = safe_args(t.get("args"));
    r.created = t.get("created").as_double(); r.started = t.get("started").as_double(); r.finished = t.get("finished").as_double();
    r.exit_code = t.get("exit_code").is_number() ? t.get("exit_code").as_int() : -1;
    r.error = redact_error(t.get("error").str());
    if (r.finished > 0 && r.started > 0) r.wall = r.finished - r.started;
    r.detail = true;
    return r;
  };
  std::set<std::string> listed;
  for (const auto& t : finished.arr()) { TaskRec r = conv(t); if (r.id.empty()) continue; listed.insert(r.id); put_task(node, std::move(r), true); }
  for (const auto& t : active.arr()) { TaskRec r = conv(t); if (r.id.empty()) continue; listed.insert(r.id); put_task(node, std::move(r), true); }
  auto& m = tasks_[node];
  for (auto i = m.begin(); i != m.end();) {   // a task we think is active but the node no longer lists: it ended before the finished list reaches back
    if (!terminal(i->second.state) && !listed.count(i->first) && i->second.seen < taken) {
      if (finished.is_array()) i = m.erase(i);   // the finished list reaches back far enough: it would have been there
      else { i->second.state = "ended"; i->second.finished = now(); ++i; }   // finished lists were not asked for: ended, outcome not known yet
    } else ++i;
  }
  trim(node);
  touch();
}

void FleetModel::on_failure(const std::string& node, const std::string& error) {
  std::lock_guard<std::mutex> g(mu_);
  auto it = w_.find(node);
  if (it == w_.end()) return;
  WorkerRec& w = it->second;
  if (w.fails == 0) w.first_fail = now();
  w.fails++;
  w.last_error = error.substr(0, 200);
  touch();
}

void FleetModel::on_task_detail(const std::string& node, const Json& task) {
  std::lock_guard<std::mutex> g(mu_);
  auto& m = tasks_[node];
  auto it = m.find(task.get("id").str());
  if (it == m.end()) return;
  TaskRec& r = it->second;
  r.args = safe_args(task.get("args"));
  if (task.get("created").as_double() > 0) r.created = task.get("created").as_double();
  if (task.get("started").as_double() > 0 && r.started <= 0) r.started = task.get("started").as_double();
  r.detail = true;
  touch();
}

std::vector<std::string> FleetModel::need_detail(const std::string& node, size_t max) const {
  std::lock_guard<std::mutex> g(mu_);
  std::vector<std::string> ids;
  auto it = tasks_.find(node);
  if (it == tasks_.end()) return ids;
  for (const auto& kv : it->second) {
    if (!kv.second.detail && !terminal(kv.second.state)) ids.push_back(kv.first);
    if (ids.size() >= max) break;
  }
  return ids;
}

void FleetModel::count_malformed(const std::string& node) {
  std::lock_guard<std::mutex> g(mu_);
  auto it = w_.find(node);
  if (it != w_.end()) it->second.malformed++;
}

long long FleetModel::seq_of(const std::string& node) const {
  std::lock_guard<std::mutex> g(mu_);
  auto it = w_.find(node);
  return it == w_.end() ? -1 : it->second.seq;
}

bool FleetModel::take_resync(const std::string& node) {
  std::lock_guard<std::mutex> g(mu_);
  auto it = w_.find(node);
  if (it == w_.end() || !it->second.resync) return false;
  it->second.resync = false;
  return true;
}

std::string FleetModel::health_of(const WorkerRec& w, double now, const FleetPolicy& p) {
  if (w.last_ok <= 0) return w.fails >= p.fail_polls && now - w.first_fail > p.unreachable_after ? "unreachable" : "connecting";
  double age = now - w.last_ok;
  if (w.fails >= p.fail_polls && age > p.unreachable_after) return "unreachable";
  if (w.fails > 0 || age > p.stale_after) return "stale";
  if (w.stream_up) return "live";
  return "polling";
}

Json FleetModel::worker_view(const WorkerRec& w, double t) const {
  Json o = Json::object();
  std::string health = health_of(w, t, policy_);
  o["name"] = w.name; o["source"] = w.source; o["health"] = health;
  o["via"] = w.stream_up ? "events" : "polling";
  o["mode"] = w.mode;
  if (!w.note.empty()) o["note"] = w.note;
  o["version"] = w.version; o["os"] = w.os; o["arch"] = w.arch; o["abi"] = w.abi; o["node"] = w.node_name;
  o["resources"] = w.resources; o["features"] = w.features;
  o["status"] = w.status;
  o["reachable"] = health != "unreachable" && health != "connecting";
  o["stale"] = w.last_ok > 0 && health != "live" && health != "polling" ? static_cast<long long>(std::max(0.0, t - w.last_ok)) : 0LL;
  if (!w.last_error.empty()) o["error"] = w.last_error;
  o["fail_polls"] = w.fails;
  if (w.last_ok > 0) o["last_seen_ago"] = static_cast<long long>(std::max(0.0, t - w.last_ok));
  double rf = w.refusing_since >= 0 ? t - w.refusing_since : 0;
  o["refusing_for"] = static_cast<long long>(rf);
  std::string admission = "unknown";
  if (w.status.is_object()) {
    const Json& s = w.status;
    const Json& u = s.get("utilization");
    double busy = std::max({fleet_mean(u, "cpu"), fleet_mean(u, "mem"), fleet_mean(u, "io")});
    if (s.get("draining").as_bool()) admission = "draining";
    else if (s.get("backlog").get("max").as_int() > 0 && s.get("backlog").get("length").as_int() >= s.get("backlog").get("max").as_int()) admission = "full";
    else if (rf >= policy_.refuse_after) admission = "overloaded";
    else if (busy > policy_.busy_above) admission = "busy";
    else admission = "accepting";
  }
  o["admission"] = admission;
  o["state"] = health == "unreachable" || health == "connecting" ? health : admission;   // the single word the old page showed
  Json st = Json::object();
  st["events"] = w.events; st["reconnects"] = w.reconnects; st["resyncs"] = w.resyncs; st["gaps"] = w.gaps; st["malformed"] = w.malformed; st["snapshots"] = w.snapshots;
  st["seq"] = w.seq; st["epoch"] = w.epoch;
  o["stream"] = st;
  long long running = 0, queued = 0;
  auto it = tasks_.find(w.name);
  if (it != tasks_.end()) for (const auto& kv : it->second) { if (kv.second.state == "running") running++; else if (kv.second.state == "queued") queued++; }
  o["tasks_running"] = running; o["tasks_queued"] = queued;
  return o;
}

Json FleetModel::fleet_json() const {
  std::lock_guard<std::mutex> g(mu_);
  double t = now();
  Json arr = Json::array();
  std::map<std::string, long long> health;
  long long running = 0, queued = 0;
  for (const auto& kv : w_) {
    Json v = worker_view(kv.second, t);
    health[v.get("health").str()]++;
    running += v.get("tasks_running").as_int(); queued += v.get("tasks_queued").as_int();
    arr.push(v);
  }
  Json o = Json::object();
  o["workers"] = arr;
  Json sum = Json::object();
  Json hj = Json::object();
  for (const auto& kv : health) hj[kv.first] = kv.second;
  sum["health"] = hj; sum["running"] = running; sum["queued"] = queued; sum["workers"] = static_cast<long long>(w_.size());
  o["summary"] = sum;
  o["time"] = t; o["rev"] = rev_.load();
  Json pol = Json::object();
  pol["stale_after"] = policy_.stale_after; pol["unreachable_after"] = policy_.unreachable_after; pol["fail_polls"] = policy_.fail_polls; pol["refuse_after"] = policy_.refuse_after;
  o["policy"] = pol;
  return o;
}

static Json task_view(const TaskRec& r, double t) {
  Json o = Json::object();
  o["id"] = r.id; o["node"] = r.node; o["kind"] = r.kind; o["state"] = r.state; o["client"] = r.client;
  o["labels"] = labels_json(r.labels);
  Json a = Json::array();
  for (const auto& x : r.args) a.push(x);
  o["args"] = a;
  o["created"] = r.created; o["started"] = r.started; o["finished"] = r.finished;
  double dur = r.wall > 0 ? r.wall : r.state == "running" && r.started > 0 ? t - r.started : 0;
  o["duration"] = dur;
  double qd = r.started > 0 && r.created > 0 ? r.started - r.created : r.state == "queued" && r.created > 0 ? t - r.created : 0;
  o["queued_for"] = qd;
  if (r.exit_code >= 0) o["exit_code"] = r.exit_code;
  if (!r.error.empty()) o["error"] = r.error;
  auto b = r.labels.find("build");
  if (b != r.labels.end()) o["build"] = b->second;
  return o;
}

Json FleetModel::worker_json(const std::string& name) const {
  std::lock_guard<std::mutex> g(mu_);
  auto it = w_.find(name);
  if (it == w_.end()) return Json();
  double t = now();
  Json o = worker_view(it->second, t);
  Json sm = Json::array();
  for (const auto& s : it->second.samples) {
    Json x = Json::object();
    x["t"] = s.t; x["cpu"] = s.cpu; x["mem"] = s.mem; x["io"] = s.io; x["running"] = s.running; x["backlog"] = s.backlog;
    sm.push(x);
  }
  o["samples"] = sm;
  Json tl = Json::array();
  auto ti = tasks_.find(name);
  if (ti != tasks_.end()) {
    std::vector<const TaskRec*> v;
    for (const auto& kv : ti->second) v.push_back(&kv.second);
    std::sort(v.begin(), v.end(), [](const TaskRec* a, const TaskRec* b) { return std::max(a->created, a->finished) > std::max(b->created, b->finished); });
    for (const auto* r : v) tl.push(task_view(*r, t));
  }
  o["tasks"] = tl;
  return o;
}

Json FleetModel::tasks_json(const std::map<std::string, std::string>& f) const {
  std::lock_guard<std::mutex> g(mu_);
  double t = now();
  auto q = [&](const char* k) { auto it = f.find(k); return it == f.end() ? std::string() : it->second; };
  std::string state = q("state"), worker = q("worker"), kind = q("kind"), label = q("label"), text = q("q"), build = q("build");
  size_t limit = q("limit").empty() ? 500 : static_cast<size_t>(std::max(1, std::min(5000, atoi(q("limit").c_str()))));
  std::vector<const TaskRec*> v;
  for (const auto& nk : tasks_) {
    if (!worker.empty() && nk.first != worker) continue;
    for (const auto& kv : nk.second) {
      const TaskRec& r = kv.second;
      if (!state.empty()) {
        if (state == "active") { if (terminal(r.state)) continue; }
        else if (state == "finished") { if (!terminal(r.state)) continue; }
        else if (r.state != state) continue;
      }
      if (!kind.empty() && r.kind != kind) continue;
      if (!build.empty()) { auto b = r.labels.find("build"); if (b == r.labels.end() || b->second != build) continue; }
      if (!label.empty()) {
        size_t eq = label.find('=');
        auto l = r.labels.find(label.substr(0, eq));
        if (l == r.labels.end() || (eq != std::string::npos && l->second != label.substr(eq + 1))) continue;
      }
      if (!text.empty()) {
        std::string hay = r.id + " " + r.kind + " " + r.node + " " + r.error;
        for (const auto& a : r.args) hay += " " + a;
        for (const auto& l : r.labels) hay += " " + l.first + "=" + l.second;
        if (hay.find(text) == std::string::npos) continue;
      }
      v.push_back(&r);
    }
  }
  auto key = [](const TaskRec* r) { return std::make_pair(rank_of(r->state) == 2 ? 1 : 0, -std::max(r->created, r->finished)); };
  std::sort(v.begin(), v.end(), [&](const TaskRec* a, const TaskRec* b) { return key(a) < key(b); });
  Json arr = Json::array();
  size_t total = v.size();
  for (size_t i = 0; i < v.size() && i < limit; i++) arr.push(task_view(*v[i], t));
  Json o = Json::object();
  o["tasks"] = arr; o["total"] = static_cast<long long>(total); o["time"] = t;
  return o;
}

std::set<std::string> FleetModel::build_names() const {
  std::set<std::string> n;
  for (const auto& nk : tasks_) for (const auto& kv : nk.second) { auto b = kv.second.labels.find("build"); if (b != kv.second.labels.end() && valid_build_name(b->second)) n.insert(b->second); }
  for (const auto& kv : builds_) n.insert(kv.first);
  return n;
}

Json FleetModel::build_view(const std::string& name, double t) const {
  Json o = Json::object();
  o["name"] = name;
  long long counts[3] = {0, 0, 0}, failed = 0, cancelled = 0, succeeded = 0, ended = 0;
  double first = 0, last = 0;
  bool active = false;
  std::map<std::string, std::map<std::string, long long>> abis;
  Json roots = Json::array();
  std::set<std::string> nodes;
  std::set<std::string> seen_roots;
  for (const auto& nk : tasks_) {
    auto wit = w_.find(nk.first);
    for (const auto& kv : nk.second) {
      const TaskRec& r = kv.second;
      auto b = r.labels.find("build");
      if (b == r.labels.end() || b->second != name) continue;
      nodes.insert(r.node);
      counts[rank_of(r.state)]++;
      if (r.state == "failed") failed++; else if (r.state == "cancelled") cancelled++; else if (r.state == "succeeded") succeeded++; else if (r.state == "ended") ended++;
      if (!terminal(r.state)) active = true;
      if (r.created > 0 && (first == 0 || r.created < first)) first = r.created;
      double end = r.finished > 0 ? r.finished : t;
      if (end > last) last = end;
      std::string abi;
      auto al = r.labels.find("abi");
      if (al != r.labels.end()) abi = normalize_arch(al->second);
      else if (wit != w_.end()) abi = wit->second.abi;
      if (abi.empty()) abi = "unknown";
      abis[abi][r.state]++;
      if (r.state == "failed") {
        auto rl = r.labels.find("root");
        std::string root = rl != r.labels.end() ? rl->second : r.id;
        if (seen_roots.insert(root).second && roots.arr().size() < 50) {
          Json x = Json::object();
          x["root"] = root; x["task"] = r.id; x["node"] = r.node; x["abi"] = abi; x["error"] = r.error; x["exit_code"] = r.exit_code;
          roots.push(x);
        }
      }
    }
  }
  Json ab = Json::object();
  for (const auto& a : abis) {
    Json x = Json::object();
    long long tot = 0;
    for (const auto& s : a.second) { x[s.first] = s.second; tot += s.second; }
    x["total"] = tot;
    x["done"] = a.second.count("succeeded") ? a.second.at("succeeded") : 0LL;
    ab[a.first] = x;
  }
  o["abis"] = ab;
  Json c = Json::object();
  c["queued"] = counts[0]; c["running"] = counts[1]; c["finished"] = counts[2]; c["succeeded"] = succeeded; c["failed"] = failed; c["cancelled"] = cancelled;
  c["tasks"] = counts[0] + counts[1] + counts[2];
  o["tasks"] = c;
  o["failed_roots"] = roots;
  Json nl = Json::array();
  for (const auto& n : nodes) nl.push(n);
  o["workers"] = nl;
  o["started"] = first;
  // Tasks alone cannot say a build is done: a driver submits it in pieces, and between two of them nothing runs. "done" is the driver's word
  // (published, or its run snapshot). Tasks whose outcome was never learned (ended) leave it unknown.
  std::string state = active ? "running" : failed > 0 ? "failed" : ended > 0 ? "unknown" : cancelled > 0 ? "cancelled" : counts[2] > 0 ? "no tasks running" : "idle";
  o["finished"] = active ? 0.0 : last;
  auto pit = builds_.find(name);
  if (pit != builds_.end()) {   // what the driver says it is doing overrides what the tasks alone show (it knows the total, tasks are only the chunks in flight)
    const Json& p = pit->second.body;
    o["published"] = p;
    o["updated"] = pit->second.updated;
    if (p.get("state").is_string()) {
      std::string ps = p.get("state").str();
      if (!active || ps == "failed" || ps == "done" || ps == "cancelled") state = ps;
      else state = "running";
    }
    if (p.get("abis").is_object()) { Json merged = Json::object(); for (const auto& kv : p.get("abis").obj()) merged[kv.first] = kv.second; o["abis"] = merged; }
    else if (p.get("total").is_number()) {
      Json merged = o.get("abis");
      std::string abi = p.get("abi").str("all");
      Json x = Json::object();
      x["total"] = p.get("total"); x["done"] = p.get("done"); x["running"] = p.get("running"); x["failed_count"] = p.get("failed_count").is_number() ? p.get("failed_count") : Json(static_cast<long long>(p.get("failed").arr().size()));
      merged = Json::object();
      merged[abi] = x;
      o["abis"] = merged;
    }
    if (p.get("failed").is_array() && !p.get("failed").arr().empty()) {
      Json fr = Json::array();
      for (const auto& f : p.get("failed").arr()) { Json x = Json::object(); x["root"] = f.str(); x["abi"] = p.get("abi"); fr.push(x); }
      for (const auto& f : o.get("failed_roots").arr()) fr.push(f);
      o["failed_roots"] = fr;
    }
    if (o.get("started").as_double() <= 0 && p.get("started").is_number()) o["started"] = p.get("started");
    o["title"] = p.get("title");
    if (p.get("kind").is_string()) o["kind"] = p.get("kind");
  }
  o["state"] = state;
  return o;
}

Json FleetModel::builds_json() const {
  std::lock_guard<std::mutex> g(mu_);
  double t = now();
  Json arr = Json::array();
  for (const auto& n : build_names()) arr.push(build_view(n, t));
  std::vector<Json> v = arr.arr();
  std::stable_sort(v.begin(), v.end(), [](const Json& a, const Json& b) {
    bool ar = a.get("state").str() == "running", br = b.get("state").str() == "running";
    if (ar != br) return ar;
    return std::max(a.get("started").as_double(), a.get("updated").as_double()) > std::max(b.get("started").as_double(), b.get("updated").as_double());
  });
  Json o = Json::object();
  o["builds"] = Json(Json::Arr(v));
  o["time"] = t;
  return o;
}

Json FleetModel::build_json(const std::string& name) const {
  std::lock_guard<std::mutex> g(mu_);
  if (!build_names().count(name)) return Json();
  return build_view(name, now());
}

bool FleetModel::publish_build(const std::string& name, const Json& body, std::string* err) {
  if (!valid_build_name(name)) { *err = "build name must be 1-80 of letters, digits and ._:-"; return false; }
  if (!body.is_object()) { *err = "body must be a JSON object"; return false; }
  Json p = Json::object();
  std::string state = body.get("state").str();
  if (!state.empty()) {
    if (state != "running" && state != "done" && state != "failed" && state != "cancelled") { *err = "state is running, done, failed or cancelled"; return false; }
    p["state"] = state;
  }
  for (const char* k : {"title", "abi", "note", "kind"}) if (body.get(k).is_string()) p[k] = redact_arg(body.get(k).str().substr(0, 160), "");
  for (const char* k : {"total", "done", "running", "queued", "failed_count", "skipped"}) if (body.get(k).is_number()) p[k] = std::max(0LL, std::min(1000000000LL, body.get(k).as_int()));
  if (body.get("started").is_number()) p["started"] = body.get("started").as_double();
  if (body.get("failed").is_array()) {
    Json fa = Json::array();
    for (const auto& f : body.get("failed").arr()) { if (fa.arr().size() >= 200) break; if (f.is_string()) fa.push(redact_arg(f.str().substr(0, 200), "")); }
    p["failed"] = fa;
  }
  if (body.get("abis").is_object()) {
    Json ab = Json::object();
    for (const auto& kv : body.get("abis").obj()) {
      if (ab.obj().size() >= 8) break;
      std::string k = normalize_arch(kv.first.substr(0, 16));
      ab[k] = clamp_counts(kv.second);
    }
    p["abis"] = ab;
  }
  std::lock_guard<std::mutex> g(mu_);
  double t = now();
  for (auto it = builds_.begin(); it != builds_.end();) { if (t - it->second.updated > policy_.build_ttl) it = builds_.erase(it); else ++it; }
  if (!builds_.count(name) && builds_.size() >= 200) { *err = "too many published builds"; return false; }
  auto& slot = builds_[name];
  if (slot.body.is_object()) { for (const auto& kv : p.obj()) slot.body[kv.first] = kv.second; }   // an update replaces only the keys it sends
  else slot.body = p;
  slot.updated = t;
  touch();
  return true;
}

bool FleetModel::delete_build(const std::string& name) {
  std::lock_guard<std::mutex> g(mu_);
  bool had = builds_.erase(name) > 0;
  if (had) touch();
  return had;
}

std::string FleetModel::metrics_text() const {
  std::lock_guard<std::mutex> g(mu_);
  double t = now();
  std::ostringstream o;
  std::map<std::string, long long> health, tasks;
  long long events = 0, reconnects = 0, resyncs = 0, malformed = 0, gaps = 0, snaps = 0;
  for (const auto& kv : w_) {
    health[health_of(kv.second, t, policy_)]++;
    events += kv.second.events; reconnects += kv.second.reconnects; resyncs += kv.second.resyncs; malformed += kv.second.malformed; gaps += kv.second.gaps; snaps += kv.second.snapshots;
  }
  for (const auto& nk : tasks_) for (const auto& kv : nk.second) tasks[kv.second.state]++;
  o << "# HELP farmd_fleet_workers Workers by health (connecting live polling stale unreachable).\n# TYPE farmd_fleet_workers gauge\n";
  for (const char* h : {"connecting", "live", "polling", "stale", "unreachable"}) o << "farmd_fleet_workers{health=\"" << h << "\"} " << health[h] << "\n";
  o << "# HELP farmd_fleet_tasks Tasks held by the model, by state.\n# TYPE farmd_fleet_tasks gauge\n";
  for (const char* s : {"queued", "running", "succeeded", "failed", "cancelled", "ended"}) o << "farmd_fleet_tasks{state=\"" << s << "\"} " << tasks[s] << "\n";
  o << "# TYPE farmd_fleet_builds gauge\nfarmd_fleet_builds " << build_names().size() << "\n";
  o << "# TYPE farmd_fleet_events_total counter\nfarmd_fleet_events_total " << events << "\n";
  o << "# TYPE farmd_fleet_duplicate_events_total counter\nfarmd_fleet_duplicate_events_total " << dup_events_ << "\n";
  o << "# TYPE farmd_fleet_malformed_events_total counter\nfarmd_fleet_malformed_events_total " << malformed << "\n";
  o << "# TYPE farmd_fleet_stream_reconnects_total counter\nfarmd_fleet_stream_reconnects_total " << reconnects << "\n";
  o << "# TYPE farmd_fleet_resyncs_total counter\nfarmd_fleet_resyncs_total " << resyncs << "\n";
  o << "# TYPE farmd_fleet_stream_gaps_total counter\nfarmd_fleet_stream_gaps_total " << gaps << "\n";
  o << "# TYPE farmd_fleet_snapshots_total counter\nfarmd_fleet_snapshots_total " << snaps << "\n";
  o << "# TYPE farmd_fleet_revision counter\nfarmd_fleet_revision " << rev_.load() << "\n";
  return o.str();
}

}  // namespace farmd
