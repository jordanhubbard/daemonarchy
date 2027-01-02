// SPDX-License-Identifier: BSD-2-Clause
#include <sys/wait.h>
#include "system/common/posix.hpp"
#include "system/installer-ui/fullscreen.h"
#include "system/installer-ui/sound.h"

#include <poll.h>
#include <termios.h>
#include <unistd.h>

#include <algorithm>
#include <csignal>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iostream>

namespace dainstall {

using namespace davisual;

namespace {
int ulen(const std::string &s) { return static_cast<int>(utf32(s).size()); }
std::string cut(const std::string &s, int n) {
  auto u = utf32(s);
  if (n < 0) n = 0;
  if (static_cast<int>(u.size()) > n) u.resize(n);
  return davisual::utf8(u);
}
std::string repeat(const std::string &s, int n) {
  std::string r;
  for (int i = 0; i < n; ++i) r += s;
  return r;
}
std::string fmt(const char *f, double v) {
  char buf[64];
  snprintf(buf, sizeof buf, f, v);
  return buf;
}
std::string pad(const std::string &s, int n) {  // left-justified, like f'{s:<n}'
  int l = ulen(s);
  return l >= n ? s : s + std::string(n - l, ' ');
}
std::string center(const std::string &s, int n) {
  int l = ulen(s);
  if (l >= n) return s;
  int total = n - l, left = total / 2 + (total & n & 1);  // Python's str.center
  return std::string(left, ' ') + s + std::string(total - left, ' ');
}
void put(Canvas &c, int x, int y, const std::string &t, const Style &s, int w = -1) {
  if (w == 0 || (w < 0 && w != -1)) return;
  c.put(x, y, t, s, w);
}
Style st(Color c, bool bold = false) { return Style(c, std::nullopt, bold); }
const double kGiB = 1 << 30;
const double kWaiting = 20.0;
}  // namespace

std::string format_rate(std::optional<double> value, const std::string &unit) {
  if (!value) return "-";
  struct { double scale; const char *suffix; } s[] = {{kGiB, "G"}, {1 << 20, "M"}, {1 << 10, "K"}};
  for (auto &e : s)
    if (*value >= e.scale) return fmt("%5.1f", *value / e.scale) + " " + e.suffix + unit;
  return fmt("%5.0f", *value) + " " + unit;
}

double norm_rate(double value, double peak, double floor) {
  peak = std::max(peak, floor);
  if (value <= 0) return 0.0;
  return std::max(0.0, std::min(1.0, std::log1p(value / floor) / std::log1p(peak / floor)));
}

bool remote_pairing_pending(const std::string &state_dir) {
  namespace fs = std::filesystem;
  std::error_code ec;
  std::vector<std::string> names;
  for (auto &e : fs::directory_iterator(fs::path(state_dir) / "requests", ec)) names.push_back(e.path().filename().string());
  if (ec) return false;
  std::sort(names.begin(), names.end());
  if (names.size() > 8) names.resize(8);
  for (auto &n : names) {
    if (n.size() != 64 || n.find_first_not_of("0123456789abcdef") != std::string::npos) continue;
    if (fs::exists(fs::path(state_dir) / (n + ".approved"), ec) || fs::exists(fs::path(state_dir) / (n + ".denied"), ec)) continue;
    return true;
  }
  return false;
}

Visuals::Visuals(const Glyphs &glyphs, bool reduced, std::vector<std::string> logo)
    : g_(glyphs), reduced_(reduced), logo_(std::move(logo)) {}

// ---- animation state

void Visuals::effects(const Frame &f, double now) {
  std::vector<const Event *> events;
  for (auto &e : f.monitor.events.rows) events.push_back(&e);
  if (!seen_) {
    int64_t m = 0;
    for (auto *e : events) m = std::max(m, e->serial);
    seen_ = m;
    std::vector<const Event *> keep;  // A late start shows only a known result.
    for (auto *e : events) if (e->kind == "done") keep.push_back(e);
    events = keep;
  }
  for (auto *e : events) {
    if (e->serial <= *seen_ && e->kind != "done") continue;
    seen_ = std::max(*seen_, e->serial);
    if (e->kind == "stage-start") card_ = std::make_pair(e->label, now);
    else if (e->kind == "stage-done") flash_[e->stage] = now + 1.5;
    else if (e->kind == "packages") {
      note_until_ = now + 0.15;
      if (e->milestone)
        milestone_ = {thousands(e->current) + (e->what == "install" ? " packages" : " downloads"), now + 2.0};
    } else if (e->kind == "done" && !finale_) {
      finale_ = std::make_pair(e->succeeded, now);
      card_.reset();
    }
  }
}

std::map<std::string, double> Visuals::targets(const Frame &f) const {
  std::map<std::string, double> t;
  if (!f.activity || !f.activity->current) return t;
  auto &cur = *f.activity->current;
  auto &peaks = f.activity->peaks;
  auto peak = [&](const char *k) { auto it = peaks.find(k); return it == peaks.end() ? 0.0 : it->second; };
  int n = static_cast<int>(cur.cores.size()), group = std::max(1, (n + 7) / 8);
  for (int i = 0; i < n; i += group) {
    int e = std::min(n, i + group);
    double sum = 0;
    for (int j = i; j < e; ++j) sum += cur.cores[j];
    t["cpu" + std::to_string(i)] = sum / (e - i);
  }
  t["disk_write"] = norm_rate(cur.disk_write, peak("disk_write"), 1 << 20);
  t["disk_read"] = norm_rate(cur.disk_read, peak("disk_read"), 1 << 20);
  if (cur.zfs_write) t["zfs_write"] = norm_rate(*cur.zfs_write, peak("zfs_write"), 1 << 20);
  t["iops"] = norm_rate(cur.iops, peak("iops"), 50.0);
  t["net_rx"] = norm_rate(cur.net_rx, peak("net_rx"), 64 << 10);
  t["net_tx"] = norm_rate(cur.net_tx, peak("net_tx"), 64 << 10);
  return t;
}

void Visuals::advance(const Frame &f, double now) {
  double dt = last_ < 0 ? 0.0 : std::max(0.0, std::min(0.5, now - last_));
  last_ = now;
  now_ = now;
  effects(f, now);
  if (finale_ && finale_->first && !reduced_ && fireworks_) fireworks_->step(dt, now - finale_->second < 6.0);
  for (auto &[key, target] : targets(f)) {
    if (reduced_) { shown_[key] = target; caps_[key] = target; continue; }
    double value = shown_.count(key) ? shown_[key] : 0.0;
    double rate = target > value ? 14.0 : 4.0;
    value += (target - value) * std::min(1.0, dt * rate);
    shown_[key] = value;
    double cap = caps_.count(key) ? caps_[key] : 0.0;
    if (value >= cap) { caps_[key] = value; cap_hold_[key] = now + 0.8; }
    else if (now > (cap_hold_.count(key) ? cap_hold_[key] : 0.0)) caps_[key] = std::max(value, cap - dt * 0.6);
  }
  auto &tk = f.snap.ticker;
  if (tk.serial != ticker_serial_) {
    std::string text;
    for (size_t i = 0; i < tk.names.size(); ++i) text += (i ? "  " + g_.dot + "  " : "") + tk.names[i];
    int added = text.compare(0, 8, ticker_text_, 0, 8) == 0 ? ulen(text) - ulen(ticker_text_) : ulen(text);
    ticker_serial_ = tk.serial;
    ticker_text_ = text;
    if (!reduced_) ticker_shift_ = std::min(80.0, ticker_shift_ + std::max(0, added));
  }
  if (ticker_shift_ != 0.0) {
    ticker_shift_ *= std::exp(-dt * 5.0);
    if (ticker_shift_ < 0.5 || reduced_) ticker_shift_ = 0.0;
  }
  // The banner shimmer moves only as fast as the machine is measured to work.
  double best = 0.0, cpu_sum = 0.0;
  int cpus = 0;
  for (auto &[k, v] : shown_) {
    if (k.rfind("cpu", 0) == 0) { cpu_sum += v; ++cpus; }
    else best = std::max(best, v);
  }
  level = std::max(best, cpus ? cpu_sum / cpus : 0.0);
  if (!reduced_) shimmer_ += dt * 9.0 * level;
  if (f.done()) mood = f.succeeded() ? "happy" : "sad";
  else if (f.idle() >= kWaiting) mood = "waiting";
  else mood = "working";
}

std::vector<std::pair<std::string, std::string>> Visuals::bands(const Frame &f) const {
  std::vector<std::pair<std::string, std::string>> b;
  if (!f.activity || !f.activity->current) return b;
  auto &cur = *f.activity->current;
  int cores = static_cast<int>(cur.cores.size()), group = std::max(1, (cores + 7) / 8);
  for (int i = 0; i < cores; i += group) b.push_back({"cpu" + std::to_string(i), "C" + std::to_string(i) + (group == 1 ? "" : "+")});
  b.insert(b.end(), {{"disk_write", "W"}, {"disk_read", "R"}, {"iops", "IO"}, {"net_rx", "Rx"}, {"net_tx", "Tx"}});
  if (cur.zfs_write) b.push_back({"zfs_write", "Z"});
  std::vector<std::pair<std::string, std::string>> out;
  for (auto &x : b) if (shown_.count(x.first)) out.push_back(x);
  return out;
}

// ---- widgets

void Visuals::box(Canvas &c, int x, int y, int w, int h, const std::string &title, Color color, bool focused) {
  if (w < 4 || h < 2) return;
  Style s = st(color, focused);
  put(c, x, y, g_.corners[0] + repeat(g_.h, w - 2) + g_.corners[1], s);
  for (int row = y + 1; row < y + h - 1; ++row) { put(c, x, row, g_.v, s); put(c, x + w - 1, row, g_.v, s); }
  put(c, x, y + h - 1, g_.corners[2] + repeat(g_.h, w - 2) + g_.corners[3], s);
  if (!title.empty()) put(c, x + 2, y, cut(" " + title + " ", w - 4), st(focused ? WHITE : color, true));
}

void Visuals::spectrum(Canvas &c, int x, int y, int w, int h, const Frame &f) {
  auto bs = bands(f);
  if (bs.empty() || w < 4 || h < 3) { put(c, x, y, cut("Live activity unavailable", w), st(GRAY)); return; }
  int rows = h - 1, n = static_cast<int>(bs.size());
  int gap = w >= n * 3 ? 1 : 0;
  int width = std::max(1, (w - gap * (n - 1)) / n);
  auto &levels = g_.levels;
  for (int index = 0; index < n; ++index) {
    auto &[key, label] = bs[index];
    int left = x + index * (width + gap);
    if (left + width > x + w) break;
    double value = shown_[key] * rows, cap = (caps_.count(key) ? caps_[key] : 0.0) * rows;
    for (int row = 0; row < rows; ++row) {
      int sy = y + rows - 1 - row;
      double fill = value - row;
      Color color = gradient(WINAMP, row / std::max(1.0, rows - 1.0));
      std::string ch;
      if (fill >= 1) ch = levels.back();
      else if (fill > 0) ch = levels[std::max(1, static_cast<int>(fill * (levels.size() - 1)))];
      else if (!reduced_ && static_cast<int>(cap) == row && cap > 0.15 && cap > value + 0.5) { ch = g_.cap; color = WHITE; }
      else ch = " ";
      put(c, left, sy, repeat(ch, width), st(color));
    }
    put(c, left, y + rows, center(cut(label, width), width), st(GRAY));
  }
}

void Visuals::trace(Canvas &c, int x, int y, int w, int h, const std::deque<double> &values,
                    const std::vector<Color> &colors, double floor) {
  if (w < 2 || h < 1) return;
  bool uni = g_.unicode;
  int dots_w = uni ? w * 2 : w, dots_h = uni ? h * 4 : h * 3;
  std::vector<double> data(values.end() - std::min<size_t>(values.size(), dots_w), values.end());
  double top = floor;
  for (double v : data) top = std::max(top, v);
  size_t missing = dots_w - data.size();
  std::map<std::pair<int, int>, std::vector<std::pair<int, int>>> cells;
  int previous = -1;
  bool have_prev = false;
  for (size_t i = 0; i < data.size(); ++i) {
    int dx = static_cast<int>(missing + i);
    double level = norm_rate(data[i], top, floor * 0.25);
    int dy = static_cast<int>(std::nearbyint((1 - level) * (dots_h - 1)));
    int lo = have_prev ? std::min(dy, previous) : dy, hi = have_prev ? std::max(dy, previous) : dy;
    previous = dy;
    have_prev = true;
    for (int py = lo; py <= hi; ++py) cells[{dx / (uni ? 2 : 1), py / (uni ? 4 : 3)}].push_back({dx, py});
  }
  static const int bits[8] = {0x01, 0x02, 0x04, 0x40, 0x08, 0x10, 0x20, 0x80};
  for (auto &[pos, pts] : cells) {
    Color color = gradient(colors, 1 - pos.second / std::max(1.0, h - 1.0));
    std::string ch;
    if (uni) {
      int mask = 0;
      for (auto &[dx, py] : pts) mask |= bits[(dx % 2) * 4 + py % 4];
      ch = davisual::utf8(static_cast<char32_t>(0x2800 + mask));
    } else {
      ch = pts.size() == 1 ? std::string(1, "^-_"[pts.back().second % 3]) : "|";
    }
    put(c, x + pos.first, y + pos.second, ch, st(color));
  }
}

void Visuals::scope(Canvas &c, int x, int y, int w, int h, const Frame &f) {
  static const char *which[] = {"disk_write", "net_rx"};
  std::vector<std::string> shown;
  if (f.activity)
    for (auto k : which) {
      auto it = f.activity->history.find(k);
      if (it != f.activity->history.end() && !it->second.empty()) shown.push_back(k);
    }
  if (shown.empty()) { put(c, x, y, cut("Waiting for activity samples", w), st(GRAY)); return; }
  std::map<std::string, std::string> labels = {{"disk_write", "disk write"}, {"net_rx", "network in"}};
  std::map<std::string, double> floors = {{"disk_write", 1 << 20}, {"net_rx", 64 << 10}};
  std::vector<Color> pal1 = SCOPE, pal2 = {{255, 200, 0}, {255, 90, 0}, {255, 40, 120}};
  auto &cur = *f.activity->current;
  int each = std::max<int>(1, h / shown.size());
  for (size_t i = 0; i < shown.size(); ++i) {
    auto &key = shown[i];
    int top = y + static_cast<int>(i) * each;
    int rows = i + 1 < shown.size() ? each : h - static_cast<int>(i) * each;
    double v = key == "disk_write" ? cur.disk_write : cur.net_rx;
    std::string rate = format_rate(v);
    rate.erase(0, rate.find_first_not_of(' '));
    put(c, x, top, cut(labels[key] + " " + rate, w), st(WHITE));
    trace(c, x, top + 1, w, rows - 1, f.activity->history.at(key), i % 2 ? pal2 : pal1, floors[key]);
  }
}

// One cell of a bar filled to `fill` cells (fractional): a full block, the eighth-width block for the partial end (the vt(4) console font draws
// U+258F..U+2589, so a bar is eight times finer than its cells), or the empty glyph.
static std::pair<std::string, Style> bar_cell(const Glyphs &g, int k, double fill, Color color) {
  Style on = st(color), off = st(DIM);
  if (k + 1 <= fill + 1e-9) return {g.full, on};
  if (g.unicode && k < fill) {
    int eighths = static_cast<int>(std::lround((fill - k) * 8));
    static const char *const PARTIAL[] = {"", "\u258F", "\u258E", "\u258D", "\u258C", "\u258B", "\u258A", "\u2589"};
    if (eighths >= 1 && eighths <= 7) return {PARTIAL[eighths], on};
    if (eighths >= 8) return {g.full, on};
  }
  return {g.empty, off};
}

void Visuals::gauges(Canvas &c, int x, int y, int w, int h, const Frame &f) {
  if (!f.activity || !f.activity->current) return;
  auto &cur = *f.activity->current;
  struct Row { std::string label; double value; std::string text; };
  std::vector<Row> rows;
  if (!cur.cores.empty()) {
    double avg = 0;
    for (double v : cur.cores) avg += v;
    avg /= cur.cores.size();
    rows.push_back({"CPU", avg, fmt("%3.0f", avg * 100) + "% of " + std::to_string(cur.cores.size())});
  }
  auto add = [&](const char *key, const char *label, double v, bool iops) {
    rows.push_back({label, shown_.count(key) ? shown_[key] : 0.0, iops ? fmt("%7.0f", v) + " op/s" : format_rate(v)});
  };
  add("disk_write", "Disk W", cur.disk_write, false);
  add("disk_read", "Disk R", cur.disk_read, false);
  add("iops", "IOPS", cur.iops, true);
  add("net_rx", "Net in", cur.net_rx, false);
  add("net_tx", "Net out", cur.net_tx, false);
  if (cur.zfs_write) add("zfs_write", "ZFS", *cur.zfs_write, false);
  for (int i = 0; i < static_cast<int>(rows.size()) && i < h; ++i) {
    auto &r = rows[i];
    int bar = std::max(1, w - 23);
    double fill = std::max(0.0, std::min(1.0, r.value)) * bar;
    put(c, x, y + i, pad(r.label, 8), st(GRAY));
    for (int k = 0; k < bar; ++k) {
      auto cell = bar_cell(g_, k, fill, gradient(WINAMP, k / std::max(1.0, bar - 1.0)));
      put(c, x + 8 + k, y + i, cell.first, cell.second);
    }
    put(c, x + 9 + bar, y + i, cut(r.text, 14), st(WHITE));
  }
}

int Visuals::banner(Canvas &c, int x, int y, int w, int h) {
  int lw = 0;
  for (auto &r : logo_) lw = std::max(lw, ulen(r));
  if (!logo_.empty() && h >= static_cast<int>(logo_.size()) && w >= lw) {
    for (size_t i = 0; i < logo_.size(); ++i) {
      double t = std::fmod(i / std::max(1.0, logo_.size() - 1.0) + shimmer_ * 0.02, 2.0);
      put(c, x + (w - lw) / 2, y + static_cast<int>(i), logo_[i], st(gradient(LOGO, t > 1.0 ? 2.0 - t : t), true));
    }
    return static_cast<int>(logo_.size());
  }
  std::string text = w >= 40 ? " D A E M O N A R C H Y " : "DAEMONARCHY";
  auto u = utf32(text);
  int glint = (!reduced_ && level > 0.02) ? static_cast<int>(shimmer_) % (static_cast<int>(u.size()) + 12) : -99;
  for (int i = 0; i < static_cast<int>(u.size()) && i < w; ++i) {
    Color color = gradient(LOGO, i / std::max(1.0, u.size() - 1.0));
    if (std::abs(i - glint) <= 1) color = i == glint ? WHITE : mix(color, WHITE, 0.5);
    put(c, x + i, y, davisual::utf8(u[i]), st(color, true));
  }
  return 1;
}

int Visuals::stats(Canvas &c, int x, int y, int w, int h, const Frame &f) {
  int max_rows = (w < 50 && h >= 14) ? 3 : h >= 10 ? 2 : 1;
  auto rows = header_rows(header_fields(f.snap.stats, f.snap.elapsed, f.monitor.result, g_.unicode), w, max_rows);
  std::map<std::string, Style> roles = {{"label", st(GRAY)}, {"value", st(WHITE, true)}, {"est", st(YELLOW)}, {"dim", st(DIM)}};
  int n = std::min<int>(rows.size(), std::max(1, h));
  for (int i = 0; i < n; ++i) {
    int cx = x + (i ? kHeaderIndent : 0);
    for (auto &field : rows[i]) {
      for (auto &[text, role] : field) {
        put(c, cx, y + i, text, roles[role], w - (cx - x));
        cx += ulen(text);
      }
      cx += 3;
    }
  }
  return n;
}

std::string Visuals::chip(const StageView &r) const {
  const std::string &icon = g_.icons.at(r.row.state);
  auto &label = r.row.label;
  if (r.row.state == "done" && r.row.elapsed) return icon + " " + label + " " + format_elapsed(r.row.elapsed);
  if ((r.row.state == "active" || r.row.state == "failed") && r.row.elapsed)
    return icon + " " + label + " " + format_elapsed(r.row.elapsed) + (r.expected ? "/~" + format_elapsed(r.expected) : "");
  if (r.row.state == "pending" && r.expected) return icon + " " + label + " ~" + format_elapsed(r.expected);
  return icon + " " + label;
}

static Color state_color(const std::string &s) {
  return s == "done" ? GREEN : s == "active" ? CYAN : s == "failed" ? RED : s == "skipped" ? DIM : GRAY;
}

int Visuals::timeline_table(Canvas &c, int x, int y, int w, int h, const Frame &f) {
  put(c, x, y, "  " + pad("STAGE", 13) + pad("STARTED", 12) + pad("TOOK / ELAPSED", 18) + "EXPECTED", st(DIM, true), w);
  int shown = std::min<int>(f.snap.stages.size(), std::max(0, h - 1));
  for (int i = 0; i < shown; ++i) {
    auto &r = f.snap.stages[i];
    auto &state = r.row.state;
    std::string started = r.row.start ? "+" + format_hms(*r.row.start) : "-", took, expected;
    if (state == "done") took = format_elapsed(r.row.elapsed);
    else {
      if (state == "active" || state == "failed") took = format_elapsed(r.row.elapsed);
      if (r.expected) expected = "~" + format_elapsed(r.expected) + " (" + r.expected_source + ")";
    }
    put(c, x, y + 1 + i, g_.icons.at(state) + " " + pad(r.row.label, 13) + pad(started, 12) + pad(took, 18) + expected,
        st(state_color(state), state == "active" || state == "failed"), w);
  }
  return std::min<int>(h, f.snap.stages.size() + 1);
}

int Visuals::timeline(Canvas &c, int x, int y, int w, int h, const Frame &f) {
  using Item = std::pair<const StageView *, std::string>;
  std::vector<std::vector<Item>> lines_;
  std::vector<Item> line;
  int used = 0;
  for (auto &r : f.snap.stages) {
    std::string text = chip(r);
    if (used && used + 2 + ulen(text) > w) { lines_.push_back(line); line.clear(); used = 0; }
    line.push_back({&r, text});
    used += ulen(text) + (used ? 2 : 0);
  }
  if (!line.empty()) lines_.push_back(line);
  if (static_cast<int>(lines_.size()) > h) {
    int active = 0;
    for (size_t i = 0; i < lines_.size(); ++i) {
      bool has = false;
      for (auto &it : lines_[i]) if (it.first->row.state == "active") has = true;
      if (has) { active = static_cast<int>(i); break; }
    }
    int start = std::max(0, std::min(active, static_cast<int>(lines_.size()) - h));
    lines_ = std::vector<std::vector<Item>>(lines_.begin() + start, lines_.begin() + start + h);
  }
  std::string spark = g_.unicode ? "☼" : "*";
  for (size_t i = 0; i < lines_.size(); ++i) {
    int cx = x;
    for (auto &[r, text0] : lines_[i]) {
      std::string text = text0;
      Style style = st(state_color(r->row.state), r->row.state == "active" || r->row.state == "failed");
      auto fl = flash_.find(r->row.key);
      if (fl != flash_.end() && fl->second > now_ && r->row.state == "done") {
        bool lit = reduced_ || static_cast<int>((fl->second - now_) * 6) % 2 == 0;
        style = st(lit ? WHITE : GREEN, true);
        auto u = utf32(text);
        text = spark + davisual::utf8(u.substr(1));
      }
      put(c, cx, y + static_cast<int>(i), text, style, w - (cx - x));
      cx += ulen(text) + 2;
    }
  }
  return static_cast<int>(lines_.size());
}

int Visuals::status(Canvas &c, int x, int y, int w, int h, const Frame &f) {
  using Part = std::pair<std::string, std::optional<Style>>;
  std::vector<std::vector<Part>> rows;
  bool done = f.done();
  auto &state = f.monitor.state;
  Color title_color = done ? (f.succeeded() ? GREEN : RED) : WHITE;
  std::optional<double> stage;
  for (auto &r : f.snap.stages) if (r.row.state == "active") { stage = r.row.elapsed; break; }
  std::string stage_time = stage ? format_elapsed(stage) : "";
  rows.push_back({{f.snap.title, st(title_color, true)}, {!stage_time.empty() && !done ? "   this stage " + stage_time : "", st(GRAY)}});
  if (state.meter) {
    auto &m = *state.meter;
    std::string text = m.label + ": " + thousands(m.current) + " / " + thousands(m.total) + " " + m.unit;
    int bar = std::max(0, std::min(40, w - ulen(text) - 4));
    std::vector<Part> parts = {{text, st(WHITE)}};
    if (bar >= 6) {
      double fill = m.total ? std::min(1.0, static_cast<double>(m.current) / static_cast<double>(m.total)) * bar : 0.0;
      parts.push_back({"  ", std::nullopt});
      std::vector<Color> three(WINAMP.begin(), WINAMP.begin() + 3);
      for (int i = 0; i < bar; ++i) {
        auto cell = bar_cell(g_, i, fill, gradient(three, i / std::max(1.0, bar - 1.0)));
        parts.push_back({cell.first, cell.second});
      }
    }
    rows.push_back(parts);
  } else if (!state.recent.empty() && !done) {
    rows.push_back({{"Latest: " + state.recent.back(), st(GRAY)}});
  } else {
    rows.push_back({{"No measured total for this stage; live activity is shown below", st(GRAY)}});
  }
  if (!state.item.empty()) rows.push_back({{state.item, st(CYAN)}});
  if (state.fetch && state.phase == "fetch") rows.push_back({{fetch_text(*state.fetch, state.fetch_estimate), st(PURPLE)}});
  if (!state.warning.empty()) rows.push_back({{"Progress unavailable: " + state.warning, st(YELLOW, true)}});
  else if (f.idle() >= 5 && !done) rows.push_back({{"Waiting for the next progress report; activity below is live", st(YELLOW)}});
  if (!done) rows.push_back({{"Meters describe observed work; installation is still running.", st(DIM)}});
  int n = std::min<int>(rows.size(), h);
  for (int i = 0; i < n; ++i) {
    int cx = x;
    for (auto &[text, style] : rows[i]) {
      put(c, cx, y + i, text, style.value_or(Style()), w - (cx - x));
      cx += ulen(text);
    }
  }
  return n;
}

int Visuals::metrics(Canvas &c, int x, int y, int w, int h, const Frame &f) {
  using Part = std::pair<std::string, Style>;
  std::vector<std::vector<Part>> rows;
  bool available = f.activity && f.activity->available() && f.activity->current;
  auto &state = f.monitor.state;
  if (!available) {
    std::string err = f.activity ? f.activity->error : "Activity counters unavailable on this system";
    rows.push_back({{err.empty() ? "Collecting activity samples..." : err, st(GRAY)}});
  } else {
    auto &cur = *f.activity->current;
    std::string disk = state.target_disk;
    if (disk.empty()) {
      for (size_t i = 0; i < cur.disks.size() && i < 3; ++i) disk += (i ? "," : "") + cur.disks[i];
      if (disk.empty()) disk = "disks";
    }
    auto trim = [](std::string s) { s.erase(0, s.find_first_not_of(' ')); return s; };
    std::vector<Part> row = {{"Disk ", st(GRAY)}, {pad(disk, 6), st(WHITE, true)}, {" write ", st(GRAY)},
                             {format_rate(cur.disk_write), st(WINAMP[3], true)}, {"  read ", st(GRAY)},
                             {format_rate(cur.disk_read), st(WINAMP[1])}, {"  " + thousands(static_cast<int64_t>(std::nearbyint(cur.iops))) + " IO/s", st(WHITE)}};
    if (cur.zfs_write && !state.target_pool.empty()) {
      row.push_back({"  ZFS ", st(GRAY)});
      row.push_back({state.target_pool, st(WHITE)});
      row.push_back({" " + trim(format_rate(*cur.zfs_write)) + " logical", st(PURPLE)});
    }
    rows.push_back(row);
    rows.push_back({{"Net  ", st(GRAY)}, {pad(cur.interface_name.empty() ? "-" : cur.interface_name, 6), st(WHITE, true)},
                    {" in    ", st(GRAY)}, {format_rate(cur.net_rx), st(CYAN, true)}, {"  out  ", st(GRAY)},
                    {format_rate(cur.net_tx), st(CYAN)}});
    double avg = 0;
    for (double v : cur.cores) avg += v;
    avg = avg / std::max<size_t>(1, cur.cores.size()) * 100;
    row = {{"CPU  ", st(GRAY)}, {std::to_string(cur.cores.size()) + " cores " + fmt("%3.0f", avg) + "%", st(WHITE)}};
    if (cur.memory.total) {
      row.push_back({"   Memory ", st(GRAY)});
      row.push_back({fmt("%.1f", cur.memory.used / kGiB) + " of " + fmt("%.1f", cur.memory.total / kGiB) + " GiB", st(WHITE)});
    }
    if (cur.memory.arc && *cur.memory.arc) {
      row.push_back({"   ARC ", st(GRAY)});
      row.push_back({fmt("%.1f", *cur.memory.arc / kGiB) + " GiB", st(PURPLE)});
    }
    rows.push_back(row);
    if (state.encrypted)
      rows.push_back({{"GELI AES-XTS: every pool write shown above is encrypted on " +
                           (state.target_disk.empty() ? std::string("the target") : state.target_disk), st(PURPLE)}});
  }
  int n = std::min<int>(rows.size(), h);
  for (int i = 0; i < n; ++i) {
    int cx = x;
    for (auto &[text, style] : rows[i]) {
      put(c, cx, y + i, text, style, w - (cx - x));
      cx += ulen(text);
    }
  }
  return n;
}

int Visuals::ticker(Canvas &c, int x, int y, int w, int, const Frame &f) {
  auto &tk = f.snap.ticker;
  if (tk.names.empty()) return 0;
  std::string verb = tk.kind == "install" ? "Installing" : "Downloaded";
  std::string rate = tk.rate && *tk.rate != 0 ? "  " + fmt("%.0f", *tk.rate) + "/min" : "";
  std::string note = now_ < note_until_ ? (g_.unicode ? "♪" : "*") : " ";
  std::string label = note + verb + " " + thousands(tk.current) + "/" + thousands(tk.total) + rate + " ";
  put(c, x, y, label, st(YELLOW, true), w);
  auto &[text, until] = milestone_;
  if (!text.empty() && now_ < until) {
    std::string spark = g_.unicode ? "☼" : "*", banner_text = " " + spark + " " + text + " " + spark + " ";
    bool lit = reduced_ || static_cast<int>((until - now_) * 5) % 2 == 0;
    put(c, x + ulen(label), y, banner_text, Style(lit ? WHITE : YELLOW, lit ? std::optional<Color>(PURPLE) : std::nullopt, true),
        std::max(0, w - ulen(label)));
    label += banner_text;
  }
  int room = w - ulen(label);
  if (room <= 4) return 1;
  auto text32 = utf32(ticker_text_);
  std::u32string padded = text32 + std::u32string(static_cast<size_t>(ticker_shift_), U' ');
  std::u32string visible;
  if (static_cast<int>(text32.size()) + static_cast<int>(ticker_shift_) >= room) visible = padded.substr(padded.size() - room);
  else {
    std::u32string r = std::u32string(room - padded.size(), U' ') + padded;
    visible = r.substr(r.size() - room);
  }
  for (int i = 0; i < room; ++i) {
    double fade = std::nearbyint(i / std::max(1.0, room - 1.0) * 4) / 4;
    put(c, x + ulen(label) + i, y, davisual::utf8(visible[i]), st(mix(DIM, WHITE, fade)));
  }
  return 1;
}

void Visuals::draw_mascot(Canvas &c, int x, int y) {
  auto &frame = charm::mascot_frame(charm::mascot_expression(now_, mood, level, reduced_), g_.unicode);
  for (size_t row = 0; row < frame.size(); ++row) {
    auto u = utf32(frame[row]);
    for (size_t col = 0; col < u.size(); ++col)
      put(c, x + static_cast<int>(col), y + static_cast<int>(row), davisual::utf8(u[col]),
          st(*charm::mascot_style(u[col], row, col).fg, true));
  }
}

void Visuals::centered(Canvas &c, std::tuple<int, int, int, int> box, int row, const std::string &text0, const Style &style,
                       const Style &frame) {
  auto [bx, by, bw, bh] = box;
  (void)bh;
  std::string text = cut(text0, std::max(0, bw - 6));
  int width = ulen(text) + 4, left = bx + (bw - width) / 2;
  put(c, left, by + row - 1, g_.corners[0] + repeat(g_.h, width - 2) + g_.corners[1], frame);
  put(c, left, by + row, g_.v + " " + text + " " + g_.v, frame);
  put(c, left + 2, by + row, text, style);
  put(c, left, by + row + 1, g_.corners[2] + repeat(g_.h, width - 2) + g_.corners[3], frame);
}

void Visuals::overlays(Canvas &c, int x, int y, int w, int h, const Frame &f) {
  std::string spark = g_.unicode ? "☼" : "*";
  auto box = visual_box_;
  if (finale_) {
    auto [succeeded, started] = *finale_;
    std::tuple<int, int, int, int> area = box ? *box : std::make_tuple(x, y, w, h);
    auto [ax, ay, aw, ah] = area;
    if (succeeded) {
      if (!fireworks_ && !reduced_) fireworks_ = std::make_unique<Fireworks>(aw, ah);
      if (fireworks_)
        for (auto &p : fireworks_->cells(g_.unicode)) put(c, ax + p.x, ay + p.y, p.ch, st(p.color, true));
      if (ah >= 5) {
        double t = (now_ - started) * 0.5, m = std::fmod(t, 2.0);
        Color color = reduced_ ? GREEN : gradient(LOGO, m <= 1 ? m : 2 - m);
        centered(c, area, ah / 2, spark + " Daemonarchy is installed " + spark, st(WHITE, true), st(color, true));
      }
    } else if (ah >= 5) {
      bool lit = reduced_ || now_ - started > 1.5 || static_cast<int>((now_ - started) * 4) % 2 == 0;
      centered(c, area, ah / 2, f.snap.title, Style(lit ? WHITE : RED, lit ? std::optional<Color>(RED) : std::nullopt, true), st(RED, true));
    }
    return;
  }
  if (card_ && box && std::get<3>(*box) >= 5) {
    auto &[label, started] = *card_;
    double age = now_ - started;
    if (age < 1.6) {
      std::string text = spark + " " + label + " " + spark;
      if (!reduced_ && age < 0.25) {
        auto u = utf32(text);
        int keep = std::max(1, static_cast<int>(u.size() * age / 0.25)), middle = static_cast<int>(u.size()) / 2;
        int from = middle - keep / 2;
        std::string shown = std::string(std::max(0, from), ' ') + davisual::utf8(u.substr(std::max(0, from), keep));
        while (ulen(shown) < static_cast<int>(u.size())) shown += ' ';
        text = shown;
      }
      bool fade = !reduced_ && age > 1.3;
      centered(c, *box, 2, text, st(fade ? GRAY : WHITE, true), st(fade ? DIM : CYAN, true));
    } else card_.reset();
  }
  if (mood == "waiting" && box && std::get<3>(*box) >= 4) {
    auto [bx, by, bw, bh] = *box;
    std::string text = " " + spark + " Still working: no new progress report for " + format_elapsed(f.idle()) +
                       ". The graphs show live activity; only the header's percent and time left are estimates. ";
    put(c, bx + 1, by + bh - 1, cut(text, std::max(0, bw - 2)), st(YELLOW));
  }
}

int Visuals::visual(Canvas &c, int x, int y, int w, int h, const Frame &f, const std::string &style) {
  h = std::min(h, 24);
  if (style == "bars") gauges(c, x, y, w, h, f);
  else if (style == "scope") {
    if (w >= 70) {
      int left = w * 2 / 3;
      box(c, x, y, left - 1, h, "Scope: real disk and network rates", SCOPE[1]);
      scope(c, x + 1, y + 1, left - 3, h - 2, f);
      box(c, x + left, y, w - left, h, "Spectrum", WINAMP[1]);
      spectrum(c, x + left + 1, y + 1, w - left - 2, h - 2, f);
    } else scope(c, x, y, w, h, f);
  } else {
    if (w >= 70) {
      int left = w * 11 / 20;
      box(c, x, y, left - 1, h, "Spectrum: CPU cores, disk, network", WINAMP[1]);
      spectrum(c, x + 1, y + 1, left - 3, h - 2, f);
      box(c, x + left, y, w - left, h, "Scope", SCOPE[1]);
      scope(c, x + left + 1, y + 1, w - left - 2, h - 2, f);
    } else spectrum(c, x, y, w, h, f);
  }
  return h;
}

void Visuals::draw(Canvas &c, int x, int y, int w, int h, const Frame &f, const std::string &style) {
  if (w < 10 || h < 1) return;
  int top = y, bottom = y + h, full_w = w;
  visual_box_.reset();
  int used = stats(c, x, y, w, h, f);
  y += used;
  h -= used;
  const int visual_min = 6;
  int logo_h = static_cast<int>(logo_.size());
  bool want_logo = logo_h && h >= logo_h + 34 && w >= 75;
  std::optional<std::pair<int, int>> mascot;
  if (w >= 110 && h >= 20) {
    mascot = std::make_pair(x + w - charm::MASCOT_W, y + (want_logo ? logo_h - charm::MASCOT_H : 0));
    if (!want_logo) w -= charm::MASCOT_W + 1;
  }
  if (want_logo) y += banner(c, x, y, mascot ? full_w - charm::MASCOT_W - 1 : full_w, logo_h) + 1;
  else if (h >= 14) y += banner(c, x, y, w, 1);
  int table_rows = static_cast<int>(f.snap.stages.size()) + 1;  // the stats are always present
  bool use_table = w >= 56 && ((timeline_mode == "table" && h >= table_rows + 6) || (timeline_mode == "auto" && h >= table_rows + 22));
  if (use_table) y += timeline_table(c, x, y, w, table_rows, f);
  else y += timeline(c, x, y, w, h >= 12 ? 2 : 1, f);
  if (y < bottom) y += status(c, x, y, w, std::max(1, std::min(5, bottom - y - (h >= 14 ? 6 : 0))), f);
  if (mascot) {
    draw_mascot(c, mascot->first, mascot->second);
    y = std::max(y, mascot->second + charm::MASCOT_H);
  }
  w = full_w;
  int remaining = bottom - y;
  int ticker_rows = !f.snap.ticker.names.empty() && remaining >= 2 ? 1 : 0;
  int metric_rows = std::min(4, std::max(0, remaining - ticker_rows - (remaining >= visual_min + 4 ? visual_min : 0)));
  int visual_rows = remaining - ticker_rows - metric_rows - (remaining > 12 ? 1 : 0);
  if (visual_rows >= 4 && w >= 20) {
    int gap = remaining > 12 ? 1 : 0;
    int u = visual(c, x, y + gap, w, visual_rows, f, style);
    visual_box_ = std::make_tuple(x, y + gap, w, u);
    y += gap + u;
  }
  if (metric_rows) y += metrics(c, x, y, w, metric_rows, f);
  if (ticker_rows && y < bottom) ticker(c, x, std::min(bottom - 1, y + 1), w, 1, f);
  overlays(c, x, top, w, h, f);
}

// ---- the application

namespace {
volatile sig_atomic_t g_signal = 0;
void on_signal(int s) { g_signal = s; }

struct Tmux {
  bool active = false;
  std::string pane;
  int others = 0;
  double checked = -1e9;
  explicit Tmux(const Env &env) {
    auto t = env.find("TMUX"), p = env.find("TMUX_PANE");
    active = t != env.end() && !t->second.empty() && p != env.end() && !p->second.empty();
    if (p != env.end()) pane = p->second;
  }
  int other_panes(double now) {
    if (!active) return 0;
    if (now - checked >= 1.0) {
      checked = now;
      others = 0;
      if (FILE *f = popen("tmux list-panes -s -F '#{pane_id}' 2>/dev/null", "r")) {
        char line[128];
        while (fgets(line, sizeof line, f)) {
          std::string id(line);
          while (!id.empty() && isspace(static_cast<unsigned char>(id.back()))) id.pop_back();
          if (!id.empty() && id != pane) ++others;
        }
        pclose(f);
      }
    }
    return others;
  }
};

std::string shell_quote(const std::string &s) { return dposix::shell_quote(s); }

class App {
 public:
  App(Monitor &m, std::shared_ptr<Activity> a, const RunOptions &o, bool keyboard, bool console, const Env &env)
      : monitor(m), activity(std::move(a)), options(o), env(env), keyboard(keyboard),
        reduced(env.count("DAEMONARCHY_REDUCED_MOTION") && (env.at("DAEMONARCHY_REDUCED_MOTION") == "1" ||
                                                             env.at("DAEMONARCHY_REDUCED_MOTION") == "yes" ||
                                                             env.at("DAEMONARCHY_REDUCED_MOTION") == "true")),
        glyphs(unicode_ok(env, console)), colors(color_depth(env, console)), tmux(env),
        visuals(glyphs, reduced, load_logo()) {
    style = options.style == "spectrum" || options.style == "scope" || options.style == "bars" ? options.style : "spectrum";
    if (reduced) style = "bars";
    started = monotonic_now();
    try {
      client = std::make_unique<sound::Client>(env);
      director = std::make_unique<sound::Director>(*client);
      sound::ensure(env);   // the first stage's cue must not find the player still absent
    } catch (...) { director.reset(); client.reset(); }
  }

