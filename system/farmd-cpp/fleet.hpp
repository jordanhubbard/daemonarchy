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

 private:
  std::vector<WorkerEntry> workers_;
};

}  // namespace farmd

namespace farmd {
// Task arguments and label values as shown on the pages: anything that looks like a credential is replaced by ***.
std::string redact_arg(const std::string& arg, const std::string& previous);
}  // namespace farmd
