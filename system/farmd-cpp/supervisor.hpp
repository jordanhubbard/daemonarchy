// SPDX-License-Identifier: BSD-2-Clause
// `farmd supervise`: keeps farmd running. It starts the service command (farmd-run, which execs `farmd serve`), and restarts it
//  * when it exits, at once, or with a growing delay when it keeps dying young (a crash loop must not spin);
//  * when it hangs: its HTTP server stops answering, or its mesh heartbeat stops advancing, for hang_after seconds. It is sent SIGTERM and, after
//    term_grace seconds, SIGKILL: a farmd wedged in its own shutdown (mesh stopped, HTTP up) is killed rather than waited for;
//  * when the host it was started for has changed: its config file, the set of network addresses, or the disk it keeps its state on (free space
//    that had run low is back). The change must hold for `debounce` seconds, at most max_triggered such restarts are made per restart_window, and
//    one is held back while farmd would kill tasks it is running (shutdown_tasks "stop"). With shutdown_tasks "keep" (the default) a restart
//    keeps every task: farmd re-adopts it by pid and start time.
// Only the child is signalled, never its process group, so tasks (which have their own groups) survive a restart.
// The decisions are in Supervisor::step(), driven by a SupervisorEnv: the tests run it on a fake clock with a fake child.
// See docs/roadmap/farm-registry-rcca-20261228.md and docs/roadmap/farm-service.md.
#pragma once
#include <sys/types.h>

#include <atomic>
#include <deque>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "json.hpp"

namespace farmd {

struct SupervisorOptions {
  double probe_interval = 5;     // seconds between health probes and watch checks (the probe's own timeout is the "probe_timeout" key, default 10: a loaded host answers in seconds)
  double start_grace = 60;       // no hang verdict until the child has been up this long
  double hang_after = 120;       // seconds without an answer, or without the mesh heartbeat advancing, before the child counts as hung
  double term_grace = 20;        // SIGTERM to SIGKILL
  double min_up = 30;            // a child that exits sooner than this counts as a crash-loop step
  double backoff_initial = 1, backoff_max = 60;
  double debounce = 15;          // a change must hold this long before it triggers a restart
  int max_triggered = 4;         // config/network/disk restarts allowed per restart_window
  double restart_window = 3600;
  double disk_low_pct = 3, disk_ok_pct = 8;   // free space that counts as low, and as recovered (a restart follows a recovery from low)
  bool watch_config = true, watch_network = true, watch_disk = true;
  static SupervisorOptions from_json(const Json& section);   // the "supervisor" object of the farmd config; absent keys keep these defaults
};

struct SupervisorHealth {
  bool answers = false;          // the HTTP server answered (any status)
  bool mesh = false;             // the mesh view was readable, so hb is meaningful
  long long hb = 0;              // this node's own mesh heartbeat
  long long running = 0;         // tasks running (from /v1/status), -1 when unknown
};

class SupervisorEnv {
 public:
  virtual ~SupervisorEnv() = default;
  virtual double now() = 0;                                  // monotonic seconds
  virtual void sleep(double seconds) = 0;
  virtual pid_t spawn() = 0;                                 // start the child; -1 on failure
  virtual bool reap(pid_t pid, int* status) = 0;             // non-blocking: true once the child has exited (wait status)
  virtual void kill_child(pid_t pid, int sig) = 0;
  virtual SupervisorHealth probe() = 0;
  virtual std::string config_stamp() = 0;                    // changes when the config file changes
  virtual std::string network_signature() = 0;               // changes when addresses are added, removed or moved
  virtual double disk_free_pct() = 0;                        // of the state directory's file system; < 0 unknown
  virtual bool keeps_tasks() = 0;                            // shutdown_tasks is "keep"
  virtual bool stop_requested() = 0;                         // SIGTERM or SIGINT reached the supervisor
};

class Supervisor {
 public:
  enum class Phase { Down, Running, Stopping };
  struct Stats {
    long long starts = 0, crashes = 0, hangs = 0, triggered = 0, deferred = 0, rate_limited = 0;
    std::string last_reason;
  };
  Supervisor(SupervisorOptions o, SupervisorEnv* env, std::function<void(const std::string&)> log);
  void step();                                               // one iteration: reap, probe, decide
  bool done() const { return done_; }
  Phase phase() const { return phase_; }
  pid_t child() const { return pid_; }
  const Stats& stats() const { return st_; }
  double restart_delay() const { return restart_at_ - env_->now(); }

 private:
  struct Watch { std::string baseline, seen; double since = 0; bool deferred_logged = false; };
  void begin_stop(const std::string& reason, bool terminated_by_us, bool hang = false);
  void on_exit(int status);
  void start_child();
  void check_health(double t);
  void check_watches(double t);
  void fire(const std::string& name, Watch& w, const std::string& reason, double t);
  std::string observe_disk();

  SupervisorOptions o_;
  SupervisorEnv* env_;
  std::function<void(const std::string&)> log_;
  Phase phase_ = Phase::Down;
  pid_t pid_ = -1;
  bool done_ = false, shutting_down_ = false, killed_ = false;
  double started_ = 0, restart_at_ = 0, term_at_ = 0, last_probe_ = -1e18;
  double last_answer_ = 0, hb_changed_ = 0;
  long long last_hb_ = -1;
  int fast_failures_ = 0;
  bool was_low_ = false;
  std::string stop_reason_;
  bool stopped_by_us_ = false, stopped_for_hang_ = false;
  int consecutive_hangs_ = 0;   // hang restarts with no healthy answer in between: each waits twice as long (a stalled disk must not make a restart loop)
  Watch cfg_, net_, disk_;
  std::deque<double> triggered_at_;
  Stats st_;
};

// A deadline for something that must end (farmd's own shutdown): after `seconds` on a detached thread, `expire` runs unless the returned handle was
// cancelled (set to true) first. farmd arms it with _exit when it is asked to stop: a shutdown that hangs (a wedged thread, a store that does not
// answer) must not leave a process that has stopped working but still holds its port, with the supervisor's SIGKILL as the only way out.
std::shared_ptr<std::atomic<bool>> arm_deadline(double seconds, std::function<void()> expire);

// The real environment: fork/exec of `cmd`, probes of the farmd described by `config` (listen address or unix socket), getifaddrs, statvfs.
std::unique_ptr<SupervisorEnv> make_system_env(const std::string& config_path, const Json& config, std::vector<std::string> cmd);

// farmd supervise --config FILE [--] CMD [ARG...]
int supervise_main(int argc, char** argv);

}  // namespace farmd