  std::vector<std::string> load_logo() const {
    if (!glyphs.unicode) return {};
    auto it = env.find("ISO_SHARE");
    std::string dir = it != env.end() ? it->second : "/usr/local/share/daemonarchy-installer";
    std::ifstream in(dir + "/logo.txt");
    std::vector<std::string> rows;
    std::string line;
    while (rows.size() < 20 && std::getline(in, line)) rows.push_back(cut(line, 240));
    return rows;
  }

  void say(const std::string &text, double seconds = 4.0) { message = text; message_until = monotonic_now() + seconds; }

  std::string keys_hint() const {
    if (tmux.active)
      return "C-b c new window  C-b % / C-b \" split  C-b G log  C-b H diagnostics  C-b R remote debug  C-b e extensions  "
             "C-b g games  C-b m mute  C-b +/- volume  C-b r redraw  C-b ? all keys  v style  t timeline";
    return "v style  t timeline  r redraw  m mute  +/- volume  a ambient. Window controls and extensions need tmux, which is not available here.";
  }

  std::string getenv_or(const char *k, const char *d) const { auto it = env.find(k); return it == env.end() ? d : it->second; }

  bool pairing_pending() const { return remote_pairing_pending(getenv_or("DAEMONARCHY_REMOTE_STATE", "/var/db/daemonarchy/remote-debug")); }

