// SPDX-License-Identifier: BSD-2-Clause
// Host packages a task needs before it may start (the "requires" of its submission, docs/farm-usage.md, "Host requirements"). farmd installs what is
// missing with the system package manager, which brings the transitive run-time dependencies of each package, on a thread of its own: the scheduler
// asks check() and is told to start the task, to leave it queued, or to refuse it. A refused task never runs; its submitter places it elsewhere.
#pragma once
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "farm_exec.hpp"

namespace farmd {

// A task that was refused before it ran has this at the start of its error.
constexpr const char* kRefusedPrefix = "refused: ";

// A package name that can be handed to a package manager: starts with a letter or digit (never an option), at most 128 characters of [A-Za-z0-9._+-].
bool valid_package_name(const std::string& name);

struct PackageConfig {
  // argv prefixes; the package name(s) are appended. An empty `check` means this node has no package manager farmd knows: every requirement is refused.
  std::vector<std::string> check;     // exit 0: the one package named is installed
  std::vector<std::string> plan;      // dry run of the install, may be empty: output that says packages would be removed refuses the install
  std::vector<std::string> install;   // installs all packages named and their dependencies; empty: farmd installs nothing, only checks
  double failure_ttl = 600;           // seconds a failed set is refused again without another try
  double ok_ttl = 60;                 // seconds a satisfied set is not checked again
  int timeout_s = 3600;               // of one install
};

// pkg(8) on FreeBSD (through sudo -n, or doas -n, unless farmd is root); nothing anywhere else.
PackageConfig default_package_config();

class PackageGate {
 public:
  enum class Out { Start, Defer, Refuse };
  struct Hooks {
    std::function<ExecResult(const std::vector<std::string>& argv, int timeout_s)> exec;   // default: exec_capture
    std::function<double()> clock;                                                          // default: a monotonic clock
    std::function<void()> kick;                                                             // a set was decided: run the scheduler again
  };
  PackageGate(PackageConfig cfg, Hooks h);
  ~PackageGate();   // does not wait for an install in progress (it must not be killed half way)

  // Never blocks on the package manager. Refuse sets *why.
  Out check(const std::vector<std::string>& packages, std::string* why);

 private:
  struct State;
  std::shared_ptr<State> s_;
};

}  // namespace farmd
