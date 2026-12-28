// Run a plan (apply.py): exec steps through Context::exec, action steps through the handlers below, undo on failure, a state file for --resume.
// Progress goes to Context::events as @@target, @@phase, @@step, @@plan, @@progress and @@failed lines: the contract of the install screen, unchanged.
#pragma once
#include <cstdio>
#include <functional>
#include <map>
#include <string>
#include <vector>

#include "config.h"
#include "plan.h"

namespace dinst {

struct StepError : std::runtime_error { using std::runtime_error::runtime_error; };
struct InstallFailed : std::runtime_error {
  std::string step, reason;
  bool rolled_back;
  std::vector<std::string> undo_errors;
  InstallFailed(std::string s, std::string r, bool rb, std::vector<std::string> ue = {})
      : std::runtime_error("step " + s + " failed: " + r + (rb ? "" : " (target left as it is)")), step(std::move(s)), reason(std::move(r)), rolled_back(rb),
        undo_errors(std::move(ue)) {}
};

// Cancellation (SIGTERM/SIGINT, which farmd sends to a task's process group): the running step ends, the journal keeps the plan, the steps
// done and the step that was running, and run() throws InstallCancelled. `--resume` undoes the interrupted step and continues; `--rollback` undoes everything.
struct InstallCancelled : std::runtime_error {
  std::string step;
  explicit InstallCancelled(std::string s) : std::runtime_error("cancelled during step " + s), step(std::move(s)) {}
};
void request_cancel();
bool cancel_requested();
void reset_cancel();
void install_cancel_handlers();   // SIGTERM and SIGINT set the flag (no SA_RESTART: a blocking read or wait returns)

using ExecFn = std::function<void(const std::vector<std::string> &argv, const std::string *input)>;

struct Context {
  const InstallConfig *config = nullptr;
  ExecFn exec;                       // default: run the program, fail on a non-zero status
  FILE *events = nullptr;
  std::string dev_root = "/dev", medium_root = "/", machine, state_path;
  bool keep_on_failure = false;
  std::function<void(const std::string &)> log;       // the verbose log: every step title and every line a step says (a file, on the medium)
  std::function<void(const std::string &)> summary;   // the short stage-by-stage account a person reads (the console); empty: the log only
  std::map<std::string, std::string> facts;
  Context();
  void run(const std::vector<std::string> &argv, const std::string *input = nullptr) const;
  void say(const std::string &m) const { if (log) log(m); }
  void tell(const std::string &m) const { if (log) log(m); if (summary) summary(m); }   // into the log and the summary
  void event(const std::string &line) const;
};

std::string machine_arch();                                   // amd64 or aarch64 for this build/host
void capacity_check(const std::string &path, int64_t size);   // DESTRUCTIVE: overwrites 16 MiB of path; throws StepError
std::string plan_digest(const Plan &plan);
std::string default_exec_output(const std::vector<std::string> &argv, const std::string *input);   // throws StepError

class Runner {
 public:
  explicit Runner(Context &c) : ctx_(c) {}
  // Returns the number of steps done. Throws InstallFailed.
  int run(const Plan &plan, bool resume = false);
  // Undo the steps the journal records (done and interrupted), newest first, and remove the journal. Returns the number of steps undone; throws
  // InstallFailed (step "rollback") when an undo command failed.
  int rollback(const Plan &plan);
 private:
  struct Journal { std::vector<std::string> done; std::string current; };
  Context &ctx_;
  void emit(const std::string &line) const { ctx_.event(line); }
  void save(const std::string &digest, const std::vector<std::string> &done, const std::string &current = "") const;
  Journal load(const std::string &digest) const;
  std::vector<std::string> undo_steps(const Plan &plan, const std::vector<std::string> &ids) const;   // returns the errors
  InstallFailed fail(const Plan &plan, const std::vector<std::string> &done, const Step &step, const std::string &error) const;
};

// The handlers, by action name (exposed for tests).
void run_action(Context &ctx, const std::string &name, const Json &params);
// The sources of a plan: "discover" asks the local peers (daemonarchy-peer-discover), the rest are directories or URLs. Throws StepError when there are none.
std::vector<std::string> expand_sources(const std::vector<std::string> &specs);

}  // namespace dinst