  void key(const std::string &k) {
    double now = monotonic_now();
    if (k == "ctrl-c") {
      if (now - interrupt_at < 2) quit = 130;
      else { interrupt_at = now; say("The installation keeps running. Press Ctrl-C again to leave this screen."); }
    } else if (k == "v" && !reduced) {
      static const char *styles[] = {"spectrum", "scope", "bars"};
      for (int i = 0; i < 3; ++i) if (style == styles[i]) { style = styles[(i + 1) % 3]; break; }
      say("Visual style: " + style);
    } else if (k == "t") {
      static const char *modes[] = {"auto", "table", "chips"};
      for (int i = 0; i < 3; ++i) if (visuals.timeline_mode == modes[i]) { visuals.timeline_mode = modes[(i + 1) % 3]; break; }
      say("Timeline: " + visuals.timeline_mode);
    } else if (k == "g") open_extensions("games");
    else if (k == "x") open_extensions("");
    else if (k == "?" || k == "h") say(keys_hint(), 8);
    else if (k == "r") redraw = true;
    else if ((k == "m" || k == "+" || k == "=" || k == "-" || k == "a") && client) {
      std::string action = k == "m" ? "toggle-mute" : k == "+" || k == "=" ? "up" : k == "-" ? "down" : "ambient";
      try {
        auto state = sound::ctl(action, env);
        client->checked = 0.0;
        bool ambient = state.ambient && state.mode == "on";
        say(state.label(glyphs.unicode) + (k == "a" ? std::string("  ambient ") + (ambient ? "on" : "off") : ""));
      } catch (const std::exception &e) { say("Sound control unavailable: " + clean(e.what())); }
    }
  }

