// The installer progress model: one reader of the install log (@@phase, @@step, @@target, @@plan, @@fetch,
// @@progress and pkg's own lines) for every installer front end. C++ port of progress-model.py; the honesty
// rules are the same: counters move only on measured observations, percent and time left are labelled estimates,
// and only the installer's result file says whether the installation succeeded.
#pragma once
#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace dainstall {

using Clock = std::function<double()>;
double monotonic_now();
double wall_now();

std::string clean(const std::string &value, size_t maximum = 160);

struct Stage { const char *key, *label; bool optional; };
extern const std::vector<Stage> kStages;
int stage_index(const std::string &key);  // -1 if unknown
const char *phase_title(const std::string &phase);  // nullptr if unknown
std::optional<double> baseline(const std::string &key);

struct Row {
  std::string key, label, state;  // done, active, failed, skipped, pending
  std::optional<double> elapsed, start;
};

class Timeline {
 public:
  Timeline(Clock clock, Clock wall) : clock_(std::move(clock)), wall_(std::move(wall)) {}
  void reset();
  bool begin(const std::string &key, std::optional<int64_t> epoch = std::nullopt);
  void finish(bool failed = false);
  std::vector<Row> rows() const;
  double total() const;
  std::map<std::string, double> started, ended;
  std::vector<std::string> order;
  std::string active, failed;  // empty = none

 private:
  double time_of(std::optional<int64_t> epoch) const;
  Clock clock_, wall_;
};

struct Ticker {
  Ticker() { reset(); }
  void reset();
  void add(const std::string &kind, const std::string &name, int64_t current, int64_t total, double at);
  std::optional<double> rate(double now) const;
  std::deque<std::string> names;
  std::deque<double> times;
  std::string kind;  // empty = none
  int64_t current = 0, total = 0, serial = 0;
};

struct Meter { std::string label; int64_t current, total; std::string unit; };
struct Plan { int64_t packages, archives, download_bytes, installed_bytes; };
struct Fetch {
  int64_t archives = 0, bytes = 0, file_bytes = 0, file_total = 0, attempt = 1;
  std::string file;
};
struct PackagesView { int64_t done = 0, total = 0; std::string source; };  // total 0 = unknown, source empty = none
struct BytesView {
  int64_t done = 0, total = 0;  // total 0 = unknown
  bool exact = false;
  std::optional<double> rate, average;
};
struct Stats {
  int stage_index = 0, stage_count = 0;
  std::string stage_label;
  std::optional<double> percent, eta;
  std::string eta_basis;  // empty = none
  PackagesView packages;
  BytesView bytes;
};

class Progress {
 public:
  explicit Progress(std::optional<std::pair<std::string, std::string>> pins = std::nullopt,
                    Clock clock = monotonic_now, Clock wall = wall_now);
  void clear_run();
  void phase_changed(const std::string &phase);
  // Throw std::invalid_argument for an observation that is not valid; line() turns that into a warning.
  void event(const std::string &json_text);
  void measured(const std::string &label, int64_t current, int64_t total, const std::string &unit);
  void line(const std::string &line, bool journal = false);
  void restart();  // a log that was replaced or truncated: forget everything but the pins
  PackagesView packages_view() const;
  BytesView bytes_view(double now) const;
  std::optional<double> byte_rate(double now, double window = 10.0) const;
  std::optional<double> byte_average(double now) const;
  std::optional<double> package_average(double now) const;
  Stats stats(const std::vector<Row> &rows, std::optional<int> result, double now);
  std::string key() const;

