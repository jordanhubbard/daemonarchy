// SPDX-License-Identifier: BSD-2-Clause
// The worker half of source shard distribution inside farmd (docs/source-shards.md): "assemble tree T from manifest M" and "drop old trees".
// Both take minutes on a real tree, so each is a job: POST returns its id at once and GET /v1/srcsync/jobs/<id> reports it. A repeated request for
// the tree already being assembled answers with that job. The work is srcsync::fetch and srcsync::gc; what this adds is the node's own mesh
// holder table (asked before any other source) and the node's own task list (a tree a running or queued task builds in is never removed).
#pragma once
#include <atomic>
#include <functional>
#include <vector>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>

#include "json.hpp"

namespace farmd {

class Farm;

class SrcService {
 public:
  // Jobs are recorded under <state_dir>/srcsync. One found running after an orderly shutdown is run again under its id (the cache keeps what was
  // fetched, so it goes on). One found running after a crash is run again once; if the process dies under it again it is marked failed, so a job
  // that kills farmd cannot make it crash for ever.
  explicit SrcService(Farm& farm);
  ~SrcService();
  // Body {manifest (with per-shard "urls"), tree, base?, cache?, mesh?:[endpoint], jobs?}. Throws ApiError (400 for a bad request).
  Json assemble(const Json& body);
  // Body {farm_dir, cache?, keep?, min_age?}.
  Json gc(const Json& body);
  // {id, kind, state: running|done|failed, result?, error?, log:[...]}; throws ApiError 404.
  Json job(const std::string& id);

 private:
  struct Job {
    std::string id, kind, key, state = "running", error;
    long long n = 0;
    int resumed = 0;       // times farmd found this job running after a crash and ran it again
    bool clean = false;    // stopped by an orderly farmd shutdown (not a crash)
    Json request;
    Json result;
    std::vector<std::string> log;
  };
  using Work = std::function<Json(const std::function<void(const std::string&)>&)>;
  Work make_work(const std::string& kind, const Json& body, std::string* key);   // throws ApiError
  Json start(const std::string& kind, const Json& body, const std::string& forced_id = "", int resumed = 0);
  void record(const Job& j);                                                       // under mu_
  Json view(const Job& j);
  Farm& farm_;
  std::string dir_;
  std::mutex mu_;
  std::map<std::string, std::shared_ptr<Job>> jobs_;
  std::vector<std::thread> threads_;
  long long seq_ = 0;
  std::atomic<bool> stopping_{false};
};

}  // namespace farmd