  std::string preempt_path() const { return getenv_or("DAEMONARCHY_GAMES_PREEMPT", "/tmp/daemonarchy-games.preempt"); }

  // g or x: open the Extensions menu in a tmux window. It never touches the installation.
  void open_extensions(const std::string &category) {
    if (getenv_or("DAEMONARCHY_GAMES", "") == "off") return say("Extensions are turned off.");
    // without tmux (the installer medium's console) the installed games take over the screen; downloadable extensions still need a window
    if (!tmux.active && (category != "games" || !keyboard)) return say("Extensions need the tmux windows, which are not available here.");
    if (monitor.result) return say("The installation has finished.");
    if (access(preempt_path().c_str(), F_OK) == 0) return say("The installation needs your attention first.");
    if (!tmux.active) { play_games = true; return; }
    std::string dir = getenv_or("DAEMONARCHY_INSTALLER_LIBEXEC", "/usr/local/libexec/daemonarchy-installer");
    std::string cmd = shell_quote(dir + "/daemonarchy-extensions") + " menu" + (category.empty() ? "" : " " + category);
    std::string run = "tmux new-window -n extensions " + shell_quote(cmd) + " >/dev/null 2>&1";
    if (system(run.c_str()) != 0) say("Could not open the extensions window.");
  }

  // Ask the games to stop whenever the installation or the operator's attention needs the screen.
  void games_control() {
    double now = monotonic_now();
    if (now - games_checked < 0.5) return;
    games_checked = now;
    std::string reason;
    if (monitor.result) reason = "finished";
    else if (pairing_pending()) reason = "pairing";
    std::string path = preempt_path();
    bool exists = access(path.c_str(), F_OK) == 0;
    if (!reason.empty() && !exists) { std::ofstream f(path); f << reason << '\n'; }
    else if (reason.empty() && exists) unlink(path.c_str());
    if (reason.empty()) { games_asked = -1; games_killed = false; }
    else if (games_asked < 0) games_asked = now;
    else if (now - games_asked > 1.5 && !games_killed && tmux.active) {
      games_killed = true;  // backstop: an extensions window still open well after the request is closed for it
      for (const char *name : {"extensions", "games"}) {
        std::string run = std::string("tmux kill-window -t =") + name + " >/dev/null 2>&1";
        (void)!system(run.c_str());
      }
    }
  }

