// SPDX-License-Identifier: BSD-2-Clause
// Rasterise a Canvas the way the vt(4) console draws it (previews, snapshots and tests).
#include <algorithm>

#include "gfx.hpp"

namespace davisual::gfx {

namespace {
// Terminus BSD Console glyphs U+2591..U+2593 (light, medium and dark shade), 8x16.
const uint8_t SHADE[3][16] = {
    {0x88, 0x22, 0x88, 0x22, 0x88, 0x22, 0x88, 0x22, 0x88, 0x22, 0x88, 0x22, 0x88, 0x22, 0x88, 0x22},
    {0xaa, 0x55, 0xaa, 0x55, 0xaa, 0x55, 0xaa, 0x55, 0xaa, 0x55, 0xaa, 0x55, 0xaa, 0x55, 0xaa, 0x55},
    {0xee, 0xbb, 0xee, 0xbb, 0xee, 0xbb, 0xee, 0xbb, 0xee, 0xbb, 0xee, 0xbb, 0xee, 0xbb, 0xee, 0xbb},
};

// Whether pixel (x, y) of the 8x16 cell is set for `ch`; -1 when this layer has no glyph for it.
int glyph_pixel(char32_t ch, int x, int y) {
  if (ch >= 0x20 && ch <= 0x7e) return glyph_bit(static_cast<char>(ch), x, y);
  if (ch == 0xA0 || ch == 0) return 0;
  if (ch >= 0x2591 && ch <= 0x2593) return (SHADE[ch - 0x2591][y] >> (7 - x)) & 1;
  const bool top = y < 8, left = x < 4;
  auto quad = [&](int mask) { return ((mask >> ((top ? 0 : 2) + (left ? 0 : 1))) & 1); };
  switch (ch) {
    case 0x2580: return top;
    case 0x2584: return !top;
    case 0x2588: return 1;
    case 0x258C: return left;
    case 0x2590: return !left;
    case 0x2596: return quad(4);
    case 0x2597: return quad(8);
    case 0x2598: return quad(1);
    case 0x2599: return quad(1 | 4 | 8);
    case 0x259A: return quad(1 | 8);
    case 0x259B: return quad(1 | 2 | 4);
    case 0x259C: return quad(1 | 2 | 8);
    case 0x259D: return quad(2);
    case 0x259E: return quad(2 | 4);
    case 0x259F: return quad(2 | 4 | 8);
    default: break;
  }
  if (ch >= 0x2581 && ch <= 0x2587) return y >= 16 - static_cast<int>(ch - 0x2580) * 2;  // lower eighths
  if (ch >= 0x2800 && ch <= 0x28FF) {
    int bits = static_cast<int>(ch - 0x2800);
    static const int DOT[4][2] = {{0x01, 0x08}, {0x02, 0x10}, {0x04, 0x20}, {0x40, 0x80}};
    int row = y / 4, col = x / 4;  // each dot is a 2x2 pixel square inside a 4x4 sub-cell
    if ((x % 4) >= 1 && (x % 4) <= 2 && (y % 4) >= 1 && (y % 4) <= 2) return (bits & DOT[row][col]) != 0;
    return 0;
  }
  if (ch == 0x2500 || ch == 0x2501) return y == 7 || y == 8;
  if (ch == 0x2502 || ch == 0x2503) return x == 3 || x == 4;
  return -1;
}
}  // namespace

Surface rasterize(const Canvas& c, const std::string& depth) {
  Surface out(c.width * FONT_W, c.height * FONT_H, Px{0, 0, 0, 255});
  const std::vector<Px>* pal = depth == "16" ? &palette_vt16() : nullptr;
  auto resolve = [&](const std::optional<Color>& col, Px def, bool bold) {
    if (!col) return def;
    Px p = from_color(*col);
    if (pal) {
      int i = nearest(*pal, p);
      if (bold && i < 8) i += 8;
      return (*pal)[i];
    }
    return p;
  };
  for (int r = 0; r < c.height; ++r)
    for (int col = 0; col < c.width; ++col) {
      const Style& st = c.styles[r][col];
      Px fg = resolve(st.fg, palette_vt16()[7], st.bold), bg = resolve(st.bg, palette_vt16()[0], false);
      char32_t ch = c.chars[r][col];
      for (int y = 0; y < FONT_H; ++y)
        for (int x = 0; x < FONT_W; ++x) {
          int on = glyph_pixel(ch, x, y);
          if (on < 0) on = (x == 0 || x == 7 || y == 1 || y == 14) ? 1 : 0;
          out.px[static_cast<size_t>(r * FONT_H + y) * out.w + col * FONT_W + x] = on ? fg : bg;
        }
    }
  return out;
}

}  // namespace davisual::gfx
