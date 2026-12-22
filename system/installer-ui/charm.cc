// SPDX-License-Identifier: BSD-2-Clause
#include "system/installer-ui/charm.h"

#include <atomic>
#include <cmath>
#include <csignal>
#include <fstream>
#include <iostream>
#include <map>

#include "system/installer-ui/sound.h"

namespace dainstall::charm {

using namespace davisual;

namespace {
using Frames = std::map<std::string, std::vector<std::string>>;
const Frames &unicode_frames() {
  static const Frames f = {
      {"idle", {" ▲     ▲ Ψ ", "▐█▀▀▀▀▀█▌│ ", "▐█ ● ● █▌│ ", "▐█  ▼  █▌┘ ", " ▀█▄▄▄█▀   "}},
      {"blink", {" ▲     ▲ Ψ ", "▐█▀▀▀▀▀█▌│ ", "▐█ ─ ─ █▌│ ", "▐█  ▼  █▌┘ ", " ▀█▄▄▄█▀   "}},
      {"work", {" ▲     ▲   ", "▐█▀▀▀▀▀█▌ Ψ", "▐█ ● ● █▌ │", "▐█  ▼  █▌─┘", " ▀█▄▄▄█▀   "}},
      {"left", {" ▲     ▲ Ψ ", "▐█▀▀▀▀▀█▌│ ", "▐█● ●  █▌│ ", "▐█  ▼  █▌┘ ", " ▀█▄▄▄█▀   "}},
      {"right", {" ▲     ▲ Ψ ", "▐█▀▀▀▀▀█▌│ ", "▐█  ● ●█▌│ ", "▐█  ▼  █▌┘ ", " ▀█▄▄▄█▀   "}},
      {"happy", {"☼▲     ▲ Ψ☼", "▐█▀▀▀▀▀█▌│ ", "▐█ ^ ^ █▌│ ", "▐█ ╰─╯ █▌┘ ", " ▀█▄▄▄█▀   "}},
      {"sad", {" ▲     ▲   ", "▐█▀▀▀▀▀█▌  ", "▐█ × × █▌  ", "▐█ ╭─╮ █▌Ψ ", " ▀█▄▄▄█▀ │ "}},
  };
  return f;
}
const Frames &ascii_frames() {
  static const Frames f = {
      {"idle", {" /\\   /\\ Y ", "| o   o | | ", "|   v   |-' ", " \\_____/    ", "            "}},
      {"blink", {" /\\   /\\ Y ", "| -   - | | ", "|   v   |-' ", " \\_____/    ", "            "}},
      {"work", {" /\\   /\\   ", "| o   o |  Y", "|   v   |--'", " \\_____/    ", "            "}},
      {"left", {" /\\   /\\ Y ", "|o   o  | | ", "|   v   |-' ", " \\_____/    ", "            "}},
      {"right", {" /\\   /\\ Y ", "|  o   o| | ", "|   v   |-' ", " \\_____/    ", "            "}},
      {"happy", {"*/\\   /\\ Y*", "| ^   ^ | | ", "|  \\_/  |-' ", " \\_____/    ", "            "}},
      {"sad", {" /\\   /\\   ", "| x   x |   ", "|  /-\\  | Y ", " \\_____/  | ", "            "}},
  };
  return f;
}

}  // namespace

const std::vector<std::string> &mascot_frame(const std::string &expression, bool unicode) {
  const Frames &f = unicode ? unicode_frames() : ascii_frames();
  auto it = f.find(expression);
  return it != f.end() ? it->second : f.at("idle");
}

Style mascot_style(char32_t ch, int row, int col) {
  auto in = [&](const char32_t *set) {
    for (; *set; ++set)
      if (*set == ch) return true;
    return false;
  };
  if (in(U"☼*")) return Style(YELLOW);
  if (col >= 9) return Style(YELLOW);
  if (row == 0) return Style(RED);
  if (in(U"●^─×ox-v▼╰╯╭╮_") && row >= 1 && row <= 3 && col >= 2 && col <= 6) return Style(WHITE);
  return Style(row < 3 ? MAGENTA : PURPLE);
}

std::string mascot_expression(double now, const std::string &mood, double level, bool reduced) {
  if (mood == "happy" || mood == "sad") return mood;
  if (reduced) return "idle";
  if (mood == "waiting") {
    static const char *seq[] = {"left", "idle", "right", "idle", "blink", "idle"};
    return seq[static_cast<int>(now * 1.6) % 6];
  }
  if (mood == "working" && level > 0.05) return std::sin(now * (2 + 10 * level)) > 0 ? "work" : "idle";
  return std::fmod(now, 4.0) < 0.15 ? "blink" : "idle";
}

Term::Term(std::ostream &o, Capabilities c, std::shared_ptr<davisual::Clock> k, std::function<void(const std::string &)> p)
    : out(o), caps(std::move(c)), colors(caps.depth), clock(std::move(k)), play(std::move(p)) {
  if (!play) {
    play = [](const std::string &cue) {
      try {
        sound::Client().play(cue);
      } catch (...) {
      }
    };
  }
}

void Term::write(const std::string &text) {
  out << text;
  out.flush();
  out.clear();
}

void transition(Term &t, const std::string &title, int left) {
  t.play("whoosh");
  inline_fx::type_line(t.caps, t.colors, [&](const std::string &s) { t.write(s); }, *t.clock, title, left, &LOGO);
}

void result(Term &t, bool ok, const std::string &text, int left) {
  t.play(ok ? "net_ok" : "net_fail");
  inline_fx::result_line(t.caps, t.colors, [&](const std::string &s) { t.write(s); }, *t.clock, ok, text, left);
}

void warn(Term &t, const std::string &text, int left) {
  t.play("warn");
  inline_fx::pulse_line(t.caps, t.colors, [&](const std::string &s) { t.write(s); }, *t.clock, text, left);
}

namespace {
void draw_mascot(Canvas &c, int x, int y, const std::string &expr, bool unicode) {
  c.sprite(x, y, mascot_frame(expr, unicode), [](char32_t ch, int row, int col) {
    Style s = mascot_style(ch, row, col);
    s.bold = true;
    return s;
  }, 0);
}

class Cheer : public Scene {
 public:
  Cheer(std::string t, std::string s) : title_(std::move(t)), sub_(std::move(s)) {}
  void start(Context &ctx) override {
    top_ = std::max(1, ctx.height() / 2 - 4);
    fireworks_ = std::make_unique<Fireworks>(ctx.width(), std::max(1, top_ + 6));
    duration_ = ctx.reduced() ? 0.0 : 1.6;
  }
  void update(double dt, Context &ctx, const std::vector<std::string> &) override {
    age_ += dt;
    if (!ctx.reduced()) fireworks_->step(1.0 / 15);
    done = age_ >= duration_;
  }
  void draw(Canvas &c, Context &ctx) override {
    if (!ctx.reduced())
      for (auto &p : fireworks_->cells(ctx.glyphs.unicode))
        if (p.x >= 0 && p.x < c.width - 1 && p.y >= 0 && p.y < c.height - 1) c.put(p.x, p.y, p.ch, Style(p.color));
    draw_mascot(c, std::max(0, (c.width - MASCOT_W) / 2), top_ - 6, "happy", ctx.glyphs.unicode);
    int tw = static_cast<int>(utf32(title_).size()), sw = static_cast<int>(utf32(sub_).size());
    gradient_text(c, std::max(0, (c.width - tw) / 2), top_, title_, LOGO, age_ * 0.6);
    if (!sub_.empty()) c.put(std::max(0, (c.width - sw) / 2), top_ + 2, sub_, Style(GRAY));
  }
  std::vector<std::string> plain_lines(Context &) override {
    std::vector<std::string> l{title_};
    if (!sub_.empty()) l.push_back(sub_);
    return l;
  }

