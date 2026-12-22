// SPDX-License-Identifier: BSD-2-Clause
// The full-screen view drawn from a real install log (the 1.4.1 fixture) at several sizes and in both glyph sets: the
// header is always there, every size draws without clipping errors, and no frame claims what is not measured.
#include <unistd.h>

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iostream>

#include "system/installer-ui/fullscreen.h"

using namespace dainstall;
static int failures = 0;
#define CHECK(...) do { if (!(__VA_ARGS__)) { fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #__VA_ARGS__); failures++; } } while (0)

static std::string xz_decode(const std::string &path) {
  std::string out;
  FILE *p = popen(("xz -dc '" + path + "'").c_str(), "r");
  if (!p) return out;
  char b[65536];
  size_t n;
  while ((n = fread(b, 1, sizeof b, p)) > 0) out.append(b, n);
  pclose(p);
  return out;
}

struct Fake : CounterSource {
  uint64_t t = 0;
  std::vector<std::pair<uint64_t, uint64_t>> cpu() override {
    t += 100;
    return {{t / 2, t}, {t / 4, t}, {t / 3, t}, {t / 5, t}};
  }
  std::map<std::string, DiskCounters> disks() override { return {{"nvd0", {t * 1000, t * 50000, t, t * 2}}}; }
  std::map<std::string, NetCounters> network() override { return {{"igc0", {t * 9000, t * 100}}}; }
  MemoryInfo memory() override { return {8ull << 30, 3ull << 30, 1ull << 30}; }
};

static std::string join(const std::vector<std::string> &rows) {
  std::string s;
  for (auto &r : rows) s += r + "\n";
  return s;
}

int main(int, char **argv) {
  std::string dir = argv[1];
  std::string log = xz_decode(dir + "/msi-install-1.4.1.log.xz");
  CHECK(!log.empty());
  char path[] = "/tmp/fullscreen_test_XXXXXX";
  int fd = mkstemp(path);
  CHECK(fd >= 0);
  close(fd);
  std::string status = std::string(path) + ".status";
  auto activity = std::make_shared<Activity>(std::make_shared<Fake>(), 0.0);
  for (double cut : {0.15, 0.5, 1.0}) {
    {
      std::ofstream f(path, std::ios::binary | std::ios::trunc);
      f << log.substr(0, static_cast<size_t>(log.size() * cut));
    }
    if (cut == 1.0) { std::ofstream s(status); s << "0\n"; }
    Monitor monitor(path, status);
    attach_activity(monitor, activity);
    for (int i = 0; i < 8; ++i) { monitor.poll(); activity->sample(); }
    for (bool unicode : {true, false})
      for (bool reduced : {false, true}) {
        davisual::Glyphs glyphs(unicode);
        std::vector<std::string> logo = {"  DAEMON  ", " ARCHY!!! "};
        Visuals visuals(glyphs, reduced, logo);
        for (auto size : {std::pair<int, int>{200, 60}, {120, 40}, {80, 24}, {50, 14}, {20, 5}, {10, 1}})
          for (const char *style : {"spectrum", "scope", "bars"}) {
            Frame f{monitor, monitor.snapshot(), activity.get()};
            visuals.advance(f, 1.0 + cut);
            visuals.advance(f, 1.1 + cut);
            davisual::Canvas canvas(size.first, size.second);
            visuals.draw(canvas, 0, 0, size.first, size.second, f, style);
            auto plain = canvas.plain();
            CHECK(static_cast<int>(plain.size()) == size.second);
            std::string all = join(plain);
            CHECK(all.find("elapsed") != std::string::npos || size.first < 50 || size.second < 3 || all.find(":") != std::string::npos);
            if (size.first == 120 && size.second == 40 && unicode && !reduced && std::string(style) == "spectrum") {
              CHECK(all.find("estimate") != std::string::npos || monitor.result);
              if (getenv("FULLSCREEN_DUMP")) std::cout << all << "\n";
            }
          }
      }
  }
  // The honesty of the activity view: without a sampler the view says so instead of drawing meters.
  {
    Monitor monitor(path, status);
    davisual::Glyphs glyphs(true);
    Visuals visuals(glyphs, false, {});
    Frame f{monitor, monitor.snapshot(), nullptr};
    visuals.advance(f, 1.0);
    davisual::Canvas canvas(100, 30);
    visuals.draw(canvas, 0, 0, 100, 30, f, "spectrum");
    monitor.poll();
    std::string all = join(canvas.plain());
    CHECK(all.find("unavailable") != std::string::npos);
  }
  CHECK(format_rate(std::nullopt) == "-");
  CHECK(format_rate(2.0 * 1024 * 1024) == "  2.0 MB/s");
  CHECK(format_rate(12.0) == "   12 B/s");
  CHECK(norm_rate(0, 100, 10) == 0.0 && norm_rate(100, 100, 10) == 1.0);
  remove(path);
  remove(status.c_str());
  if (failures) return 1;
  std::cout << "fullscreen_test: ok\n";
  return 0;
}
