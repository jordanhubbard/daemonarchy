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
  std::vector<std::string> host_packages;   // "requires": what the host must have installed before this may start (package_gate.hpp)
  int priority = 0;
  std::map<std::string, std::string> labels;
  double enqueued = 0;          // when the scheduler queued it, on its clock (not persisted)
  Limits res;
  double created = 0, started = 0, finished = 0;
  long long seq = 0;
  int exit_code = -1, signal = 0;
  int pid = 0;                  // process group leader while running
  std::string proc_start;       // identifies the process across pid reuse
  long long lease_seconds = 0;
  double lease_expires = 0;
  Json usage = Json::object();
  std::string on_stall;         // "retry": running it again is safe, so a stuck or system-killed run is repeated here; else it fails
  int attempts = 0;             // runs repeated after a stall or a kill from outside
  long submit_uid = -1, submit_gid = -1;   // run_as "submitter": the unix peer the task runs as (internal, never shown)

  Json to_json(bool internal = false) const;
  static bool from_json(const Json& j, Task* t);
  bool terminal() const { return state == "succeeded" || state == "failed" || state == "cancelled"; }
};
using TaskPtr = std::shared_ptr<Task>;

// Rolling means of the host signals over one window (fractions; load is the 1-minute load average per CPU and may exceed 1).
struct UtilMean {
  double cpu = 0, mem = 0, disk = 0, io = 0, load = 0, max = 0;   // max is over the configured metrics
  Json to_json() const {
    Json o = Json::object();
    o["cpu"] = cpu; o["mem"] = mem; o["disk"] = disk; o["io"] = io; o["load"] = load; o["max"] = max;
    return o;
  }
};

// Utilization fractions in [0,1]; max is over the configured metrics.  cpu/mem/disk/io/max are the instantaneous values ("now").
// With the means filled in (has_means), gate is what admission compares to the reject threshold: the mean over the reject window for the signals
// that oscillate (cpu, io) and the instantaneous value for memory and disk space, which do not.  gate < 0: no means, admission uses max.
struct Util {
  double cpu = 0, mem = 0, disk = 0, io = 0, max = 0;   // disk = space used, io = time the busiest disk spent busy
  double load = 0;                                      // 1-minute load average per CPU
  bool has_means = false;
  UtilMean mean_1m, mean_5m;
  double gate = -1, reject_window = 0, window_1m = 60, window_5m = 300;
  Json to_json() const {
    Json o = Json::object();
    o["cpu"] = cpu; o["mem"] = mem; o["disk"] = disk; o["io"] = io; o["max"] = max; o["load"] = load;
    UtilMean n; n.cpu = cpu; n.mem = mem; n.disk = disk; n.io = io; n.load = load; n.max = max;
    o["now"] = n.to_json();
    if (has_means) {
      o["mean_1m"] = mean_1m.to_json(); o["mean_5m"] = mean_5m.to_json();
      Json w = Json::object(); w["1m"] = window_1m; w["5m"] = window_5m; w["reject"] = reject_window;
      o["windows"] = w;
      o["reject_mean"] = gate;
    }
    return o;
  }
};

}  // namespace farmd
