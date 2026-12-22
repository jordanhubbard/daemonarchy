// install-trace-sampler: samples the machine into the installer's trace (docs/install-trace.md).
// Only counters, device and interface names, and times are written.
#pragma once
#include <cstdint>
#include <functional>
#include <map>
#include <mutex>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace sampler {

// One JSON value, already encoded. Build with jint, jreal or jstr.
using Field = std::pair<std::string, std::string>;
std::string jint(int64_t v);
std::string jreal(double v, int decimals);
std::string jstr(const std::string &s);

class Trace {
 public:
  Trace(std::string path, int64_t start_us, std::function<int64_t()> now_us = nullptr);
  int64_t now() const { return now_us_(); }
  // Appends {"t_us","since_start_us","event","source", fields...}; silent without a path or on write error.
  void event(const std::string &name, const std::vector<Field> &fields);

 private:
  std::string path_;
  int64_t start_us_;
  std::function<int64_t()> now_us_;
  std::mutex lock_;
};

// A counter row in file order: integers first, then reals (svc_s, busy_s).
struct Row {
  std::vector<std::pair<std::string, int64_t>> ints;
  std::vector<std::pair<std::string, double>> reals;
  int64_t get(const std::string &k) const;
};
using Table = std::map<std::string, Row>;

bool valid_name(const std::string &s);
Table parse_netstat(const std::string &text);  // netstat -ibn link rows
Table parse_iostat(const std::string &text);   // iostat -x -I -d

struct Devd {
  std::string kind, device;
  std::vector<std::pair<std::string, std::string>> keys;  // system, subsystem, type, cdev
};
std::optional<Devd> parse_devd(const std::string &line);

std::vector<std::pair<std::string, double>> cpu_percent(const std::vector<int64_t> &before,
                                                        const std::vector<int64_t> &after);

// Emits one event per name whose counters moved; returns the new baseline (now).
Table diff_rows(Trace &trace, const std::string &event, const Table &now, const Table &last, int64_t last_us,
                const std::vector<std::string> &keys);

}  // namespace sampler