  std::string phase = "start", item, warning, fetch_estimate, target_disk, target_pool;
  std::optional<Meter> meter;
  std::deque<int64_t> history;
  bool failed = false, encrypted = false;
  int64_t sequence = 0;
  std::set<std::string> downloads;
  int64_t download_total = 0, archive_bytes = 0, archive_packages = 0;
  std::optional<int64_t> archive_total, archive_count;
  std::deque<std::string> recent;
  Timeline timeline;
  Ticker ticker;
  int64_t lines_read = 0;
  std::optional<Fetch> fetch;
  std::set<std::string> expect;
  std::optional<Plan> plan;
  std::set<std::string> installed;
  int64_t install_total = 0;
  int64_t fetch_total_archives = 0, fetch_banked = 0;
  std::string transaction;
  double percent_floor = 0.0;
  std::deque<std::pair<double, int64_t>> fetch_samples;
  std::deque<double> install_samples;
  Clock clock;

 private:
  void plan_event(const std::string &text);
  void fetch_event(const std::string &text);
  void step(const std::string &text);
  void target(const std::string &text);
  std::optional<std::pair<std::string, std::string>> pins_;
};

// Reads at most 256 KiB per poll and keeps at most 64 KiB of a partial line.
class Tail {
 public:
  explicit Tail(std::string path, bool journal = false) : path_(std::move(path)), journal_(journal) {}
  bool poll(Progress &state);  // true when the file has been read to its end
  int64_t offset = 0;
  std::string pending;

 private:
  std::string path_;
  bool journal_, discard_ = false, have_identity_ = false;
  uint64_t dev_ = 0, ino_ = 0;
};

// The installer's result file: nullopt when absent or empty; throws std::invalid_argument when corrupt.
std::optional<int> read_status(const std::string &path);
std::string title(const Progress &state, std::optional<int> result);

struct Event {
  int64_t serial;
  std::string kind, stage, label, what, text;
  int64_t current = 0, total = 0, count = 0, seconds = 0, result = 0;
  bool milestone = false, succeeded = false;
};

class Events {
 public:
  Events() { reset(); }
  void reset();
  void update(const Progress &state, std::optional<int> result, double idle);
  std::deque<Event> rows;
  int64_t serial = 0;

 private:
  void emit(Event e);
  std::set<std::string> started_, ended_;
  std::string ticker_kind_;
  int64_t ticker_serial_ = 0, ticker_current_ = 0;
  std::string warning_;
  bool failed_ = false, waiting_ = false, have_result_ = false;
};

struct StageView {
  Row row;
  std::optional<double> expected;  // seconds this stage took or is expected to take
  std::string expected_source;     // measured, measured rate or baseline; empty when expected is unknown
};
struct TickerView {
  std::string kind;
  std::vector<std::string> names;  // empty outside the phase that fed the ticker
  int64_t current = 0, total = 0, serial = 0;
  std::optional<double> rate;
};
struct Snapshot {
  std::string phase, title;
  double elapsed = 0;
  std::vector<StageView> stages;
  Stats stats;
  TickerView ticker;
};

// Reads the log (and an optional journal) and produces the snapshot every front end renders.
class Monitor {
 public:
  Monitor(const std::string &log, const std::string &status_path, const std::string &journal = "",
          std::optional<std::pair<std::string, std::string>> pins = std::nullopt, Clock clock = monotonic_now,
          Clock wall = wall_now, std::set<std::string> expect = {});
  std::optional<int> poll();  // throws std::invalid_argument for a corrupt result file
  Snapshot snapshot() const;
  std::string snapshot_json() const;
  Progress state;
  std::optional<int> result;
  bool drained = false;
  Events events;
  double idle_seconds() const { return clock_() - changed_at_; }
  // Optional activity hooks (see activity.h): sampled on each poll, and the snapshot's activity object.
  std::function<void(const std::string &, const std::string &)> on_poll;
  std::function<std::string()> activity_json;

 private:
  Clock clock_;
  std::vector<Tail> readers_;
  std::string status_path_;
  double changed_at_;
  bool finished_ = false;
};

std::string format_hms(double seconds);
std::string format_elapsed(std::optional<double> seconds);
std::string format_bytes(int64_t value);

}  // namespace dainstall
