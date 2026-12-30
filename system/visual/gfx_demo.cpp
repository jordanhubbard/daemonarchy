// SPDX-License-Identifier: BSD-2-Clause
// gfx-demo DIR: render the pixel layer's showcase scene and the same scene through each terminal-cell mode, as PNG files in DIR.
// The cell frames are rasterised the way the vt(4) console draws them (see gfx::rasterize), so what is written is what the screen shows.
#include <cstdio>
#include <string>

#include "system/visual/gfx.hpp"

using namespace davisual;
using namespace davisual::gfx;

// A scene drawn at the pixel size `w` x `h` (a multiple of the cell block).
static Surface scene(int w, int h, double t) {
  Surface s(w, h, Px{0, 0, 0, 255});
  s.gradient_v(0, 0, w, h, {parse_hex("#0b1030"), parse_hex("#3a1f6e"), parse_hex("#c2417a"), parse_hex("#f59b4b")});
  double cx = w * 0.72, cy = h * (0.62 - 0.1 * t);
  s.gradient_radial(cx, cy, h * 0.55, Px{255, 200, 120, 200}, Px{255, 120, 60, 0});
  s.disc(cx, cy, h * 0.17, parse_hex("#ffe9a8"));
  s.rect(0, static_cast<int>(h * 0.72), w, h - static_cast<int>(h * 0.72), parse_hex("#120a24"));
  for (int i = 0; i < 9; ++i) {  // a ridge of triangles
    double x0 = i * w / 8.0 - w / 16.0, pk = h * (0.55 + 0.06 * ((i * 7) % 4));
    s.polygon({{x0, h * 0.74}, {x0 + w / 8.0, pk}, {x0 + w / 4.0, h * 0.74}}, parse_hex("#1c1038"));
  }
  s.ring(w * 0.2, h * 0.3, h * 0.12, 1.5, Px{255, 255, 255, 160});
  s.line(w * 0.05, h * 0.85, w * 0.45, h * 0.78, parse_hex("#5be0ff"), 1.5);
  draw_text_gradient(s, w / 20, h / 14, "DAEMONARCHY", {parse_hex("#ffffff"), parse_hex("#ff7a90"), parse_hex("#845df9")}, std::max(1, h / 48), true);
  return s;
}

int main(int argc, char** argv) {
  std::string dir = argc > 1 ? argv[1] : ".";
  const int cols = 80, rows = 25;
  Surface px = scene(cols * 2, rows * 4, 0.3);  // 160x100 pixels: 2x4 per cell
  write_png(scene(640, 400, 0.3), dir + "/pixels-640x400.png");
  struct Case { const char* name; CellOptions o; };
  CellOptions a; a.depth = "truecolor"; a.mode = CellMode::Quad;
  CellOptions b; b.depth = "16"; b.mode = CellMode::Quad; b.shades = true;
  CellOptions c; c.depth = "16"; c.mode = CellMode::Quad; c.shades = false;
  CellOptions d; d.depth = "16"; d.mode = CellMode::Half; d.shades = false;
  CellOptions e; e.depth = "16"; e.mode = CellMode::Braille;
  CellOptions f; f.depth = "256"; f.mode = CellMode::Quad;
  for (auto& k : std::vector<Case>{{"cells-truecolor-quad", a}, {"cells-16-quad-shades", b}, {"cells-16-quad", c}, {"cells-16-half", d}, {"cells-16-braille", e}, {"cells-256-quad", f}}) {
    int pw = cell_pixels_w(k.o.mode), ph = cell_pixels_h(k.o.mode);
    Surface s = scene(cols * pw, rows * ph, 0.3);
    Canvas cv(cols, rows);
    render_cells(s, cv, 0, 0, k.o);
    write_png(rasterize(cv, k.o.depth == "16" ? "16" : "truecolor"), dir + "/" + k.name + ".png");
  }
  // Transition strip: dissolve, iris and wipe at t = 0.5 between two scenes.
  Surface s1 = scene(320, 200, 0.0), s2 = scene(320, 200, 1.0);
  s2.gradient_v(0, 0, 320, 200, {parse_hex("#021a12"), parse_hex("#0c5a3a"), parse_hex("#7be0a0")});
  draw_text(s2, 40, 90, "INSTALLING", Px{255, 255, 255, 255}, 3, true);
  Surface strip(960, 200);
  int i = 0;
  for (auto k : {Transition::Dissolve, Transition::Iris, Transition::WipeRight}) strip.blit(transition(s1, s2, k, 0.5), 320 * i++, 0);
  write_png(strip, dir + "/transitions.png");
  return 0;
}
