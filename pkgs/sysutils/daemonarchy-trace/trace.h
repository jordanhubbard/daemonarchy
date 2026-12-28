// daemonarchy-trace: the installation trace (1.6.x install-trace, install-diagnostics) in C++17.
//
// One JSON object per line, microsecond resolution (schema daemonarchy/install-trace@1). Values are fixed labels, names, counts and times:
// never a command line, a path, an answer or a credential, so the trace is safe to keep with the other diagnostics and to hand to a reader.
// The engine writes the phase and step events (Trace); the sampler (`daemonarchy-trace run`) adds net, disk and cpu counters and device events
// to the same file; Diagnostics keeps the small status files the installed system carries (status, phase, exit code, kernel log per phase).
#pragma once
#include <cstdint>
#include <cstdio>
#include <string>
#include <utility>
#include <vector>

namespace dtrace {

constexpr const char *SCHEMA = "daemonarchy/install-trace@1";

int64_t now_us();                                  // microseconds since the Unix epoch (wall clock)
std::string json_string(const std::string &s);     // quoted; control characters, quotes, backslashes and non-ASCII bytes are made harmless; 300 bytes at most
bool valid_key(const std::string &k);              // [a-z_][a-z0-9_]*
bool valid_label(const std::string &l);            // [A-Za-z][A-Za-z0-9_.:-]{0,63}: a device, interface, step or host name

struct Field {
  std::string key;
  bool is_string = false, is_raw = false;   // raw: a number already formatted (a decimal)
  int64_t num = 0;
  std::string str;
  static Field i(std::string k, int64_t v) { Field f; f.key = std::move(k); f.num = v; return f; }
  static Field d(std::string k, double v) { char b[40]; snprintf(b, sizeof b, "%.3f", v); Field f; f.key = std::move(k); f.is_raw = true; f.str = b; return f; }
  static Field s(std::string k, std::string v) { Field f; f.key = std::move(k); f.is_string = true; f.str = std::move(v); return f; }
};
using Fields = std::vector<Field>;

// One JSON line: the common keys, then the fields (a field with an invalid key is dropped). `source` is empty for the engine.
std::string format_event(int64_t t_us, int64_t start_us, const std::string &event, const std::string &phase, const std::string &source, const Fields &fields);

class Trace {
 public:
  Trace() = default;                                         // disabled: every call does nothing
  // Open `path` (truncated unless append), record the start. A path that cannot be written leaves the trace disabled.
  bool open(const std::string &path, bool append = false);
  // From DAEMONARCHY_TRACE_FILE and DAEMONARCHY_TRACE_START_US; disabled when the file is not named.
  static Trace from_env();
  // Write to an existing trace (the sampler's): no truncation, no trace_start; start_us 0 means now.
  bool attach(const std::string &path, int64_t start_us);
  bool enabled() const { return !path_.empty(); }
  const std::string &path() const { return path_; }
  int64_t start_us() const { return start_us_; }
  void event(const std::string &name, const Fields &fields = {}, const std::string &source = "");
  void phase(const std::string &name);                       // enters a phase and closes the previous one with its duration
  void begin(const std::string &op);                         // brackets one operation
  void end(const std::string &op, int status);
  void finish(int status);                                   // closes the open phase, then the outcome of the whole installation
 private:
  std::string path_, phase_ = "none";
  int64_t start_us_ = 0, phase_us_ = 0;
  std::vector<std::pair<std::string, int64_t>> ops_;
};

// What the installed system keeps of the installation under <target>/var/db/daemonarchy/install: status, phase, started-utc, exit-code,
// updated-utc and kernel-<phase>.log (dmesg at the end of each phase, before package traffic can wrap the ring). Best effort: a target that is not
// mounted yet (no <target>/var) is left alone, so nothing is created under a mount point.
class Diagnostics {
 public:
  explicit Diagnostics(std::string dir = "") : dir_(std::move(dir)) {}
  static std::string dir_for(const std::string &target) { return target + "/var/db/daemonarchy/install"; }
  bool ready() const { return !dir_.empty(); }
  bool begin(const std::string &target);                     // status in-progress; false when the target is not mounted
  void phase(const std::string &name, bool with_kernel_log = true);
  void result(const std::string &status, int exit_code);     // complete or failed
  const std::string &dir() const { return dir_; }
 private:
  void write(const std::string &name, const std::string &value) const;
  std::string dir_;
};

// ---- the sampler's pure parts (tested without a FreeBSD)
struct NetRow { std::string name; int64_t ipkts = 0, ierrs = 0, ibytes = 0, opkts = 0, oerrs = 0, obytes = 0; };
struct DiskRow { std::string name; int64_t reads = 0, writes = 0, read_kib = 0, write_kib = 0, qlen = 0; double svc_s = 0, busy_s = 0; };
std::vector<NetRow> parse_netstat(const std::string &text);      // `netstat -ibn` link rows; loopback skipped
std::vector<DiskRow> parse_iostat(const std::string &text);      // `iostat -x -I -d`; pass* and the header skipped
// One devd line: '+dev' attach, '-dev' detach, '!system=.. subsystem=.. type=.. cdev=..' notify. False for anything else.
bool parse_devd(const std::string &line, Fields &out);
// user, nice, system, interrupt, idle percent between two kern.cp_time readings (5 values each), one decimal.
std::vector<std::pair<std::string, double>> cpu_percent(const std::vector<int64_t> &before, const std::vector<int64_t> &after);

// The sampler: appends net_sample, disk_sample, cpu_sample and device_event lines to the trace file until SIGTERM. Returns the exit status.
int run_sampler(const std::string &path, int64_t start_us, double interval_s);
// net_probe: DNS and TCP connect time to each host on port 443.
int run_probe(const std::string &path, int64_t start_us, const std::vector<std::string> &hosts);

// Start the sampler as a child process (the binary is $DAEMONARCHY_TRACE_BIN, else /usr/sbin/daemonarchy-trace); 0 when it is not installed.
// stop_child sends SIGTERM and reaps it.
int start_sampler_child(const std::string &path, int64_t start_us);
void stop_child(int pid);

}  // namespace dtrace
