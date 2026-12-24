// SPDX-License-Identifier: BSD-2-Clause
// A job on the farm that survives the loss of its worker: place it, watch it, and when its worker is lost (unreachable past a deadline,
// or restarted and the task gone) submit it again on an eligible worker, recording the attempt, the cause and the chain.
// Never retried: a job that was cancelled, or that ran andstring state;               // succeeded | failed (the program's own exit status, a limit). Bounded by the retry budget.
#pragma once
#include <functional>
#include <string>
#include <vector>

#include "fleet.hpp"
#include "json.hpp"

namespace farmd {

struct Attempt;

struct RetryOptions {
  int retries = 2;                 // extra attempts after the first
  double unreachable_after = 30;   // seconds without an answer before the worker counts as lost
  double poll = 1;                 // seconds between looks
  double min_interval = 1;         // seconds between one attempt being given up and the next being submitted
  double give_up_after = 0;        // seconds to wait for an eligible worker (0: forever)
  bool fence = true;               // give each attempt a lease and renew it while watching: a worker that is partitioned (not dead) kills the
                                   // attempt itself when the lease runs out, so the job is never running on two workers at once
  int lease_seconds = 0;           // 0: ceil(unreachable_after), at least 3 polls; keep unreachable_after at 3 polls or more
  // Mesh support: a job owned by a mesh node is checkpointed and can be taken over by another node.
  int resume_n = 0;                // resume attempt N on resume_worker as resume_id instead of placing and submitting it again
  std::string resume_worker, resume_id;
  std::function<void(const Attempt&)> on_attempt;   // an attempt was placed (state empty) or lost (state "lost", cause set)
  std::function<bool()> still_owner;                        // false: another node took the job over; stop without touching the attempt
};

struct Attempt {
  int n = 0;
  std::string worker, id;          // the node and the task there
  std::string cause;               // why the attempt was given up: "unreachable", "node-restart", "node-stopped", "lease-expired"; empty for the last one
  std::string state;               // the state when it ended: succeeded, failed, cancelled, lost
};

struct JobResult {
  std::string state;               // succeeded | failed | cancelled | retries-exhausted | gave-up | refused | superseded
  int exit_code = -1;
  std::string reason;              // for refused / gave-up: what the last refusal or the waiting reason was
  std::vector<Attempt> attempts;
};

// spec: {kind, args, priority?, labels?}; key names the logical job (request ids are KEY-a1, KEY-a2, ...; label job=KEY).
// on_event receives one operator line per transition. Eligibility is rank_workers() with `place` (arch, exclusions, disk).
JobResult run_job_with_retries(const Fleet& fleet, const PlaceOptions& place, const Json& spec, const std::string& key,
                               const RetryOptions& opt, const std::function<void(const std::string&)>& on_event);

// The chain of a logical job across the registry: every task labelled job=KEY, oldest first, as {worker, task}.
Json job_chain(const Fleet& fleet, const std::string& key);

}  // namespace farmd
