// SPDX-License-Identifier: BSD-2-Clause
// Terminal-cell backend of the pixel layer: best fit of a block of pixels to (glyph, foreground, background) per cell.
#include <algorithm>
#include <cmath>
#include <unordered_map>

#include "gfx.hpp"

namespace davisual::gfx {

int cell_pixels_w(CellMode m) { return m == CellMode::Half ? 1 : 2; }
int cell_pixels_h(CellMode m) { return m == CellMode::Half ? 2 : 4; }

std::string cell_depth(const Capabilities& caps) {
  if (caps.depth == "truecolor" || caps.depth == "256" || caps.depth == "16") return caps.depth;
  return "8";
}

namespace {
struct Lin { float r = 0, g = 0, b = 0; };
inline Lin tolin(Px p) { return {srgb_to_linear(p.r), srgb_to_linear(p.g), srgb_to_linear(p.b)}; }
inline Px fromlin(Lin l) { return Px{linear_to_srgb(l.r), linear_to_srgb(l.g), linear_to_srgb(l.b), 255}; }
inline double dist2(Px a, Px b) {
  double rm = (a.r + b.r) / 2.0, dr = a.r - b.r, dg = a.g - b.g, db = a.b - b.b;
  return (2 + rm / 256.0) * dr * dr + 4 * dg * dg + (2 + (255 - rm) / 256.0) * db * db;
}

const std::vector<Px>& pal8() {
  static const std::vector<Px> p(palette_vt16().begin(), palette_vt16().begin() + 8);
  return p;
}
// The palette of a depth, or null for 24-bit colour.
const std::vector<Px>* palette_of(const std::string& depth) {
  if (depth == "16") return &palette_vt16();
  if (depth == "8") return &pal8();
  return nullptr;
}
Px snap(const std::string& depth, Px p) {
  if (depth == "truecolor") { p.a = 255; return p; }
  if (depth == "256") {
    Px q = palette_xterm256()[Colors::xterm256(Color{p.r, p.g, p.b})];
    return q;
  }
  return (*palette_of(depth))[nearest(*palette_of(depth), p)];
}

struct Choice { char32_t ch; Px fg, bg; };

// The glyph for each 2x2 mask: bit0 top-left, bit1 top-right, bit2 bottom-left, bit3 bottom-right (set = foreground).
const char32_t QUAD[16] = {U' ', 0x2598, 0x259D, 0x2580, 0x2596, 0x258C, 0x259E, 0x259B, 0x2597, 0x259A, 0x2590, 0x259C, 0x2584, 0x2599, 0x259F, 0x2588};
const char32_t SHADE[4] = {U' ', 0x2591, 0x2592, 0x2593};

struct ShadeKey {
  uint32_t k;
  bool operator==(const ShadeKey& o) const { return k == o.k; }
};
struct ShadeHash { size_t operator()(const ShadeKey& s) const { return s.k * 2654435761u; } };
struct ShadePick { Px fg, bg; double err; };

// Best pair of palette colours whose blend at fraction `s` (of the foreground) is closest to `target` (in linear light).
ShadePick best_shade(const std::vector<Px>& pal, Px target, double s) {
  static std::unordered_map<ShadeKey, ShadePick, ShadeHash> cache[4];
  int level = static_cast<int>(std::lround(s * 4));
  uint32_t key = (static_cast<uint32_t>(target.r >> 2) << 12) | (static_cast<uint32_t>(target.g >> 2) << 6) | (target.b >> 2) | (static_cast<uint32_t>(pal.size()) << 20);
  auto& c = cache[level & 3];
  auto it = c.find({key});
  if (it != c.end()) return it->second;
  ShadePick best{pal[0], pal[0], 1e30};
  std::vector<Lin> lp;
  for (auto& p : pal) lp.push_back(tolin(p));
  for (size_t a = 0; a < pal.size(); ++a)
    for (size_t b = 0; b < pal.size(); ++b) {
      if (a == b) continue;
      Lin m{static_cast<float>(lp[a].r * s + lp[b].r * (1 - s)), static_cast<float>(lp[a].g * s + lp[b].g * (1 - s)),
            static_cast<float>(lp[a].b * s + lp[b].b * (1 - s))};
      double e = dist2(fromlin(m), target) * 4 + 0.1 * dist2(pal[a], pal[b]);
      if (e < best.err) best = {pal[a], pal[b], e};
    }
  c[{key}] = best;
  return best;
}

// A candidate: the glyph and the pixels (bit j * 2 + i of a 2 x 4 block, row-major) it paints with the foreground colour.
struct Pattern { char32_t glyph; int fgmask; };
const std::vector<Pattern>& patterns_quad() {
  static const std::vector<Pattern> p = [] {
    std::vector<Pattern> v;
    auto quad = [](int m) {  // quadrant mask (bit0 TL, bit1 TR, bit2 BL, bit3 BR) to the 8-pixel mask
      int out = 0;
      for (int j = 0; j < 4; ++j)
        for (int i = 0; i < 2; ++i)
          if ((m >> ((j / 2) * 2 + i)) & 1) out |= 1 << (j * 2 + i);
      return out;
    };
    for (int m = 1; m < 15; ++m) v.push_back({QUAD[m], quad(m)});
    v.push_back({0x2582, 0xC0});  // lower quarter (U+2582): the bottom pixel row against the rest
    v.push_back({0x2586, 0xFC});  // lower three quarters (U+2586): the top pixel row against the rest
    return v;
  }();
  return p;
}
const std::vector<Pattern>& patterns_half() {
  static const std::vector<Pattern> p = {{0x2580, 0x0F}, {0x2584, 0xF0}};
  return p;
}

Choice fit_blocks(const Px q[8], const CellOptions& o, const std::string& depth, bool half) {
  Lin lq[8];
  Lin all;
  for (int i = 0; i < 8; ++i) { lq[i] = tolin(q[i]); all.r += lq[i].r / 8; all.g += lq[i].g / 8; all.b += lq[i].b / 8; }
  Px mean_all = fromlin(all);
  Choice best{U' ', snap(depth, mean_all), snap(depth, mean_all)};
  double best_err = 0;
  for (int i = 0; i < 8; ++i) best_err += dist2(q[i], best.bg);

  for (const Pattern& pat : half ? patterns_half() : patterns_quad()) {
    Lin f, b;
    int nf = 0, nb = 0;
    for (int i = 0; i < 8; ++i) {
      bool in = (pat.fgmask >> i) & 1;
      Lin& t = in ? f : b;
      (in ? nf : nb)++;
      t.r += lq[i].r; t.g += lq[i].g; t.b += lq[i].b;
    }
    f = {f.r / nf, f.g / nf, f.b / nf};
    b = {b.r / nb, b.g / nb, b.b / nb};
    Px fs = snap(depth, fromlin(f)), bs = snap(depth, fromlin(b));
    double e = 0;
    for (int i = 0; i < 8; ++i) e += dist2(q[i], (pat.fgmask >> i) & 1 ? fs : bs);
    if (e < best_err) { best_err = e; best = {pat.glyph, fs, bs}; }
  }
  const std::vector<Px>* pal = palette_of(depth);
  if (o.shades && pal) {
    double variance = 0;
    for (int i = 0; i < 8; ++i) variance += dist2(q[i], mean_all);
    for (int lv = 1; lv <= 3; ++lv) {
      ShadePick sp = best_shade(*pal, mean_all, lv / 4.0);
      double e = sp.err * 2 + variance;  // sp.err is for 4 pixels' worth of error; the cell has 8
      if (e < best_err) { best_err = e; best = {SHADE[lv], sp.fg, sp.bg}; }
    }
  }
  return best;
}

Choice fit_braille(const Px p[8], const std::string& depth) {
  double lum[8], mean = 0;
  for (int i = 0; i < 8; ++i) { lum[i] = 0.2126 * srgb_to_linear(p[i].r) + 0.7152 * srgb_to_linear(p[i].g) + 0.0722 * srgb_to_linear(p[i].b); mean += lum[i] / 8; }
  static const int BIT[8] = {0x01, 0x08, 0x02, 0x10, 0x04, 0x20, 0x40, 0x80};  // pixel order: row-major, two columns
  Lin on, off;
  int non = 0, noff = 0, bits = 0;
  for (int i = 0; i < 8; ++i) {
    Lin l = tolin(p[i]);
    if (lum[i] > mean + 1e-6) { bits |= BIT[i]; on.r += l.r; on.g += l.g; on.b += l.b; ++non; }
    else { off.r += l.r; off.g += l.g; off.b += l.b; ++noff; }
  }
  if (non == 0) { Lin a; for (int i = 0; i < 8; ++i) { Lin l = tolin(p[i]); a.r += l.r / 8; a.g += l.g / 8; a.b += l.b / 8; } Px c = snap(depth, fromlin(a)); return {U' ', c, c}; }
  Px fg = snap(depth, fromlin({on.r / non, on.g / non, on.b / non}));
  Px bg = noff ? snap(depth, fromlin({off.r / noff, off.g / noff, off.b / noff})) : fg;
  return {static_cast<char32_t>(0x2800 + bits), fg, bg};
}

char32_t ascii_for(double level) {
  static const char RAMP[] = " .:-=+*#%@";
  int i = static_cast<int>(std::lround(std::max(0.0, std::min(1.0, level)) * 9));
  return static_cast<char32_t>(RAMP[i]);
}
}  // namespace

void render_cells(const Surface& s, Canvas& canvas, int cx, int cy, const CellOptions& o) {
  const int pw = cell_pixels_w(o.mode), ph = cell_pixels_h(o.mode);
  const int cols = (s.w + pw - 1) / pw, rows = (s.h + ph - 1) / ph;
  const std::string depth = o.depth == "truecolor" || o.depth == "256" || o.depth == "16" ? o.depth : "8";
  for (int r = 0; r < rows; ++r)
    for (int c = 0; c < cols; ++c) {
      int x = cx + c, y = cy + r;
      if (x < 0 || y < 0 || x >= canvas.width || y >= canvas.height) continue;
      Px blk[8];
      bool any = false;
      for (int j = 0; j < ph; ++j)
        for (int i = 0; i < pw; ++i) {
          Px p = s.get(c * pw + i, r * ph + j);
          if (p.a) any = true;
          blk[j * pw + i] = over(o.under, p);
        }
      if (!any) continue;
      Choice ch;
      if (!o.unicode) {
        Lin a;
        int n = pw * ph;
        for (int i = 0; i < n; ++i) { Lin l = tolin(blk[i]); a.r += l.r / n; a.g += l.g / n; a.b += l.b / n; }
        float mx = std::max(a.r, std::max(a.g, a.b));
        Lin hot = mx > 0 ? Lin{a.r / mx, a.g / mx, a.b / mx} : Lin{1, 1, 1};
        ch = {ascii_for(std::sqrt(mx)), snap(depth, fromlin(hot)), snap(depth, o.under)};
      } else if (o.mode == CellMode::Braille) {
        ch = fit_braille(blk, depth);
      } else if (o.mode == CellMode::Half) {
        Px q[8] = {blk[0], blk[0], blk[0], blk[0], blk[1], blk[1], blk[1], blk[1]};
        ch = fit_blocks(q, o, depth, true);
      } else {
        ch = fit_blocks(blk, o, depth, false);
      }
      canvas.put(x, y, utf8(ch.ch), Style(to_color(ch.fg), to_color(ch.bg)));
    }
}

}  // namespace davisual::gfx
