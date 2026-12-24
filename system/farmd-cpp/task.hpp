// SPDX-License-Identifier: BSD-2-Clause
#pragma once
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "json.hpp"

namespace farmd {

struct Limits {
  long long wall_seconds = 3600, cpu_seconds = 3600, mem_bytes = 2LL << 30, disk_bytes = 2LL << 30, log_bytes = 4LL << 20;
  int cpus = 1;
};

struct Task {
  std::string id, client, kind, state = "queued", error, request_id;
  std::vector<std::string> args;
  int priority = 0;
  std::map<std::string, std::string> labels;
  Limits res;
  double created = 0, started = 0, finished = 0;
  long long seq = 0;
  int exit_code = -1, signal = 0;
  int pid = 0;                  // process group leader while running
  std::string proc_start;       // identifies the process across pid reuse
  long long lease_seconds = 0;
  double lease_expires = 0;
  Json usage = Json::object();
  long submit_uid = -1, submit_gid = -1;   // run_as "submitter": the unix peer the task runs as (internal, never shown)

  Json to_json(bool internal = false) const;
  static bool from_json(const Json& j, Task* t);
  bool terminal() const { return state == "succeeded" || state == "failed" || state == "cancelled"; }
};
using TaskPtr = std::shared_ptr<Task>;

// Utilization fractions in [0,1]; max is over the configured metrics.
struct Util {
  double cpu = 0, mem = 0, disk = 0, io = 0, max = 0;   // disk = space used, io = time the busiest disk spent busy
  Json to_json() const {
    Json o = Json::object();
    o["cpu"] = cpu; o["mem"] = mem; o["disk"] = disk; o["io"] = io; o["max"] = max;
    return o;
  }
};

}  // namespace farmd
