// SPDX-License-Identifier: BSD-2-Clause
// Pluggable task runners. A runner confines the process tree of one task beyond what the process group and rlimits do:
//   process  the default: a process group, rlimits, a scrubbed environment (every platform)
//   cgroup   Linux cgroup v2: a cgroup per task with memory.max and pids.max, cgroup.kill to remove every process of the task
//   jail     FreeBSD jail(2): a jail per task (processes and, by choice, networking confined), jail_remove to end it
#pragma once
#include <sys/uio.h>

#include <memory>
#include <string>
#include <vector>

#include "config.hpp"

namespace farmd {

// Everything the forked child needs, prepared by the parent so the child allocates nothing.
struct RunnerPrep {
  std::string procs;                    // cgroup: file to write the child's pid into
  std::vector<std::string> strs;        // jail: parameter names and values
  std::vector<struct iovec> iov;
  int ints[4] = {0, 0, 0, 0};
};

class Runner {
 public:
  virtual ~Runner() = default;
  virtual const char* name() const = 0;
  // Parent, before fork: create the confinement for task `id` with its limits.
  virtual bool prepare(const std::string& id, const Limits&, RunnerPrep*, std::string* err) { (void)id; (void)err; return true; }
  // Child, after fork and before privileges are dropped; must not allocate. False makes the child exit 126.
  virtual bool enter(const RunnerPrep&) { return true; }
  // Parent: kill every process of the task (stragglers, or on the kill deadline).
  virtual void kill_all(const std::string& id) { (void)id; }
  // Parent: the task has finished; remove what prepare created.
  virtual void cleanup(const std::string& id) { kill_all(id); }
  // Why a task that was killed from outside may have died (empty if unknown), e.g. "oom".
  virtual std::string note(const std::string& id) { (void)id; return ""; }

  // nullptr with *err set when the runner cannot work here (wrong platform, no delegated cgroup, not root).
  static std::unique_ptr<Runner> make(const RunnerConfig& c, std::string* err);
};

}  // namespace farmd
