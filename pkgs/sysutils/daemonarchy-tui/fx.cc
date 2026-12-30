#include "fx.h"

#include <termios.h>
#include <time.h>
#include <unistd.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>

#include "system/visual/davisual.hpp"
#include "system/visual/gfx.hpp"

namespace dtui::fx {

using namespace davisual;

Caps detect(int out_fd, int cols, int rows, bool color) {
  Caps c;
  const char *mode = getenv("DAEMONARCHY_FX");
  if (mode && !strcmp(mode, "off")) return c;
  if (!color || cols < 40 || rows < 16) return c;
  const char *rm = getenv("DAEMONARCHY_REDUCED_MOTION");
  if (rm && *rm && strcmp(rm, "0")) return c;
  const char *t = getenv("TERM");
  bool forced = mode && !strcmp(mode, "on");
  if (!forced && (!isatty(out_fd) || !t || !*t || !strcmp(t, "dumb"))) return c;
  // A serial line is too slow for whole-screen frames (a transition is about 100 KB): its screens are drawn as they are.
  if (!forced) {
    const char *name = ttyname(out_fd);
    if (name && (strstr(name, "/ttyu") || strstr(name, "/cuau") || strstr(name, "/ttyS") || strstr(name, "/ttyUSB") || strstr(name, "/ttyACM"))) return c;
  }
  Capabilities caps = detect_for(environment(), true, "", cols, rows);   // the same negotiation as every SDK program
  if (!forced && (caps.plain || caps.depth == "none" || !caps.unicode || caps.reduced)) return c;
  c.depth = gfx::cell_depth(caps);
  c.enabled = true;
  return c;
}

namespace {
struct Pix { gfx::Surface s; };

// What a screen's bytes look like, as pixels at the SDK cell block (2 x 4 pixels per cell): replayed, drawn in the console's font and averaged down.
gfx::Surface screen_pixels(const std::string &bytes, int cols, int rows) {
  Canvas cv = gfx::ansi_replay(bytes, cols, rows);
  return gfx::rasterize(cv, "truecolor").reduced(cols * 2, rows * 4);
}

// The terminal output that turns `prev` (null: nothing drawn yet) into the frame `s` for the cell options of the capabilities.
std::string frame_output(const gfx::Surface &s, Canvas *prev, int cols, int rows, const Caps &caps, Canvas *out_canvas) {
  gfx::CellOptions o;
  o.depth = caps.depth;
  Canvas cv(cols, rows);
  gfx::render_cells(s, cv, 0, 0, o);
  Colors colors(caps.depth);
  std::string text;
  for (auto &l : cv.changes(prev, colors, {0, 0}, false)) text += l;
  if (out_canvas) *out_canvas = cv;
  return text;
}
}  // namespace

std::vector<std::string> transition_frames(const std::string &before, const std::string &after, int cols, int rows, const Caps &caps, const std::string &kind, int frames) {
  std::vector<std::string> out;
  gfx::Surface a = screen_pixels(before, cols, rows), b = screen_pixels(after, cols, rows);
  gfx::Transition k = gfx::Transition::Dissolve;
  if (kind == "auto") {
    // A different transition for each depth of the interview, chosen by the size of the change: cheap to compute, varied to look at.
    static const gfx::Transition CYCLE[] = {gfx::Transition::Dissolve, gfx::Transition::WipeRight, gfx::Transition::Iris, gfx::Transition::Blinds};
    static unsigned n = 0;
    k = CYCLE[n++ % 4];
  } else if (!gfx::transition_kind(kind, &k)) {
    k = gfx::Transition::Fade;
  }
  Canvas shown(cols, rows);
  bool have = false;
  for (int i = 1; i < frames; ++i) {
    double t = static_cast<double>(i) / frames;
    gfx::Surface f = gfx::transition(a, b, k, t, 7u);
    Canvas next(cols, rows);
    out.push_back(frame_output(f, have ? &shown : nullptr, cols, rows, caps, &next));
    shown = next;
    have = true;
  }
  out.push_back("\x1b[0m\x1b[2J" + after);   // the real screen, exactly
  return out;
}

std::vector<std::string> intro_frames(const std::vector<std::string> &logo, int cols, int rows, const Caps &caps, int frames) {
  std::vector<std::string> out;
  // The logo as coverage: its cells in white on black, in the console font, averaged to the cell block.
  Canvas lc(cols, rows);
  for (auto &line : lc.chars) std::fill(line.begin(), line.end(), U' ');
  int lw = 0;
  for (auto &l : logo) lw = std::max(lw, static_cast<int>(utf32(l).size()));
  int top = std::max(0, (rows - static_cast<int>(logo.size())) / 2 - 2), left = std::max(0, (cols - lw) / 2);
  for (size_t i = 0; i < logo.size(); ++i) lc.put(left, top + static_cast<int>(i), logo[i], Style(WHITE, std::nullopt, true));
  gfx::Surface cover = gfx::rasterize(lc, "truecolor").reduced(cols * 2, rows * 4);
  const int W = cols * 2, H = rows * 4;
  gfx::Sparks sparks(21, 30.0);
  Canvas shown(cols, rows);
  bool have = false;
  const std::vector<gfx::Px> stops = {gfx::parse_hex("#ff4646"), gfx::parse_hex("#e63290"), gfx::parse_hex("#845df9")};
  for (int i = 0; i <= frames; ++i) {
    double t = static_cast<double>(i) / frames;
    double e = gfx::ease::cubic_in_out(std::min(1.0, t * 1.25));   // the sweep takes the first 80 percent, the rest settles
    gfx::Surface s(W, H, gfx::Px{0, 0, 0, 255});
    double front = e * (W + 24) - 12;
    for (int y = 0; y < H; ++y)
      for (int x = 0; x < W; ++x) {
        gfx::Px c = cover.px[static_cast<size_t>(y) * W + x];
        if (c.a == 0 || (c.r < 8 && c.g < 8 && c.b < 8)) continue;
        double lit = std::max(0.0, std::min(1.0, (front - x) / 12.0));
        if (lit <= 0) continue;
        double cvg = c.r / 255.0;
        gfx::Px col = gfx::lerp(stops[0], stops[2], static_cast<double>(y - top * 4) / std::max(1, static_cast<int>(logo.size()) * 4));
        double band = std::exp(-std::pow((front - x) / 6.0, 2.0));   // the light that passes over the letters
        gfx::Px px = gfx::lerp(col, gfx::Px{255, 255, 255, 255}, std::min(1.0, 0.9 * band));
        s.px[static_cast<size_t>(y) * W + x] = gfx::scale(px, cvg * lit);
      }
    if (i < frames) {
      sparks.emit(front, top * 4 + logo.size() * 2.0 + (i % 5) * 3.0 - 6, 3, 26, 0.5, gfx::Px{255, 230, 200, 255}, 120, 0);
      sparks.step(1.0 / 30);
      s.gradient_radial(front, top * 4 + logo.size() * 2.0, 18, gfx::Px{255, 220, 255, 60}, gfx::Px{255, 220, 255, 0});
      sparks.draw(s, 1.2);
    }
    Canvas next(cols, rows);
    out.push_back(frame_output(s, have ? &shown : nullptr, cols, rows, caps, &next));
    shown = next;
    have = true;
  }
  return out;
}

void play(const std::vector<std::string> &frames, const Put &put, double spf, const Sleep &sleep) {
  for (auto &f : frames) {
    put(f);
    if (sleep) sleep(spf);
    else {
      struct timespec ts;
      ts.tv_sec = static_cast<time_t>(spf);
      ts.tv_nsec = static_cast<long>((spf - std::floor(spf)) * 1e9);
      nanosleep(&ts, nullptr);
    }
  }
}

}  // namespace dtui::fx
