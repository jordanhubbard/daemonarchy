// SPDX-License-Identifier: BSD-2-Clause
// CPU, memory and disk accounting. Linux: procfs. FreeBSD: sysctl(3) (no ps(1)); ZFS ARC above its floor counts as available.
#pragma once
#include <functional>
#include <mutex>
#include <string>
#include <vector>

#include "task.hpp"
#include "util_window.hpp"

namespace farmd {

struct HostTotals { int cpus = 1; long long mem_total = 0, disk_total = 0, disk_free = 0; };

bool cpu_times(unsigned long long* busy, unsigned long long* total);
bool mem_info(long long* total, long long* avail);
bool disk_info(const std::string& path, long long* total, long long* avail);
bool disk_io(long long* read_bytes, long long* write_bytes);
bool disk_busy(std::vector<double>* busy_seconds);               // per disk, cumulative seconds spent with I/O in flight (same order every call)   // bytes the host disks have read and written since boot
long long tree_size(const std::string& path);                 // bytes below path; symlinks are never followed
// Test seam: called with each directory tree_size is about to read, so a test can stall the walk as a slow disk would. Empty in production.
void set_walk_hook(std::function<void(const std::string&)> hook);
long long group_rss(int pgid);                                // bytes resident in a process group (0 if none)
// The processes doing a task's work: its process group, any process whose command line names one of `markers` (a build server that left the group),
// and all their descendants (the compilers that server runs). cpu_ms includes reaped children, so short-lived compilers are counted.
struct TaskProc { int pid = 0; long long cpu_ms = 0; bool grouped = false; };
std::vector<TaskProc> task_procs(int pgid, const std::vector<std::string>& markers);
bool proc_alive(int pid);                                     // exists and is not a zombie
std::string proc_start(int pid);
// True when `recorded` (from proc_start, in this or the older format) names the process now at pid. The older FreeBSD format was the wall-clock
// start time, which a clock step (ntp after a host sleep, a VM resumed) moves; the current one is the start relative to boot, which it does not.
bool proc_start_matches(int pid, const std::string& recorded);                              // identifies a process across pid reuse; empty if absent

class Resources {
 public:
  Resources(std::string work_root, std::vector<std::string> metrics = {"cpu", "mem", "disk", "io"});
  Util sample();       // call about once per tick
  Util utilization();  // last sample, with the rolling means as of then
  // Windows (seconds) of the two reported means and of the admission gate; the clock is injectable for tests.
  void set_windows(double w1m, double w5m, double reject);
  void set_clock(std::function<double()> c) { clock_ = std::move(c); }
  // Applies the windows to one raw sample taken at `now` (what sample() does with the host's readings); load is the 1-minute load average per CPU.
  Util observe(Util raw, double load, double now);
  HostTotals totals();

 private:
  Util observe_locked(Util raw, double load, double now);
  std::string root_;
  std::vector<std::string> metrics_;
  std::mutex mu_;
  unsigned long long prev_busy_ = 0, prev_total_ = 0;
  double prev_t_ = 0, cpu_ = 0;
  std::vector<double> prev_busy_s_;
  double prev_io_t_ = 0, io_ = 0;
  Util last_;
  UtilWindow win_;
  double w1_ = 60, w5_ = 300, wrej_ = 60, last_add_ = -1e9;
  std::function<double()> clock_;
};

}  // namespace farmd
