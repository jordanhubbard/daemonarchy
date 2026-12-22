// SPDX-License-Identifier: BSD-2-Clause
// The installer's full-screen progress view, drawn with //system/visual. Port of the Visuals and App classes of
// progress-dashboard.py: the same layout, the same honesty (meters move only on measured observations; percent and time
// left are labelled estimates) and the same flourishes, each started by a model event.
#pragma once

#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "system/installer-ui/activity.h"
#include "system/installer-ui/charm.h"
#include "system/installer-ui/dashboard.h"
#include "system/installer-ui/progress_model.h"
#include "system/visual/davisual.hpp"

namespace dainstall {

// Everything one frame reads: the model's snapshot, its monitor (for the details the snapshot does not copy) and the
// activity sampler.
struct Frame {
  const Monitor &monitor;
  Snapshot snap;
  const Activity *activity;  // may be null
  bool done() const { return monitor.result.has_value(); }
  bool succeeded() const { return monitor.result && *monitor.result == 0; }
  double idle() const { return monitor.idle_seconds(); }
};

std::string format_rate(std::optional<double> value, const std::string &unit = "B/s");
double norm_rate(double value, double peak, double floor);

class Visuals {
 public:
  Visuals(const davisual::Glyphs &glyphs, bool reduced, std::vector<std::string> logo);
  // Draw the progress view in a rectangle; sections drop as space shrinks.
  void draw(davisual::Canvas &canvas, int x, int y, int w, int h, const Frame &f, const std::string &style);
  void advance(const Frame &f, double now);
  std::string mood = "idle";
  double level = 0.0;
  std::string timeline_mode = "auto";  // auto, table, chips
  // Pieces, public for tests.
  void spectrum(davisual::Canvas &c, int x, int y, int w, int h, const Frame &f);
  void trace(davisual::Canvas &c, int x, int y, int w, int h, const std::deque<double> &values,
             const std::vector<davisual::Color> &colors, double floor);
  std::vector<std::pair<std::string, std::string>> bands(const Frame &f) const;

 private:
  const davisual::Glyphs &g_;
  bool reduced_;
  std::vector<std::string> logo_;
  std::map<std::string, double> shown_, caps_, cap_hold_;
  std::string ticker_text_;
  int64_t ticker_serial_ = 0;
  double ticker_shift_ = 0.0, last_ = -1.0, now_ = 0.0, shimmer_ = 0.0;
  std::optional<int64_t> seen_;
  std::optional<std::pair<std::string, double>> card_;
  std::map<std::string, double> flash_;
  std::pair<std::string, double> milestone_{"", 0.0};
  double note_until_ = 0.0;
  std::unique_ptr<davisual::Fireworks> fireworks_;
  std::optional<std::pair<bool, double>> finale_;
  std::optional<std::tuple<int, int, int, int>> visual_box_;

  void effects(const Frame &f, double now);
  std::map<std::string, double> targets(const Frame &f) const;
  void box(davisual::Canvas &c, int x, int y, int w, int h, const std::string &title, davisual::Color color, bool focused = false);
  void scope(davisual::Canvas &c, int x, int y, int w, int h, const Frame &f);
  void gauges(davisual::Canvas &c, int x, int y, int w, int h, const Frame &f);
  int banner(davisual::Canvas &c, int x, int y, int w, int h);
  int stats(davisual::Canvas &c, int x, int y, int w, int h, const Frame &f);
  std::string chip(const StageView &row) const;
  int timeline_table(davisual::Canvas &c, int x, int y, int w, int h, const Frame &f);
  int timeline(davisual::Canvas &c, int x, int y, int w, int h, const Frame &f);
  int status(davisual::Canvas &c, int x, int y, int w, int h, const Frame &f);
  int metrics(davisual::Canvas &c, int x, int y, int w, int h, const Frame &f);
  int ticker(davisual::Canvas &c, int x, int y, int w, int h, const Frame &f);
  void draw_mascot(davisual::Canvas &c, int x, int y);
  void centered(davisual::Canvas &c, std::tuple<int, int, int, int> box, int row, const std::string &text,
                const davisual::Style &style, const davisual::Style &frame);
  void overlays(davisual::Canvas &c, int x, int y, int w, int h, const Frame &f);
  int visual(davisual::Canvas &c, int x, int y, int w, int h, const Frame &f, const std::string &style);
};

// The pending remote-debug pairing requests, read-only (see remote_debug in progress-model.py).
bool remote_pairing_pending(const std::string &state_dir);

struct RunOptions {
  std::string style = "spectrum", summary_file, exit_file;
  std::string log;
};
// Runs the interactive screen until the installer's own result (or a signal). Returns the exit code.
int run_interactive(Monitor &monitor, std::shared_ptr<Activity> activity, const RunOptions &options, bool &finished);

}  // namespace dainstall
