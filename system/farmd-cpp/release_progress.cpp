// SPDX-License-Identifier: BSD-2-Clause
#include "release_progress.hpp"
#include "http.hpp"

#include <unistd.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <map>
#include <thread>
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <regex>
#include <set>
#include <sstream>
#include <sys/stat.h>

#include "system/common/posix.hpp"

namespace farmd {
namespace drv {
namespace release {

namespace fs = std::filesystem;

// ---- rates ----------------------------------------------------------------------------------------------------------------------------------
void RateTracker::add(const std::string& key, double t, double built) {
  auto& v = s_[key];
  if (!v.empty() && t < v.back().first) v.clear();   // the clock or the run went back: start the series again
  v.emplace_back(t, built);
  size_t drop = 0;
  while (drop + 1 < v.size() && t - v[drop].first > keep_) drop++;
  if (drop) v.erase(v.begin(), v.begin() + static_cast<long>(drop));
}

double RateTracker::rate_per_min(const std::string& key, double now) const {
  auto it = s_.find(key);
  if (it == s_.end() || it->second.size() < 2) return -1;
  const auto& v = it->second;
  size_t first = v.size() - 1;
  while (first > 0 && now - v[first - 1].first <= window_) first--;
  double dt = v.back().first - v[first].first;
  if (dt < 60) return -1;
  double d = v.back().second - v[first].second;
  return d <= 0 ? 0 : d / (dt / 60.0);
}

double eta_seconds(double remaining, double per_min) {
  if (remaining <= 0) return 0;
  if (per_min <= 0) return -1;
  return remaining / per_min * 60.0;
}

void annotate_rates(Json* manifests, RateTracker* rt, double t) {
  for (auto& m : manifests->arr()) {
    std::string key = m.get("name").str() + "|" + m.get("abi").str();
    rt->add(key, t, static_cast<double>(m.get("built").as_int()));
    double rate = rt->rate_per_min(key, t);
    double rem = static_cast<double>(m.get("ready").as_int() + m.get("running").as_int() + m.get("waiting").as_int());
    double eta = rate < 0 && rem > 0 ? -1 : eta_seconds(rem, rate);
    m["rate_per_min"] = rate < 0 ? Json() : Json(static_cast<double>(static_cast<long long>(rate * 10 + 0.5)) / 10.0);
    m["eta_s"] = eta < 0 ? Json() : Json(static_cast<long long>(eta));
  }
}

// ---- derived fields -------------------------------------------------------------------------------------------------------------------------
void summarize(Json* run) {
  std::map<std::string, std::map<std::string, long long>> sums;
  std::map<std::string, bool> eta_ok;
  std::map<std::string, long long> eta_max;
  std::map<std::string, bool> unfinished;
  for (const auto& m : run->get("manifests").arr()) {
    std::string g = m.get("gate").str("advisory");
    auto& s = sums[g];
    for (const char* k : {"targets", "built", "running", "ready", "failed", "blocked", "waiting"}) s[k] += m.get(k).as_int();
    long long rem = m.get("ready").as_int() + m.get("running").as_int() + m.get("waiting").as_int();
    if (!eta_ok.count(g)) eta_ok[g] = true;
    if (rem > 0) {
      unfinished[g] = true;
      if (m.get("eta_s").is_number()) eta_max[g] = std::max(eta_max[g], m.get("eta_s").as_int());
      else eta_ok[g] = false;
    }
  }
  Json gates = Json::object();
  for (const auto& kv : sums) {
    Json g = Json::object();
    for (const auto& k : kv.second) g[k.first] = k.second;
    g["done"] = !unfinished[kv.first];
    g["eta_s"] = unfinished[kv.first] ? (eta_ok[kv.first] ? Json(eta_max[kv.first]) : Json()) : Json(0);
    gates[kv.first] = g;
  }
  (*run)["gates"] = gates;
  if (run->get("stage").str() == "building") {
    bool blockers = false;
    for (const auto& kv : unfinished) if (kv.first == "blocking" && kv.second) blockers = true;
    (*run)["phase"] = blockers ? "blockers" : "advisory";
  } else if (run->has("phase")) {
    run->obj().erase("phase");
  }
}

// ---- the writer -----------------------------------------------------------------------------------------------------------------------------
std::string default_progress_dir() {
  const char* e = getenv("FARM_PROGRESS_DIR");
  if (e && *e) return e;
  const char* h = getenv("HOME");
  return std::string(h && *h ? h : ".") + "/.local/state/farmd/progress";
}

void Progress::open(std::vector<std::string> paths, Json base) {
  std::lock_guard<std::mutex> l(mu_);
  paths_ = std::move(paths);
  j_ = base.is_object() ? base : Json::object();
  j_["schema"] = kProgressSchema;
  if (!j_.has("stage")) j_["stage"] = "starting";
  j_["updated"] = static_cast<long long>(std::time(nullptr));
  if (!j_.has("started")) j_["started"] = j_.get("updated");
  if (!j_.has("stages")) j_["stages"] = Json::array();
  if (enabled()) write_locked();
}

void Progress::stage(const std::string& name, const std::string& detail) {
  std::lock_guard<std::mutex> l(mu_);
  if (!enabled()) return;
  bool same = !j_.get("stages").arr().empty() && j_.get("stages").arr().back().get("name").str() == name;
  if (!same) {
    Json s = Json::object();
    s["name"] = name; s["t"] = static_cast<long long>(std::time(nullptr));
    j_["stages"].push(s);
  }
  j_["stage"] = name;
  j_["detail"] = detail;
  write_locked();
}

void Progress::merge(const Json& fields) {
  std::lock_guard<std::mutex> l(mu_);
  if (!enabled()) return;
  for (const auto& kv : fields.obj()) j_[kv.first] = kv.second;
  write_locked();
}

Heartbeat::Heartbeat(Progress& p, double every_s) {
  th_ = std::thread([this, &p, every_s] {
    std::unique_lock<std::mutex> l(mu_);
    while (!cv_.wait_for(l, std::chrono::duration<double>(every_s), [this] { return stop_; })) p.merge(Json::object());
  });
}

Heartbeat::~Heartbeat() {
  { std::lock_guard<std::mutex> l(mu_); stop_ = true; }
  cv_.notify_all();
  th_.join();
}

Json Progress::snapshot() const {
  std::lock_guard<std::mutex> l(mu_);
  return j_;
}

Json fleet_body(const Json& snap) {
  Json b = Json::object();
  std::string stage = snap.get("stage").str();
  std::string state = "running";
  if (stage == "finished") state = snap.get("exit_status").as_int() == 0 ? "done" : "failed";
  else if (stage == "failed") state = "failed";
  else if (stage == "interrupted") state = "cancelled";
  b["state"] = state;
  const std::string component = snap.get("component").str();
  b["title"] = component.empty() ? snap.get("command").str("build") + " " + snap.get("commit").str().substr(0, 12) : "build: " + component;
  b["kind"] = component.empty() ? "release" : "component";
  if (snap.get("started").is_number()) b["started"] = snap.get("started");
  b["note"] = snap.get("detail").str();
  std::map<std::string, std::array<long long, 4>> abis;   // total, done, running, failed
  for (const auto& m : snap.get("manifests").arr()) {
    auto& a = abis[m.get("abi").str("all")];
    a[0] += m.get("targets").as_int(); a[1] += m.get("built").as_int(); a[2] += m.get("running").as_int(); a[3] += m.get("failed").as_int();
  }
  Json ab = Json::object();
  for (const auto& kv : abis) {
    Json x = Json::object();
    x["total"] = kv.second[0]; x["done"] = kv.second[1]; x["running"] = kv.second[2]; x["failed_count"] = kv.second[3];
    ab[kv.first] = x;
  }
  if (!ab.obj().empty()) b["abis"] = ab;
  Json failed = Json::array();
  for (const auto& f : snap.get("failed_roots").arr()) {
    if (failed.arr().size() >= 200) break;
    std::string l = f.get("label").str();
    if (!l.empty()) failed.push((f.get("abi").is_string() ? f.get("abi").str() + ": " : std::string()) + l);
  }
  b["failed"] = failed;
  return b;
}

void Progress::set_fleet(const std::string& url, const std::string& token_file) {
  std::lock_guard<std::mutex> l(mu_);
  fleet_url_ = url; fleet_token_file_ = token_file;
}

void Progress::write_locked() {
  if (!fleet_url_.empty()) {   // the fleet service: best effort, off the run's thread, throttled (a stage change or the end goes at once)
    static std::atomic<bool> inflight{false};
    double now = static_cast<double>(std::time(nullptr));
    std::string stage = j_.get("stage").str();
    bool final_stage = stage == "finished" || stage == "failed" || stage == "interrupted";
    if ((final_stage || stage != fleet_stage_ || now - fleet_last_ >= 5) && !inflight.exchange(true)) {
      fleet_stage_ = stage; fleet_last_ = now;
      std::string url = fleet_url_, tokf = fleet_token_file_, run = j_.get("run_id").str(), body = fleet_body(j_).dump();
      std::thread([url, tokf, run, body] {
        std::map<std::string, std::string> h{{"Content-Type", "application/json"}};
        if (!tokf.empty()) { std::ifstream f(tokf); std::string t; std::getline(f, t); if (!t.empty()) h["Authorization"] = "Bearer " + t; }
        Response r; std::string err;
        http_request(url, "POST", "/v1/builds/" + url_encode(run), h, body, &r, &err, 3);
        inflight = false;
      }).detach();
    }
  }

  j_["updated"] = static_cast<long long>(std::time(nullptr));
  summarize(&j_);
  std::string text = j_.dump() + "\n";
  dposix::WriteOptions wopt;
  wopt.fsync_file = false;
  for (const auto& p : paths_) {
    std::error_code ec;
    fs::create_directories(fs::path(p).parent_path(), ec);
    (void)dposix::write_file_atomic(p, text, wopt);
  }
}

// ---- reading --------------------------------------------------------------------------------------------------------------------------------
namespace {

std::string read_tail(const std::string& path, size_t max_bytes, double* mtime) {
  struct stat st;
  if (stat(path.c_str(), &st) != 0 || !S_ISREG(st.st_mode)) return "";
  if (mtime) *mtime = static_cast<double>(st.st_mtime);
  std::ifstream f(path, std::ios::binary);
  if (!f) return "";
  size_t size = static_cast<size_t>(st.st_size);
  bool cut = size > max_bytes;
  if (cut) f.seekg(static_cast<std::streamoff>(size - max_bytes));
  std::string s((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
  if (cut) { size_t nl = s.find('\n'); s = nl == std::string::npos ? "" : s.substr(nl + 1); }
  return s;
}

long long num(const std::smatch& m, size_t i) { return atoll(m[i].str().c_str()); }

Json failed_roots_of(const Json& report) {
  Json out = Json::array();
  std::set<std::string> seen;
  for (const auto& m : report.get("manifests").arr())
    for (const auto& ak : m.get("abis").obj())
      for (const auto& f : ak.second.get("failed").arr()) {
        if (!seen.insert(ak.first + "|" + f.get("label").str()).second) continue;
        Json r = Json::object();
        r["abi"] = ak.first; r["label"] = f.get("label").str(); r["worker"] = f.get("worker").str(); r["task"] = f.get("task").str();
        r["blocks"] = f.get("blocks").as_int();
        r["examples"] = f.get("blocked_examples");
        if (f.has("note")) r["note"] = f.get("note");
        out.push(r);
      }
  return out;
}

}  // namespace

Json parse_release_err(const std::string& text, const std::string& report_json, double interval, double mtime, const std::string& run_id) {
  static const std::regex graph_line(R"(^(\S+)\s+(blocking|advisory)\s+\[(\w+)\] ready (\d+), running (\d+), built (\d+)/(\d+), failed (\d+), blocked (\d+), waiting (\d+); workers up (\d+)(.*)$)");
  static const std::regex flat_line(R"(^(\S+)\s+(blocking|advisory)\s+\[(\w+)\] built (\d+)/(\d+) labels, (\d+) failed, (\d+) skipped, (\d+) running, (\d+) queued; workers up (\d+)(.*)$)");
  static const std::regex par_line(R"(^parallelism \[(\w+)\]: (\d+) chunks running \((\d+) nodes\), (\d+) ready nodes for (\d+) free slots.*?, (\d+) waiting on dependencies; cores busy (\d+) of (\d+))");
  static const std::regex up_line(R"(^workers up: (\d+) of (\d+))");
  struct Row { std::string name, gate, abi; long long targets = 0, built = 0, running = 0, ready = 0, failed = 0, blocked = 0, waiting = 0; };
  struct Sample { int block; std::string key; long long built; };
  std::map<std::string, Row> rows;
  std::vector<std::string> order;
  std::vector<Sample> samples;
  Json par = Json::object();
  long long up = -1, total = -1;
  std::string stage = "starting", detail, excluded_text;
  bool resumed = false;
  int block = -1;
  std::set<std::string> in_block;
  std::istringstream in(text);
  std::string line;
  std::smatch m;
  while (std::getline(in, line)) {
    Row r;
    std::string ex_here;
    bool is_row = false;
    if (std::regex_match(line, m, graph_line)) {
      r.name = m[1]; r.gate = m[2]; r.abi = m[3];
      r.ready = num(m, 4); r.running = num(m, 5); r.built = num(m, 6); r.targets = num(m, 7); r.failed = num(m, 8); r.blocked = num(m, 9); r.waiting = num(m, 10);
      up = num(m, 11); ex_here = m[12];
      is_row = true;
    } else if (std::regex_match(line, m, flat_line)) {
      r.name = m[1]; r.gate = m[2]; r.abi = m[3];
      r.built = num(m, 4); r.targets = num(m, 5); r.failed = num(m, 6); r.blocked = num(m, 7); r.running = num(m, 8); r.waiting = num(m, 9);
      up = num(m, 10); ex_here = m[11];
      is_row = true;
    }
    if (is_row) {
      std::string key = r.name + "|" + r.abi;
      if (!in_block.insert(key).second) { block++; in_block.clear(); in_block.insert(key); excluded_text.clear(); }
      if (!ex_here.empty()) excluded_text = ex_here;
      if (block < 0) block = 0;
      if (!rows.count(key)) order.push_back(key);
      rows[key] = r;
      samples.push_back({block, key, r.built});
      stage = "building"; detail.clear();
    } else if (std::regex_search(line, m, par_line)) {
      Json p = Json::object();
      p["chunks_running"] = num(m, 2); p["running_nodes"] = num(m, 3); p["ready_width"] = num(m, 4); p["free_slots"] = num(m, 5);
      p["waiting"] = num(m, 6); p["cores_busy"] = num(m, 7); p["cores_total"] = num(m, 8);
      par[m[1].str()] = p;
    } else if (std::regex_search(line, m, up_line)) {
      up = num(m, 1); total = num(m, 2);
    } else if (stage != "building") {
      if (line.rfind("gc ", 0) == 0) { stage = "gc"; detail = line.substr(0, 120); }
      else if (line.rfind("published ", 0) == 0 || line.find("shard sync") != std::string::npos || line.rfind("excluded:", 0) == 0) { stage = "sync"; detail = line.substr(0, 120); }
      else if (line.rfind("graph", 0) == 0) { stage = "graph"; detail = line.substr(0, 120); }
      else if (line.rfind("resume:", 0) == 0) resumed = true;
    }
  }
  Json run = Json::object();
  run["schema"] = kProgressSchema;
  run["run_id"] = run_id;
  run["source_kind"] = "release.err";
  run["resumed"] = resumed;
  run["updated"] = static_cast<long long>(mtime);
  run["stage"] = stage;
  if (!detail.empty()) run["detail"] = detail;
  Json w = Json::object();
  if (up >= 0) w["up"] = up;
  if (total >= 0) w["total"] = total;
  if (!excluded_text.empty()) w["excluded_text"] = excluded_text.rfind("; excluded: ", 0) == 0 ? excluded_text.substr(12) : excluded_text;
  run["workers"] = w;
  RateTracker rt;
  int nblocks = block + 1;
  for (const auto& s : samples) rt.add(s.key, mtime - (nblocks - 1 - s.block) * interval, static_cast<double>(s.built));
  Json ms = Json::array();
  for (const auto& key : order) {
    const Row& r = rows[key];
    Json j = Json::object();
    j["name"] = r.name; j["gate"] = r.gate; j["abi"] = r.abi; j["targets"] = r.targets; j["built"] = r.built; j["running"] = r.running; j["ready"] = r.ready;
    j["failed"] = r.failed; j["blocked"] = r.blocked; j["waiting"] = r.waiting;
    ms.push(j);
  }
  if (nblocks > 0) annotate_rates(&ms, &rt, mtime);
  run["manifests"] = ms;
  run["parallelism"] = par;
  Json rep;
  std::string perr;
  if (!report_json.empty() && Json::parse(report_json, &rep, &perr) && rep.is_object()) {
    run["failed_roots"] = failed_roots_of(rep);
    run["commit"] = rep.get("commit");
    run["command"] = rep.get("command");
    if (rep.get("complete").as_bool()) {
      long long rc = rep.get("exit_status").as_int();
      run["stage"] = rep.get("interrupted").as_bool() ? "interrupted" : (rc == 0 || rc == 3) ? "finished" : "failed";
      run["exit_status"] = rc;
    }
  }
  summarize(&run);
  return run;
}

Json load_progress(const FeedOptions& o, double now) {
  std::vector<std::pair<Json, std::string>> found;   // snapshot, source
  auto take_json = [&](const std::string& path) {
    std::string text = read_tail(path, 4 << 20, nullptr);
    Json j;
    std::string err;
    if (text.empty() || !Json::parse(text, &j, &err) || !j.is_object() || j.get("schema").str().rfind("daemonarchy-progress/", 0) != 0) return;
    found.emplace_back(j, path);
  };
  auto take_err = [&](const std::string& path) {
    double mt = 0;
    std::string text = read_tail(path, 2 << 20, &mt);
    if (text.empty()) return;
    std::string dir = fs::path(path).parent_path().string();
    double rmt = 0;
    std::string rep = read_tail(dir + "/release.json", 16 << 20, &rmt);
    std::string id = fs::path(dir).filename().string();
    Json j = parse_release_err(text, rep, o.err_interval, mt, id.empty() ? "release" : id);
    if (j.get("manifests").arr().empty() && j.get("stage").str() == "starting") return;
    found.emplace_back(j, path);
  };
  for (const auto& d : o.dirs) {
    std::error_code ec;
    for (fs::directory_iterator it(d, ec), end; !ec && it != end; it.increment(ec)) {
      std::string n = it->path().filename().string();
      if (n.size() > 5 && n.compare(n.size() - 5, 5, ".json") == 0) take_json(it->path().string());
    }
  }
  for (const auto& f : o.files) {
    std::error_code ec;
    if (fs::is_directory(f, ec)) {
      if (fs::exists(f + "/release.progress.json", ec)) take_json(f + "/release.progress.json");
      else take_err(f + "/release.err");
    } else if (f.size() > 4 && f.compare(f.size() - 4, 4, ".err") == 0) take_err(f);
    else take_json(f);
  }
  Json runs = Json::array();
  std::map<std::string, size_t> best;   // run_id -> index in `found`: the most recently updated wins
  for (size_t i = 0; i < found.size(); i++) {
    std::string id = found[i].first.get("run_id").str();
    auto it = best.find(id);
    if (it == best.end() || found[i].first.get("updated").as_double() > found[it->second].first.get("updated").as_double()) best[id] = i;
  }
  std::vector<Json> keep;
  for (const auto& kv : best) {
    Json j = found[kv.second].first;
    j["source"] = found[kv.second].second;
    std::string st = j.get("stage").str();
    bool terminal = st == "finished" || st == "failed" || st == "interrupted";
    double age = std::max(0.0, now - j.get("updated").as_double());
    bool stale = !terminal && age > o.stale_after;
    if (terminal ? age > o.keep_finished : age > o.keep_stale) continue;
    j["age_s"] = static_cast<long long>(age);
    j["stale"] = stale;
    j["live"] = !terminal && !stale;
    j["terminal"] = terminal;
    keep.push_back(j);
  }
  std::sort(keep.begin(), keep.end(), [](const Json& a, const Json& b) { return a.get("updated").as_double() > b.get("updated").as_double(); });
  for (auto& j : keep) runs.push(j);
  Json out = Json::object();
  out["schema"] = "daemonarchy-progress-feed/1";
  out["now"] = static_cast<long long>(now);
  out["runs"] = runs;
  return out;
}

}  // namespace release
}  // namespace drv
}  // namespace farmd
