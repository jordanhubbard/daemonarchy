// SPDX-License-Identifier: BSD-2-Clause
#include "srcsync_service.hpp"

#include <functional>

#include "farm.hpp"
#include "mesh.hpp"
#include "srcsync.hpp"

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

Json SrcService::start(const std::string& kind, const std::string& key, std::function<Json(const std::function<void(const std::string&)>&)> work) {
  std::lock_guard<std::mutex> l(mu_);
  for (const auto& kv : jobs_)
    if (kv.second->key == key && kv.second->state == "running") return view(*kv.second);   // the same work is already going on
  auto job = std::make_shared<Job>();
  job->n = ++seq_;
  job->id = "s" + std::to_string(job->n);
  job->kind = kind;
  job->key = key;
  jobs_[job->id] = job;
  while (jobs_.size() > 32) {   // keep the last few finished jobs for polling clients, forget the oldest
    auto oldest = jobs_.end();
    for (auto it = jobs_.begin(); it != jobs_.end(); ++it)
      if (it->second->state != "running" && (oldest == jobs_.end() || it->second->n < oldest->second->n)) oldest = it;
    if (oldest == jobs_.end()) break;
    jobs_.erase(oldest);
  }
  threads_.emplace_back([this, job, work] {
    auto say = [this, job](const std::string& m) { std::lock_guard<std::mutex> g(mu_); if (job->log.size() < 200) job->log.push_back(m); };
    Json result;
    std::string error;
    try { result = work(say); } catch (const std::exception& e) { error = e.what(); if (error.empty()) error = "failed"; }
    std::lock_guard<std::mutex> g(mu_);
    job->result = result;
    job->error = error;
    job->state = error.empty() ? "done" : "failed";
  });
  return view(*job);
}

Json SrcService::assemble(const Json& body) {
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
      for (const auto& kv : mesh->src_holders(b).get("holders").obj()) for (const auto& h : kv.second.arr()) out[kv.first].push_back(h.str());
      return out;
    };
  Json manifest = body.get("manifest");
  return start("assemble", "assemble:" + o.dest, [o, manifest, stop = &stopping_](const std::function<void(const std::string&)>& say) mutable {
    o.log = say;
    o.cancelled = [stop] { return stop->load(); };
    return srcsync::fetch(manifest, o);
  });
}

Json SrcService::gc(const Json& body) {
  srcsync::GcOptions o;
  o.farm_dir = need_path(body, "farm_dir");
  o.cache = body.has("cache") ? need_path(body, "cache") : farm_.config().mesh.src_dir;
  if (o.cache.empty()) throw ApiError{400, "bad_request", "no shard cache: pass 'cache' or configure mesh.src_dir"};
  o.keep = static_cast<int>(std::max<long long>(0, body.get("keep").as_int(2)));
  o.min_age = body.get("min_age").as_int(1800);
  Farm* farm = &farm_;
  return start("gc", "gc:" + o.farm_dir, [o, farm, stop = &stopping_](const std::function<void(const std::string&)>& say) mutable {
    Client admin;   // this node's own view of its tasks
    Json tasks = Json::object();
    Json all = Json::array();
    for (const char* st : {"running", "queued"}) for (const auto& t : farm->list(admin, st, "", 1000).get("tasks").arr()) all.push(t);
    tasks["tasks"] = all;
    o.busy = srcsync::busy_trees(o.farm_dir, tasks);
    o.log = say;
    o.cancelled = [stop] { return stop->load(); };
    return srcsync::gc(o);
  });
}

Json SrcService::job(const std::string& id) {
  std::lock_guard<std::mutex> l(mu_);
  auto it = jobs_.find(id);
  if (it == jobs_.end()) throw ApiError{404, "not_found", "no such srcsync job"};
  return view(*it->second);
}

}  // namespace farmd