 private:
  std::string title_, sub_;
  double age_ = 0.0, duration_ = 0.0;
  int top_ = 1;
  std::unique_ptr<Fireworks> fireworks_;
};

class Attract : public Scene {
 public:
  Attract(std::vector<std::string> logo, int mascot_x) : logo_(std::move(logo)), mx_(mascot_x) {
    my_ = std::max(0, static_cast<int>(logo_.size()) - MASCOT_H);
  }
  void update(double dt, Context &, const std::vector<std::string> &) override { age_ += dt; }
  void draw(Canvas &c, Context &ctx) override {
    double shift = ctx.reduced() ? 0.0 : age_ * 0.08;
    for (size_t row = 0; row < logo_.size(); ++row) {
      double t = std::fmod(row / std::max(1.0, logo_.size() - 1.0) + shift, 2.0);
      if (t > 1.0) t = 2.0 - t;
      c.put(0, static_cast<int>(row), logo_[row], Style(gradient(LOGO, t), std::nullopt, true));
    }
    if (mx_ >= 0) draw_mascot(c, mx_, my_, mascot_expression(age_, "waiting", 0.0, ctx.reduced()), ctx.glyphs.unicode);
  }

 private:
  std::vector<std::string> logo_;
  int mx_, my_;
  double age_ = 0.0;
};
}  // namespace

void cheer(Term &t, const std::string &title, const std::string &subtitle) {
  t.play("greeting");
  Cheer scene(title, subtitle);
  NoInput input;
  RunOptions o;
  o.clock = t.clock;
  o.fps = 15;
  o.keep = true;
  run_scene(scene, t.caps, t.out, input, o);
  if (!t.caps.plain) {
    int top = std::max(1, t.caps.height / 2 - 4);
    t.write(ansi::move(0, std::min(t.caps.height, top + 5) - 1) + ansi::cursor(true) + t.colors.sgr());
  }
}

std::vector<std::string> read_logo(const std::string &path) {
  std::ifstream in(path);
  std::vector<std::string> rows;
  std::string line;
  while (rows.size() < 24 && std::getline(in, line)) rows.push_back(line);
  return rows;
}

static int logo_width(const std::vector<std::string> &logo) {
  size_t w = 0;
  for (auto &r : logo) w = std::max(w, utf32(r).size());
  return static_cast<int>(w);
}

void attract(Term &t, const std::string &logo_path, int top, std::function<bool()> stop, int max_frames) {
  if (t.caps.plain) return;
  auto logo = read_logo(logo_path);
  if (logo.empty()) return;
  int width = t.caps.width, lw = logo_width(logo);
  int left = std::max(0, (width - lw) / 2);
  int mx = left + lw + 3 + MASCOT_W < width ? lw + 3 : -1;
  int region = mx >= 0 ? mx + MASCOT_W : lw;
  // An overlay: only the logo and mascot cells are drawn, the host's own text and cursor are left alone.
  Screen screen(t.out, t.colors, {left, top - 1}, false, std::make_pair(std::max(1, region), static_cast<int>(logo.size())));
  Attract scene(logo, mx);
  NoInput input;
  RunOptions o;
  o.clock = t.clock;
  o.fps = t.caps.reduced ? 1 : 8;
  o.preempt = std::move(stop);
  o.screen = &screen;
  o.keep = true;
  if (max_frames >= 0) o.max_frames = max_frames;
  run_scene(scene, t.caps, t.out, input, o);
  t.write(t.colors.sgr());
}

void welcome(Term &t, const std::string &logo_path, int logo_row, int tagline_row, int hint_row,
             const std::string &tagline, const std::string &hint) {
  auto logo = read_logo(logo_path);
  if (t.caps.plain) {
    std::string s;
    for (auto &r : logo) s += r + "\n";
    t.write(s + "\n" + tagline + "\n" + hint + "\n");
    return;
  }
  int width = t.caps.width, left = std::max(0, (width - logo_width(logo)) / 2);
  t.write(ansi::clear() + ansi::cursor(false));
  Screen screen(t.out, t.colors, {0, 0}, false, std::make_pair(width, std::max(1, hint_row)));
  Canvas canvas = screen.canvas(width, hint_row);
  for (size_t i = 0; i < logo.size(); ++i)
    canvas.put(left, logo_row - 1 + static_cast<int>(i), logo[i], Style(RED, std::nullopt, true));
  canvas.put(std::max(0, (width - static_cast<int>(utf32(tagline).size())) / 2), tagline_row - 1, tagline, Style(WHITE));
  canvas.put(std::max(0, (width - static_cast<int>(utf32(hint).size())) / 2), hint_row - 1, hint, Style(GRAY));
  screen.enter();
  screen.present(canvas);
  screen.leave();
}

void logo_frame(Term &t, const std::string &logo_path, int left) {
  auto logo = read_logo(logo_path);
  if (t.caps.plain) {
    std::string s;
    for (auto &r : logo) s += r + "\n";
    t.write(s);
    return;
  }
  int width = t.caps.width, h = static_cast<int>(logo.size()) + 1;
  t.write(ansi::clear());
  Screen screen(t.out, t.colors, {0, 0}, false, std::make_pair(width, h));
  Canvas canvas = screen.canvas(width, h);
  for (size_t i = 0; i < logo.size(); ++i) canvas.put(left, 1 + static_cast<int>(i), logo[i], Style(RED, std::nullopt, true));
  screen.enter();
  screen.present(canvas);
  screen.leave();
  t.write(ansi::move(0, h));
}

namespace {
std::atomic<bool> g_stop{false};
void on_signal(int) { g_stop = true; }
}  // namespace

int run(int argc, char **argv) {
  if (argc < 2) {
    std::cout << "charm: attract|transition|result|warn|cheer|welcome|logo|restore (see charm.h)\n";
    return 0;
  }
  try {
    Term t(std::cout, detect(1), std::make_shared<MonotonicClock>());
    std::string command = argv[1];
    std::vector<std::string> rest(argv + 2, argv + argc);
    int left = 0;
    for (size_t i = 0; i < rest.size(); ++i)
      if (rest[i] == "--left") {
        if (i + 1 < rest.size()) try { left = std::stoi(rest[i + 1]); } catch (...) { left = 0; }
        rest.erase(rest.begin() + i, rest.begin() + std::min(rest.size(), i + 2));
        break;
      }
    auto join = [&](size_t from) {
      std::string s;
      for (size_t i = from; i < rest.size(); ++i) s += (i > from ? " " : "") + rest[i];
      return s;
    };
    std::map<std::string, std::string> opts;
    for (size_t i = 0; i + 1 < rest.size(); i += 2) opts[rest[i]] = rest[i + 1];
    auto num = [&](const char *k, int d) { try { return opts.count(k) ? std::stoi(opts[k]) : d; } catch (...) { return d; } };
    if (command == "transition" && !rest.empty()) transition(t, join(0), left);
    else if (command == "result" && rest.size() >= 2) result(t, rest[0] == "ok" || rest[0] == "0", join(1), left);
    else if (command == "warn" && !rest.empty()) warn(t, join(0), left);
    else if (command == "cheer" && !rest.empty()) cheer(t, rest[0], join(1));
    else if (command == "welcome" && opts.count("--logo"))
      welcome(t, opts["--logo"], num("--logo-row", 1), num("--tagline-row", 1), num("--hint-row", 1), opts["--tagline"], opts["--hint"]);
    else if (command == "logo" && opts.count("--logo")) logo_frame(t, opts["--logo"], num("--left", left));
    else if (command == "restore") t.write(ansi::restore());
    else if (command == "attract" && opts.count("--logo")) {
      std::signal(SIGTERM, on_signal);
      std::signal(SIGINT, on_signal);
      attract(t, opts["--logo"], num("--top", 1), [] { return g_stop.load(); });
    }
  } catch (...) {  // a flourish never fails the installer
  }
  return 0;
}

}  // namespace dainstall::charm
