// SPDX-License-Identifier: BSD-2-Clause
// The fleet registry and its aggregation: one snapshot of every registered farmd, and the fleet web page server.
#pragma once
#include <string>
#include <vector>

#include "http.hpp"
#include "json.hpp"

namespace farmd {

struct WorkerEntry {
  std::string name, endpoint, token_file;  // token_file is optional; the token itself is never in the registry
  std::string note;                        // shown for an unreachable worker ("not on farmd yet"); never an endpoint or credential
};

class Fleet {
 public:
  // Registry: JSON or Lua file returning {workers = { {name=, endpoint=, token_file=}, ... }}.
  bool load(const std::string& path, std::string* err);
  void add(const WorkerEntry& w) { workers_.push_back(w); }
  void set_workers(std::vector<WorkerEntry> w) { workers_ = std::move(w); }
  const std::vector<WorkerEntry>& workers() const { return workers_; }

  // Queries every worker in parallel (short timeouts). An unreachable or refusing worker appears with
  // "reachable": false and an "error"; it never fails the snapshot.
  Json snapshot(int timeout_s = 3) const;

  // One worker in detail (capabilities, running, queued and recent finished tasks); {"error":...} when unknown.
  Json worker_detail(const std::string& name, int timeout_s = 3) const;

  // cancel (needs id), drain, undrain on one worker. Returns {"ok":bool,...}.
  Json action(const std::string& worker, const std::string& op, const std::string& id) const;

  // HTTP handler for `farmctl fleet serve`: GET / (page), GET /api/fleet, POST /api/fleet/action (only with controls).
  Response handle(const Request& rq) const;
  bool controls = false;
  std::string controls_token;   // when set, actions need `Authorization: Bearer <token>`
  std::string title = "farm fleet";
  std::vector<std::string> caches;   // shared Bazel cache URLs (bazel-remote); shown with their disk and S3-tier use on the fleet page

 private:
  std::vector<WorkerEntry> workers_;
};

}  // namespace farmd

namespace farmd {
// Least-loaded placement. rank_workers() works on a Fleet::snapshot() (so tests can feed fake status).
struct PlaceOptions {
  std::string arch;                    // "", "amd64" or "aarch64" (x86_64 and arm64 are accepted as spellings)
  std::vector<std::string> exclude;    // worker names never chosen
  long long min_disk_free = 20LL << 30;  // bytes; a worker that reports less free disk is skipped
};
struct Candidate {
  std::string name;
  long long free_slots = 0;            // max_running - running - queued; may be negative when jobs wait
  double cpu = 0, mem = 0;
};
// Best first: more free slots, then lower cpu, then lower mem, then name. Skipped workers (unreachable, draining,
// not accepting, backlog full, wrong arch, excluded, low disk) are described in *skipped as "NAME: reason".
std::vector<Candidate> rank_workers(const Json& snapshot, const PlaceOptions& opt, std::vector<std::string>* skipped);
std::string normalize_arch(const std::string& a);
// Task arguments and label values as shown on the pages: anything that looks like a credential is replaced by ***.
std::string redact_arg(const std::string& arg, const std::string& previous);
}  // namespace farmd
