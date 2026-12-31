// SPDX-License-Identifier: BSD-2-Clause
// `farmctl build ... --supervise`: the driver restarts itself after a crash. The run lives in a directory (release.json, release.ledger.jsonl, logs); a
// driver that dies without a result (killed by a signal, the OOM killer, a reboot of the control host with the supervisor started again at boot) is
// started again with --resume DIR, so what the ledger says is built is not built again, and the chunks that were running are picked up by their keys.
// A result is never retried: exit 0 (built), 1 (a release blocker failed), 2 (usage), 3 (advisory failures) and 130 (interrupted) end the supervisor with
// the same status. Ctrl-C and SIGTERM are passed to the driver and end the run.
#pragma once
#include <functional>
#include <string>
#include <vector>

namespace farmd {
namespace drv {
namespace release {

enum class End { Done, Result, Interrupted, Crashed };
// rc as ExecResult gives it: the exit status, or 128+N when killed by signal N.
End classify_exit(int rc);

struct SuperviseOptions {
  int max_restarts = 10;              // crashes tolerated within `window`
  double window = 3600;               // a run that lasted longer than this (seconds) starts the count again
  double backoff = 5, backoff_max = 300;   // seconds before the first restart, doubling up to the maximum
  std::function<void(double)> sleep;                    // default: really sleeps (tests replace it)
  std::function<void(const std::string&)> log;          // default: stderr
  std::function<double()> now;                          // default: the monotonic clock
};
// Exit status of the supervisor when the driver kept crashing and the restarts ran out.
constexpr int kGaveUp = 125;

// argv of the next child; the caller decides, from the run directory, whether it resumes.
using ArgvFn = std::function<std::vector<std::string>()>;
// Runs the child to a result, restarting it after a crash. Returns the child's status (a result), or kGaveUp.
int supervise(const ArgvFn& next_argv, const SuperviseOptions& o);

// The run directory of `farmctl build SUB ARGS`: --report's value, else --resume's, else a new one under ~/.local/state/farmctl/runs. A value that is
// not a directory (an existing one, or ending in '/') is refused: *err is set and "" returned.
std::string run_dir_of(const std::vector<std::string>& args, const std::string& sub, long long now, std::string* err);
// ARGS without --supervise, --max-restarts, --report and --resume, plus --resume DIR when the directory has a ledger, else --report DIR.
std::vector<std::string> child_args(const std::vector<std::string>& args, const std::string& run_dir);

// `farmctl build SUB ARGS --supervise`.
int supervise_build(const std::string& sub, const std::vector<std::string>& args);

}  // namespace release
}  // namespace drv
}  // namespace farmd