  bool play_games = false;   // set by 'g' without tmux; the loop gives the terminal to daemonarchy-games

  void feed_sound(const Frame &f) {
    if (!director) return;
    try {
      ActivityValues *cur = activity && activity->current ? &*activity->current : nullptr;
      static const std::map<std::string, double> none;
      director->feed(monitor.events.rows, monitor.result.has_value(), cur, activity ? activity->peaks : none);
    } catch (...) { director.reset(); }
    (void)f;
  }

  std::string sound_label(bool short_form) {
    if (!client) return "";
    double now = monotonic_now();
    if (now - label_at > 1.0) {
      label_at = now;
      try { client->state.refresh(); } catch (...) { return ""; }
    }
    return short_form ? client->state.short_label(glyphs.unicode) : client->state.label(glyphs.unicode);
  }

  std::pair<std::string, Color> footer(const Frame &f) {
    double now = monotonic_now();
    if (now < message_until) return {message, YELLOW};
    if (pairing_pending())
      return {std::string("Remote agent pairing request waiting: ") +
                  (tmux.active ? "press C-b R" : "run remote-debug listen in a shell") + " to review it", YELLOW};
    if (f.done() && tmux.other_panes(now))
      return {"Installation finished. Close the other panes and windows to continue (exit in a shell, C-b x, C-b &).", GREEN};
    if (f.done() && *monitor.result != 0 && hold)
      return {"The installation failed (exit " + std::to_string(*monitor.result) +
                  "). Press any key for the summary, the logs and what to do next.", RED};
    return {keys_hint(), GRAY};
  }

