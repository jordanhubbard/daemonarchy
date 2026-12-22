// Activity metrics: rates computed from kernel counters (devstat, ifmib, cp_times, vm.stats, ZFS kstats on
// FreeBSD; /proc on Linux). They show that the machine is working and how hard; they never claim how much of the
// installation is left. C++ port of the Activity and counter classes of progress-model.py.
#pragma once
#include <deque>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "progress_model.h"

namespace dainstall {

struct DiskCounters { uint64_t read_bytes = 0, write_bytes = 0, reads = 0, writes = 0; };
struct NetCounters { uint64_t rx = 0, tx = 0; };
struct MemoryInfo { uint64_t total = 0, used = 0; std::optional<uint64_t> arc; };

class CounterSource {
 public:
  virtual ~CounterSource() = default;
  virtual std::vector<std::pair<uint64_t, uint64_t>> cpu() = 0;  // per core: busy, total (cumulative)
  virtual std::map<std::string, DiskCounters> disks() = 0;
  virtual std::map<std::string, NetCounters> network() = 0;
  virtual MemoryInfo memory() = 0;
  virtual std::optional<uint64_t> zfs_written(const std::string &pool) { (void)pool; return std::nullopt; }
};

// The best available source for this host, or null (activity then shows unavailable). Throws nothing.
std::unique_ptr<CounterSource> counters();
bool skip_disk(const std::string &name);

struct ActivityValues {
  double disk_write = 0, disk_read = 0, iops = 0, net_rx = 0, net_tx = 0, cpu = 0;
  std::optional<double> zfs_write;
  std::vector<double> cores;
  MemoryInfo memory;
  std::vector<std::string> disks;
  std::string interface_name;
  size_t interfaces = 0;
};

class Activity {
 public:
  static const std::vector<std::string> kChannels;
  explicit Activity(std::shared_ptr<CounterSource> source, double interval = 0.25, size_t history = 240,
                    Clock clock = monotonic_now);
  // Takes a sample if the interval has passed; true when values changed.
  bool sample(const std::string &disk = "", const std::string &pool = "", std::optional<double> now = std::nullopt);
  bool available() const { return source_ && error_.empty(); }
  std::string json() const;
  std::string error;  // mirrors error_ for callers
  size_t samples = 0;
  std::optional<ActivityValues> current;
  std::map<std::string, std::deque<double>> history;
  std::map<std::string, double> peaks;

 private:
  struct Raw {
    std::vector<std::pair<uint64_t, uint64_t>> cpu;
    std::map<std::string, DiskCounters> disks;
    std::map<std::string, NetCounters> net;
    MemoryInfo memory;
  };
  std::shared_ptr<CounterSource> source_;
  double interval_;
  size_t history_;
  Clock clock_;
  std::optional<std::pair<double, Raw>> previous_;
  double last_;
  double zfs_last_ = 0.0;
  std::optional<std::pair<double, uint64_t>> zfs_previous_;
  std::string error_;
};

// Samples the counters on every Monitor::poll and puts the result in the snapshot.
void attach_activity(Monitor &monitor, std::shared_ptr<Activity> activity);

}  // namespace dainstall
