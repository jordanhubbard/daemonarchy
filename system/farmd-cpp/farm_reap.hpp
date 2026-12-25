// SPDX-License-Identifier: BSD-2-Clause
// Reaping what a cancelled or lost chunk leaves running on a worker. farmd kills a task's process group, but the Bazel server and the sandboxed
// compilers it started live outside that group, and the chunk script's trailing `bazel shutdown` never runs when the task is killed: a cancelled
// release run kept building on the worker (and loading it) long after. Everything here goes over the worker's ssh (Env::rsh), not through its
// farmd, which answers slowly or not at all on the loaded worker that needs this most.
#pragma once
#include <set>
#include <string>
#include <vector>

#include "farm_driver.hpp"

namespace farmd {
namespace drv {
namespace reap {

struct Proc { long pid = 0, ppid = 0; std::string args; };
// `ps -axww -o pid=,ppid=,args=` output.
std::vector<Proc> parse_ps(const std::string& text);

// The processes that belong to the Bazel output user root `root` (an absolute path on the worker): a command line that names `--output_user_root=ROOT`
// (the client and the server), or any path under `ROOT/` (a compiler in the sandbox), and every descendant of those.
std::set<long> processes_of_base(const std::vector<Proc>& all, const std::string& root);
// A live task's shell wrapper: `sh -c "cd TREE && ... --output_user_root=$HOME/bz/farm-out/BASE build ..."` names the base by its unexpanded path.
// True when such a process exists, i.e. a task is running in the base.
bool has_task_wrapper(const std::vector<Proc>& all, const std::string& base_name, const std::set<long>& ignore);
// The Bazel servers (A-server.jar) among `all`, with the output user root each names: {pid, root}.
struct Server { long pid = 0; std::string root; };
std::vector<Server> servers(const std::vector<Proc>& all);

struct Outcome {
  std::string base, note;
  std::vector<long> killed;
  bool skipped = false;   // the base is in use by another task, or protected: nothing was touched
};
// Cleans up after the chunk of task `own_tid` that built in `<out_root>/<base>`: `bazel shutdown`, then TERM and KILL for what is still there. Refuses
// (skipped) a protected base (chromium*, farmd-build*, cache, install, farm.gc_keep) and a base another running or queued task names, as farmd lists
// them (when farmd does not answer, a live task wrapper process stands in). dry_run: only says what it would kill.
Outcome reap_base(Env& env, const FarmConfig& c, const Worker& w, const std::string& base, const std::string& own_tid, bool dry_run = false);

// The per-worker script halves, exposed for the tests.
std::string ps_script();   // prints "HOME <home>" and the process list

}  // namespace reap
}  // namespace drv
}  // namespace farmd
