// SPDX-License-Identifier: BSD-2-Clause
#include "srcsync_service.hpp"

#include <dirent.h>
#include <stdio.h>
#include <unistd.h>

#include <fstream>
#include <functional>
#include <sstream>

#include "farm.hpp"
#include "mesh.hpp"
#include "sha256.hpp"
#include "srcsync.hpp"
#include "system/common/posix.hpp"

namespace farmd {
namespace {

// Paths come from a client that may submit tasks (which can run any command), but a bad request should still fail cleanly, not remove or fill the
// wrong place: absolute, no ".." component.
bool safe_abs(const std::string& p) {
  if (p.size() < 2 || p[0] != '/') return false;
  size_t i = 0;
  while (i <= p.size()) {
    size_t j = p.find('/', i);
    if (j == std::string::npos) j = p.size();
    if (p.substr(i, j - i) == "..") return false;
    i = j + 1;
  }
  return true;
}

std::string need_path(const Json& b, const char* k) {
  std::string p = b.get(k).str();
  if (!safe_abs(p)) throw ApiError{400, "bad_request", std::string("'") + k + "' must be an absolute path without '..'"};
  return p;
}

}  // namespace

SrcService::~SrcService() {
  stopping_ = true;   // the jobs stop between shards
  std::vector<std::thread> ts;
  { std::lock_guard<std::mutex> l(mu_); ts.swap(threads_); }
  for (auto& t : ts) if (t.joinable()) t.join();
}

Json SrcService::view(const Job& j) {
  Json o = Json::object();
  o["id"] = j.id; o["kind"] = j.kind; o["state"] = j.state;
  if (j.state == "done") o["result"] = j.result;
  if (j.state == "failed") o["error"] = j.error;
  Json l = Json::array();
  for (const auto& s : j.log) l.push(Json(s));
  o["log"] = l;
  return o;
}

SrcService::SrcService(Farm& farm) : farm_(farm), dir_(farm.config().state_dir + "/srcsync") {
  if (farm.config().state_dir.empty()) return;
  srcsync::mkdir_p(dir_);
  std::vector<std::string> names;
  if (DIR* d = opendir(dir_.c_str())) {
    while (struct dirent* e = readdir(d)) { std::string n = e->d_name; if (n.size() > 5 && n.compare(n.size() - 5, 5, ".json") == 0) names.push_back(n); }
    closedir(d);
  }
  for (const auto& n : names) {
    std::ifstream f(dir_ + "/" + n);
    std::stringstream ss;
    ss << f.rdbuf();
    Json j;
    std::string err;
    if (!Json::parse(ss.str(), &j, &err) || !j.is_object()) continue;
    auto job = std::make_shared<Job>();
    job->id = j.get("id").str(); job->kind = j.get("kind").str(); job->state = j.get("state").str(); job->error = j.get("error").str();
    job->result = j.get("result"); job->request = j.get("request");
    job->resumed = static_cast<int>(j.get("resumed").as_int()); job->clean = j.get("clean").as_bool();
    job->n = atoll(job->id.c_str() + (job->id.empty() ? 0 : 1));
    for (const auto& l : j.get("log").arr()) job->log.push_back(l.str());
    seq_ = std::max(seq_, job->n);
    jobs_[job->id] = job;
  }
  std::vector<std::shared_ptr<Job>> again;
  for (const auto& kv : jobs_) if (kv.second->state == "running") again.push_back(kv.second);
  for (const auto& job : again) {
    jobs_.erase(job->id);
    if (!job->clean && job->resumed >= 1) {   // it was run again after the last crash and the process died under it once more
      job->state = "failed";
      job->error = "crashed during " + job->kind + " (" + std::to_string(job->resumed + 1) + " restarts)";
      job->log.push_back(job->error);
      jobs_[job->id] = job;
      record(*job);
      continue;
    }
    try { start(job->kind, job->request, job->id, job->clean ? job->resumed : job->resumed + 1); }
    catch (const std::exception& e) {   // the record cannot be run again: say so, keep it for the poller
      job->state = "failed"; job->error = std::string("farmd restarted while the job was running and it cannot be resumed: ") + e.what();
      jobs_[job->id] = job;
      record(*job);
    }
  }
}

void SrcService::record(const Job& j) {
  if (dir_.empty() || farm_.config().state_dir.empty()) return;
  Json o = Json::object();
  o["id"] = j.id; o["kind"] = j.kind; o["state"] = j.state; o["error"] = j.error; o["result"] = j.result; o["request"] = j.request;
  o["resumed"] = j.resumed; o["clean"] = j.clean;
  Json l = Json::array();
  for (const auto& s : j.log) l.push(Json(s));
  o["log"] = l;
  std::string f = dir_ + "/" + j.id + ".json";
  dposix::WriteOptions wopt;
  wopt.fsync_file = false;
  (void)dposix::write_file_atomic(f, o.dump(), wopt);
}

Json SrcService::start(const std::string& kind, const Json& body, const std::string& forced_id, int resumed) {
  std::string key;
  Work work = make_work(kind, body, &key);
  std::lock_guard<std::mutex> l(mu_);
  for (const auto& kv : jobs_)
    if (kv.second->key == key && kv.second->state == "running") return view(*kv.second);   // the same work is already going on
  auto job = std::make_shared<Job>();
  if (forced_id.empty()) { job->n = ++seq_; job->id = "s" + std::to_string(job->n); }
  else { job->id = forced_id; job->n = atoll(forced_id.c_str() + 1); }
  job->kind = kind;
  job->key = key;
  job->request = body;
  job->resumed = resumed;
  jobs_[job->id] = job;
  while (jobs_.size() > 32) {   // keep the last few finished jobs for polling clients, forget the oldest
    auto oldest = jobs_.end();
    for (auto it = jobs_.begin(); it != jobs_.end(); ++it)
      if (it->second->state != "running" && (oldest == jobs_.end() || it->second->n < oldest->second->n)) oldest = it;
    if (oldest == jobs_.end()) break;
    unlink((dir_ + "/" + oldest->second->id + ".json").c_str());
    jobs_.erase(oldest);
  }
  record(*job);
  threads_.emplace_back([this, job, work] {
    auto say = [this, job](const std::string& m) { std::lock_guard<std::mutex> g(mu_); if (job->log.size() < 200) job->log.push_back(m); };
    say("started");
    Json result;
    std::string error;
    try { result = work(say); }
    catch (const std::exception& e) { error = e.what(); if (error.empty()) error = "failed"; }
    catch (...) { error = "failed with an unknown exception"; }
    std::lock_guard<std::mutex> g(mu_);
    job->result = result;
    job->error = error;
    job->state = error.empty() ? "done" : "failed";
    if (stopping_ && !error.empty()) { job->state = "running"; job->error.clear(); job->clean = true; }   // stopped by farmd shutting down: the next farmd runs it again
    record(*job);
  });
  return view(*job);
}

SrcService::Work SrcService::make_work(const std::string& kind, const Json& body, std::string* key) {
  if (kind == "gc") {
    srcsync::GcOptions o;
    o.farm_dir = need_path(body, "farm_dir");
    o.cache = body.has("cache") ? need_path(body, "cache") : farm_.config().mesh.src_dir;
    if (o.cache.empty()) throw ApiError{400, "bad_request", "no shard cache: pass 'cache' or configure mesh.src_dir"};
    o.keep = static_cast<int>(std::max<long long>(0, body.get("keep").as_int(2)));
    o.min_age = body.get("min_age").as_int(1800);
    *key = "gc:" + o.farm_dir;
    Farm* farm = &farm_;
    return [o, farm, stop = &stopping_](const std::function<void(const std::string&)>& say) mutable {
      Client admin;   // this node's own view of its tasks
      Json tasks = Json::object();
      Json all = Json::array();
      for (const char* st : {"running", "queued"}) {
        Json listed = farm->list(admin, st, "", 1000);   // a named value: a range-for over listed.get(..) of a temporary reads freed memory
        for (const auto& t : listed.get("tasks").arr()) {
          all.push(t);
          for (const auto& a : t.get("args").arr()) o.task_args.push_back(a.str());
        }
      }
      tasks["tasks"] = all;
      o.busy = srcsync::busy_trees(o.farm_dir, tasks);
      o.log = say;
      o.cancelled = [stop] { return stop->load(); };
      return srcsync::gc(o);
    };
  }
  if (!body.get("manifest").is_object() || !body.get("manifest").get("shards").is_array()) throw ApiError{400, "bad_request", "'manifest' with a 'shards' list is required"};
  srcsync::FetchOptions o;
  o.dest = need_path(body, "tree");
  if (body.has("base") && !body.get("base").str().empty()) o.base = need_path(body, "base");
  if (body.has("cache")) o.cache = need_path(body, "cache");
  else if (!farm_.config().mesh.src_dir.empty()) o.cache = farm_.config().mesh.src_dir;
  else throw ApiError{400, "bad_request", "no shard cache: pass 'cache' or configure mesh.src_dir"};
  if (body.has("jobs")) o.jobs = static_cast<int>(std::max<long long>(1, std::min<long long>(32, body.get("jobs").as_int(8))));
  for (const auto& m : body.get("mesh").arr()) if (!m.str().empty()) o.mesh.push_back(m.str());
  Mesh* mesh = farm_.mesh();
  if (mesh)   // this node's own table of who holds what: no round trip
    o.holders = [mesh](const std::set<std::string>& shas) {
      Json b = Json::object(), l = Json::array();
      for (const auto& s : shas) l.push(Json(s));
      b["sha"] = l;
      std::map<std::string, std::vector<std::string>> out;
      Json answer = mesh->src_holders(b);   // a named value, see the gc job
      for (const auto& kv : answer.get("holders").obj()) for (const auto& h : kv.second.arr()) out[kv.first].push_back(h.str());
      return out;
    };
  for (const auto& p : body.get("only").arr()) if (!p.str().empty()) o.only.insert(p.str());
  o.extend = body.get("extend").as_bool(false);
  *key = "assemble:" + o.dest;
  if (!o.only.empty() || o.extend) {   // an on-demand call is a different job from the full one (and from one that wants other shards) for the same tree
    std::string names;
    for (const auto& p : o.only) names += p + "\n";
    *key += std::string(o.extend ? ":extend:" : ":only:") + sha256_hex(names);
  }
  Json manifest = body.get("manifest");
  return [o, manifest, stop = &stopping_](const std::function<void(const std::string&)>& say) mutable {
    o.log = say;
    o.cancelled = [stop] { return stop->load(); };
    return srcsync::fetch(manifest, o);
  };
}

Json SrcService::assemble(const Json& body) { return start("assemble", body); }
Json SrcService::gc(const Json& body) { return start("gc", body); }

Json SrcService::job(const std::string& id) {
  std::lock_guard<std::mutex> l(mu_);
  auto it = jobs_.find(id);
  if (it == jobs_.end()) throw ApiError{404, "not_found", "no such srcsync job"};
  return view(*it->second);
}

}  // namespace farmd