  Canvas frame(int width, int height, const Frame &f) {
    Canvas canvas(width, height);
    visuals.draw(canvas, 0, 0, width, height - 1, f, style);
    auto [text, color] = footer(f);
    std::string label = sound_label(width < 100);
    int room = width - 1;
    bool important = text != keys_hint();
    if (!label.empty() && room - ulen(label) - 2 >= (important ? ulen(text) : 20)) {
      room -= ulen(label) + 2;
      bool muted = label.find("muted") != std::string::npos || label.find(" off") != std::string::npos;
      put(canvas, width - 1 - ulen(label), height - 1, label, st(muted ? GRAY : PURPLE, !muted));
    }
    put(canvas, 0, height - 1, cut(text, std::max(0, room)), st(color));
    return canvas;
  }

  void render(Screen &screen) {
    auto [cols, rows] = terminal_size(1);
    int width = std::max(10, std::min(cols, 400)), height = std::max(3, std::min(rows, 200));
    double now = monotonic_now();
    Frame f{monitor, monitor.snapshot(), activity.get()};
    visuals.advance(f, now);
    games_control();
    Canvas canvas = frame(width, height, f);
    double age = now - started;
    if (!reduced && age < 0.45)  // the screen opens like a curtain, rows appearing top to bottom
      for (int row = static_cast<int>(canvas.height * age / 0.45); row < canvas.height; ++row) canvas.fill(0, row, canvas.width, 1);
    screen.present(canvas);
    last_width = width;
  }

