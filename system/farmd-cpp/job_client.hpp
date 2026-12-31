// SPDX-License-Identifier: BSD-2-Clause
// Durable jobs from the client side. A job submitted through the mesh (POST /v1/mesh/jobs) has a key that is the same for every attempt; its record is
// replicated, so the job outlives the worker that runs it and the node that owns it. This is the other half of docs/roadmap/farm-mesh.md: the way
// `farmctl task submit` finds, follows and cancels a job by its key, on whichever worker holds the current attempt.
#pragma once
#include <string>
#include <vector>

#include "client.hpp"

namespace farmd {

// A task id as farmd makes them ("<digits>-<hex>"); any other name is a job key.
bool looks_like_task_id(const std::string& s);
// A job in one of these states will not change again.
bool job_terminal(const std::string& state);
// The JobExit (client.hpp) a terminal job state maps to: succeeded 0, cancelled 130, everything else 6.
int job_exit(const std::string& state);
// "job-<unix time>-<8 hex>": unique enough to be a mesh key without asking anyone.
std::string new_job_key();

class DurableJobs {
 public:
  // `entry` is the node the caller talks to; the other members of its mesh are learned from it and used when it stops answering.
  explicit DurableJobs(const FarmClient& entry) : entry_(entry) {}

  // True when the entry node is in a mesh (it answers /v1/mesh/members).
  bool available();
  Reply submit(const Json& spec, const std::string& key, int retries, const std::string& arch);
  // GET /v1/mesh/jobs/KEY from the entry node, then from each member learned; the first answer that has the job wins.
  Reply job(const std::string& key);
  Reply cancel(const std::string& key);
  // The client for the farmd of the worker named `name`, from the mesh's member list.
  bool worker_client(const std::string& name, FarmClient* out);

  // Blocks until the job is terminal; the exit is job_exit(state). Prints the final line on stderr, prefixed with prog (nothing with quiet).
  int wait(const std::string& key, const std::string& prog, bool quiet = false, double poll_s = 2, double unreachable_give_up_s = 900);
  // Streams the log of the current attempt and follows the job to its next attempt when the worker is lost. Returns a JobExit.
  int attach(const std::string& key, const AttachOptions& o, const std::string& prog, bool json = false, double poll_s = 1, double unreachable_give_up_s = 900);
  // The log of the newest attempt (what the job has written so far).
  Reply logs(const std::string& key, bool all, long long* skipped);

 private:
  void learn();
  FarmClient entry_;
  std::vector<std::string> members_;   // endpoints, entry node excluded
  std::vector<std::pair<std::string, std::string>> names_;   // worker name -> endpoint
};

}  // namespace farmd
