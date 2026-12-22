// Activity model, ported from the activity tests of tests/installer-progress.py.
#include <cmath>
#include <cstdio>
#include <thread>

#include "activity.h"

using namespace dainstall;
static int failures = 0;
#define CHECK(c) do { if (!(c)) { fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #c); failures++; } } while (0)
#define NEAR(a, b) CHECK(std::fabs((a) - (b)) < 1e-6)

struct Fake : CounterSource {
  uint64_t tick = 0;
  void advance() { tick++; }
  std::vector<std::pair<uint64_t, uint64_t>> cpu() override { return {{tick * 50, tick * 100}, {tick * 25, tick * 100}}; }
  MemoryInfo memory() override { MemoryInfo m; m.total = 8ULL << 30; m.used = 3ULL << 30; m.arc = 1ULL << 30; return m; }
  std::map<std::string, DiskCounters> disks() override {
    return {{"nda0", {tick * 1000, tick * (8ULL << 20), tick * 10, tick * 90}}, {"md0", {0, tick * 999999, 0, tick * 999}}};
  }
  std::map<std::string, NetCounters> network() override { return {{"em0", {tick * (2ULL << 20), tick * 4096}}}; }
  std::optional<uint64_t> zfs_written(const std::string &) override { return tick * (16ULL << 20); }
};

int main() {
  auto source = std::make_shared<Fake>();
  double clock = 0;
  Activity activity(source, 0.25, 240, [&] { return clock; });
  CHECK(!activity.sample("nda0", "zroot"));  // first sample has no rate yet
  for (int i = 0; i < 4; i++) { clock += 1; source->advance(); activity.sample("nda0", "zroot"); }
  auto &c = *activity.current;
  NEAR(c.disk_write, (double)(8 << 20));  // only the target disk, never md0
  NEAR(c.iops, 100);
  NEAR(c.net_rx, (double)(2 << 20));
  NEAR(c.net_tx, 4096);
  CHECK(c.cores.size() == 2 && std::fabs(c.cores[0] - 0.5) < 0.005 && std::fabs(c.cores[1] - 0.25) < 0.005);
  CHECK(c.zfs_write && std::fabs(*c.zfs_write - (16 << 20)) < 1e-6);
  CHECK(activity.history["disk_write"].size() == 4);
  Activity other(source, 0.0, 240, [&] { return clock; });
  other.sample();
  clock += 1; source->advance();
  other.sample();
  NEAR(other.current->disk_write, (double)(8 << 20));  // every real disk, never a memory disk
  CHECK(!Activity(nullptr).available());
  CHECK(activity.json().find("\"available\":true") != std::string::npos);

  auto real = std::shared_ptr<CounterSource>(counters());
  if (!real) { puts("activity_test: ok (no counter source here)"); return failures ? 1 : 0; }
  Activity live(real, 0.0);
  live.sample();
  std::this_thread::sleep_for(std::chrono::milliseconds(300));
  live.sample();
  CHECK(live.available());
  CHECK(live.current && live.current->cores.size() > 0);
  CHECK(live.current && live.current->memory.total > 0);
  if (failures) return 1;
  puts("activity_test: ok");
  return 0;
}
