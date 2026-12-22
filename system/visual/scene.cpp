// SPDX-License-Identifier: BSD-2-Clause
// Inline flourishes, scenes and the loop that runs them, and arcade helpers.
#include <algorithm>
#include <cstdio>
#include <ostream>

#include "davisual.hpp"

namespace davisual {

namespace inline_fx {
static void nap(Clock& clock, double s) { if (s > 0) clock.sleep(s); }
static std::string pad(int left) { return std::string(static_cast<size_t>(std::max(0, left)), ' '); }

void type_line(const Capabilities& caps, const Colors& colors, const Write& write, Clock& clock, const std::string& text, int left,
               const std::vector<Color>* stops, double per_char, double limit) {
  const std::vector<Color>& st = stops ? *stops : LOGO;
  if (caps.plain || caps.reduced) { write(pad(left) + text + "\n"); return; }
  std::u32string t = utf32(text);
  double step = std::min(per_char, limit / std::max<size_t>(1, t.size()));
  write(pad(left));
  for (size_t i = 0; i < t.size(); ++i) {
    Color c = gradient(st, static_cast<double>(i) / std::max<size_t>(1, t.size() - 1));
    write(colors.sgr(Style(c, std::nullopt, true)) + utf8(t[i]));
    nap(clock, step);
  }
  write(colors.sgr() + "\n");
}
void result_line(const Capabilities& caps, const Colors& colors, const Write& write, Clock& clock, bool ok, const std::string& text, int left) {
  std::string p = pad(left);
  std::string mark = caps.unicode ? (ok ? "√" : "×") : (ok ? "ok" : "x");
  Color color = ok ? GREEN : RED;
  if (caps.plain || caps.reduced) { write(p + mark + " " + text + "\n"); return; }
  std::vector<std::string> sparkle = caps.unicode ? std::vector<std::string>{"☼", "*", "+", mark} : std::vector<std::string>{"*", "+", ".", mark};
  for (size_t i = 0; i < sparkle.size(); ++i) {
    bool last = i + 1 == sparkle.size();
    write("\r" + p + colors.sgr(Style(last ? color : YELLOW, std::nullopt, true)) + sparkle[i] + colors.sgr() + " " +
          colors.sgr(Style(last ? WHITE : GRAY, std::nullopt, false)) + text + colors.sgr());
    nap(clock, last ? 0 : 0.05);
  }
  write("\n");
}
void pulse_line(const Capabilities& caps, const Colors& colors, const Write& write, Clock& clock, const std::string& text, int left) {
  std::string p = pad(left), mark = caps.unicode ? "▲" : "!";
  std::string line = " " + mark + " " + text + " " + mark + " ";
  if (caps.plain || caps.reduced) { write(p + line + "\n"); return; }
  for (int i = 0; i < 6; ++i) {
    Style s = i % 2 == 0 ? Style(WHITE, RED, true) : Style(RED, std::nullopt, true);
    write("\r" + p + colors.sgr(s) + line + colors.sgr());
    nap(clock, 0.15);
  }
  write("\r" + p + colors.sgr(Style(WHITE, RED, true)) + line + colors.sgr() + "\n");
}
}  // namespace inline_fx

Context::Context(Capabilities* c, std::shared_ptr<Audio> a, std::shared_ptr<Clock> k)
    : caps(c), colors(c->depth), glyphs(c->unicode), audio(a ? a : std::make_shared<NullAudio>()),
      clock(k ? k : std::make_shared<MonotonicClock>()) {}

RunResult run_scene(Scene& scene, Capabilities& caps, std::ostream& out, Source& source, const RunOptions& o) {
  Context ctx(&caps, o.audio, o.clock);
  if (caps.plain) {
    for (auto& line : scene.plain_lines(ctx)) out << line << "\n";
    out.flush();
    out.clear();
    return {"plain", "", "", 0};
  }
  std::unique_ptr<Screen> own;
  Screen* screen = o.screen;
  if (!screen) { own = std::make_unique<Screen>(out, ctx.colors); screen = own.get(); }
  double frame_time = 1.0 / std::max(1, o.fps);
  bool paused = false;
  int frames = 0;
  double last = ctx.clock->now();
  scene.start(ctx);
  screen->enter();
  auto finish = [&](const char* reason) {
    screen->leave(!o.keep);
    ctx.audio->close();
    return RunResult{reason, scene.result, scene.failure, frames};
  };
  auto has = [](const std::vector<std::string>& v, const char* s) { return std::find(v.begin(), v.end(), s) != v.end(); };
  for (;;) {
    if (o.preempt && o.preempt()) return finish("preempted");
    if (o.max_frames && frames >= *o.max_frames) return finish("done");
    if (o.size) { auto s = o.size(); caps.width = s.first; caps.height = s.second; }
    auto actions = source.poll(0.0);
    if (has(actions, "quit") || has(actions, "back")) return finish("quit");
    if (source.eof) return finish("eof");
    if (has(actions, "pause")) paused = !paused;
    if (has(actions, "mute")) ctx.audio->muted = !ctx.audio->muted;
    double now = ctx.clock->now();
    double dt = std::min(MAX_STEP, std::max(0.0, now - last));
    last = now;
    if (o.suspended && o.suspended()) { ctx.clock->sleep(0.25); continue; }
    Canvas canvas = screen->canvas(caps.width, caps.height);
    bool too_small = caps.small() || (scene.min_size && (caps.width < scene.min_size->first || caps.height < scene.min_size->second));
    if (screen->full() && too_small) {
      std::string text = scene.min_size ? "Terminal too small: need " + std::to_string(scene.min_size->first) + "x" + std::to_string(scene.min_size->second)
                                        : "Terminal too small";
      std::u32string t = utf32(text).substr(0, canvas.width);
      canvas.put(std::max(0, (canvas.width - static_cast<int>(t.size())) / 2), canvas.height / 2, t, Style(WHITE, std::nullopt, true));
    } else {
      if (!paused) {
        std::vector<std::string> passed;
        for (auto& a : actions) if (a != "pause" && a != "mute") passed.push_back(a);
        scene.update(dt, ctx, passed);
      }
      scene.draw(canvas, ctx);
      if (paused) canvas.put(std::max(0, (canvas.width - 8) / 2), canvas.height - 2, " PAUSED ", Style(GRAY, std::nullopt, true));
    }
    screen->present(canvas);
    ++frames;
    if (scene.done) return finish("done");
    double spent = ctx.clock->now() - now;
    ctx.clock->sleep(frame_time - spent);
  }
}

// ---- arcade ----
int FixedStep::steps(double dt) {
  carry_ += dt;
  int count = 0;
  while (carry_ >= step_ && count < limit_) { carry_ -= step_; ++count; }
  if (count == limit_) carry_ = 0.0;  // fell behind: drop the backlog rather than spiral
  return count;
}
Rect playfield(const Canvas& canvas, int width, int height) {
  Rect area(0, 1, canvas.width, canvas.height - 2);
  return area.centered(std::min(width, canvas.width - 2), std::min(height, canvas.height - 3));
}
void frame(Canvas& canvas, const Rect& r, const Context& ctx, const Style& style) {
  canvas.box(r.x - 1, r.y - 1, r.w + 2, r.h + 2, ctx.glyphs, style);
}
void hud(Canvas& canvas, const Context& ctx, const std::string& title, int score, int lives, int level) {
  canvas.put(0, 0, std::string(static_cast<size_t>(canvas.width), ' '));
  canvas.put(1, 0, title, Style(CYAN, std::nullopt, true));
  std::string heart = ctx.glyphs.unicode ? "♥" : "*";
  int tl = static_cast<int>(utf32(title).size());
  std::string text;
  for (int labels = 1; labels >= 0; --labels) {
    char buf[32];
    std::snprintf(buf, sizeof buf, "%06d", score);
    std::vector<std::string> parts{labels ? std::string("SCORE ") + buf : std::string(buf)};
    if (level >= 0) parts.push_back(labels ? "LEVEL " + std::to_string(level) : "L" + std::to_string(level));
    if (lives >= 0) { std::string h = labels ? "LIVES " : ""; for (int i = 0; i < lives; ++i) h += heart; parts.push_back(h); }
    text.clear();
    for (size_t i = 0; i < parts.size(); ++i) text += (i ? (labels ? "   " : " ") : "") + parts[i];
    if (tl + static_cast<int>(utf32(text).size()) + 4 <= canvas.width || !labels) break;
  }
  std::u32string t = utf32(text);
  int room = std::max(0, canvas.width - tl - 4);
  if (static_cast<int>(t.size()) > room) t.resize(room);
  canvas.put(std::max(tl + 3, canvas.width - static_cast<int>(utf32(text).size()) - 1), 0, t, Style(WHITE, std::nullopt, true));
}
void footer(Canvas& canvas, const std::string& text) {
  std::u32string t = utf32(text);
  canvas.put(std::max(0, (canvas.width - static_cast<int>(t.size())) / 2), canvas.height - 1, t.substr(0, canvas.width), Style(GRAY));
}
void banner(Canvas& canvas, const std::string& text, const std::string& sub, bool good) {
  int row = canvas.height / 2;
  Color color = good ? GREEN : RED;
  canvas.put(std::max(0, (canvas.width - static_cast<int>(utf32(text).size())) / 2), row, text, Style(color, std::nullopt, true));
  if (!sub.empty()) canvas.put(std::max(0, (canvas.width - static_cast<int>(utf32(sub).size())) / 2), row + 2, sub, Style(YELLOW));
}

}  // namespace davisual