  Monitor &monitor;
  std::shared_ptr<Activity> activity;
  RunOptions options;
  Env env;
  bool keyboard, reduced;
  Glyphs glyphs;
  Colors colors;
  Tmux tmux;
  Visuals visuals;
  std::string style, message;
  double message_until = 0, interrupt_at = -1e9, games_checked = -1e9, games_asked = -1, started = 0, label_at = -1e9;
  bool games_killed = false, redraw = false, hold = false;
  std::optional<int> quit;
  int last_width = 80;
  std::unique_ptr<sound::Client> client;
  std::unique_ptr<sound::Director> director;
  std::string input;
  double input_at = 0;
};

void write_summary(const std::string &path, const std::vector<std::string> &rows) {
  if (path.empty()) return;
  std::string body;
  for (auto &r : rows) { body += r; body += '\n'; }
  dposix::WriteOptions opt;
  opt.fsync_file = false;
  (void)dposix::write_file_atomic(path, body, opt);
}
}  // namespace

// The installed games on this terminal while the installation goes on (it runs as a farmd job; only this screen waits). The games are stopped as soon as
// the installation has a result or a pairing waits for the operator, and the progress screen comes back.
static void run_games(Monitor &monitor, App &app) {
  std::string bin = app.getenv_or("DAEMONARCHY_GAMES_BIN", "/usr/bin/daemonarchy-games");
  if (access(bin.c_str(), X_OK) != 0) return app.say("No games are installed on this medium.");
  struct termios tty;
  bool have_tty = tcgetattr(0, &tty) == 0;
  if (have_tty) {
    struct termios cooked = tty;
    cooked.c_lflag |= ICANON | ECHO | ISIG;
    cooked.c_iflag |= ICRNL;
    tcsetattr(0, TCSANOW, &cooked);
  }
  std::cout.flush();
  pid_t pid = fork();
  if (pid == 0) {
    execl(bin.c_str(), "daemonarchy-games", (char *)nullptr);
    _exit(127);
  }
  int status = 0;
  while (pid > 0 && waitpid(pid, &status, WNOHANG) == 0) {
    monitor.poll();
    Frame f{monitor, monitor.snapshot(), nullptr};
    app.feed_sound(f);
    if (monitor.result || app.pairing_pending() || g_signal) {
      kill(pid, SIGTERM);
      for (int i = 0; i < 20 && waitpid(pid, &status, WNOHANG) == 0; ++i) usleep(100000);
      if (waitpid(pid, &status, WNOHANG) == 0) { kill(pid, SIGKILL); waitpid(pid, &status, 0); }
      break;
    }
    usleep(200000);
  }
  if (have_tty) tcsetattr(0, TCSAFLUSH, &tty);
}

int run_interactive(Monitor &monitor, std::shared_ptr<Activity> activity, const RunOptions &options, bool &finished) {
  Env env = environment();
  std::string tty;
  if (const char *t = ttyname(1)) tty = t;
  bool console = (env.count("DAEMONARCHY_CONSOLE") ? env["DAEMONARCHY_CONSOLE"] : tty.rfind("/dev/ttyv", 0) == 0 ? "vt" : "") == "vt";
  bool keyboard = false;
  struct termios saved{};
  bool have_saved = false;
  if (isatty(0)) {
    const char *in = ttyname(0);
    keyboard = in && tty == in;
  }
  if (keyboard && tcgetattr(0, &saved) == 0) {
    struct termios mode = saved;
    mode.c_iflag &= ~(IXON | ICRNL);
    mode.c_lflag &= ~(ICANON | ECHO | ISIG | IEXTEN);
    mode.c_cc[VMIN] = 0;
    mode.c_cc[VTIME] = 0;
    have_saved = tcsetattr(0, TCSANOW, &mode) == 0;
  }
  if (!have_saved) keyboard = false;
  App app(monitor, activity, options, keyboard, console, env);
  const char *unattended = getenv("DAEMONARCHY_UNATTENDED");
  app.hold = keyboard && !(unattended && std::string(unattended) == "1");
  double fps = app.reduced ? 1.0 : 10.0;
  if (const char *e = getenv("DAEMONARCHY_FPS")) { try { fps = std::max(1.0, std::min(20.0, std::stod(e))); } catch (...) {} }
  double celebrate = app.reduced ? 2.0 : 4.0;
  if (const char *e = getenv("DAEMONARCHY_CELEBRATE")) { try { celebrate = std::max(0.0, std::min(30.0, std::stod(e))); } catch (...) {} }
  std::signal(SIGINT, on_signal);
  std::signal(SIGTERM, on_signal);
  std::signal(SIGHUP, on_signal);
  auto screen = std::make_unique<Screen>(std::cout, app.colors, std::make_pair(0, 0), true, std::nullopt, true);
  int code = 1;
  finished = false;
  bool failed_ui = false;
  std::string error;
  double next_frame = 0, celebrate_until = -1, held_input = 0;
  try {
    screen->enter();
    for (;;) {
      if (g_signal) { code = 128 + g_signal; break; }
      monitor.poll();
      double now = monotonic_now();
      if (now >= next_frame) {
        if (app.redraw) {
          app.redraw = false;
          screen->leave(true);
          screen = std::make_unique<Screen>(std::cout, app.colors, std::make_pair(0, 0), true, std::nullopt, true);
          screen->enter();
        }
        double t0 = monotonic_now();
        Frame f{monitor, monitor.snapshot(), activity.get()};
        app.feed_sound(f);
        app.render(*screen);
        std::cout.flush();
        double cost = monotonic_now() - t0;
        next_frame = now + std::max(1.0 / fps, cost * 4);
      }
      if (app.quit) { code = *app.quit; break; }
      if (app.play_games) {
        app.play_games = false;
        screen->leave(true);
        run_games(monitor, app);
        app.redraw = false;
        screen = std::make_unique<Screen>(std::cout, app.colors, std::make_pair(0, 0), true, std::nullopt, true);
        screen->enter();
        next_frame = 0;
        continue;
      }
      bool waiting_for_panes = monitor.result && app.tmux.other_panes(now) > 0;
      if (monitor.result && !waiting_for_panes) {
        if (celebrate_until < 0) {
          // Hold the finale briefly; any key skips it. A failure waits for a key unless nobody is there (unattended).
          celebrate_until = monotonic_now() + celebrate;
          if (*monitor.result != 0 && app.hold) celebrate_until = INFINITY;
          held_input = app.input_at;
        }
        if (monotonic_now() >= celebrate_until || app.input_at != held_input) {
          code = *monitor.result;  // the installer's own result decides; warnings never change it
          finished = true;
          Frame f{monitor, monitor.snapshot(), activity.get()};
          app.feed_sound(f);
          app.render(*screen);
          break;
        }
      }
      double timeout = std::max(0.0, std::min(next_frame - monotonic_now(), 0.1));
      if (!app.input.empty() && monotonic_now() - app.input_at > 0.05) {
        auto d = decode_keys(app.input, true);
        app.input = d.second;
        for (auto &k : d.first) app.key(k);
      }
      if (keyboard) {
        struct pollfd p{0, POLLIN, 0};
        if (poll(&p, 1, static_cast<int>(timeout * 1000)) > 0) {
          char buf[4096];
          ssize_t n = read(0, buf, sizeof buf);
          if (n > 0) {
            app.input.append(buf, n);
            app.input_at = monotonic_now();
            auto d = decode_keys(app.input, false);
            app.input = d.second;
            for (auto &k : d.first) app.key(k);
            next_frame = 0;
          } else if (n == 0) keyboard = false;
        }
      } else usleep(static_cast<useconds_t>(timeout * 1e6));
    }
  } catch (const std::exception &e) {
    failed_ui = true;
    error = e.what();
    code = 1;
  }
  if (have_saved) tcsetattr(0, TCSANOW, &saved);
  screen->leave();
  std::cout << "\n";
  if (failed_ui) std::cerr << "Dashboard unavailable: " << clean(error) << "\n";
  else if (monitor.result) {
    auto rows = final_summary(monitor, app.style, app.last_width, options.log);
    if (!options.summary_file.empty()) write_summary(options.summary_file, rows);
    else for (auto &r : rows) std::cout << r << "\n";
  }
  std::cout.flush();
  return code;
}

}  // namespace dainstall
