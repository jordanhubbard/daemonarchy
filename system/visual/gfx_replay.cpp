// SPDX-License-Identifier: BSD-2-Clause
// A small terminal interpreter: replays output onto a Canvas (screendump-style checks; not a full emulator).
#include <algorithm>

#include "gfx.hpp"

namespace davisual::gfx {

namespace {
Color indexed(int n) {
  if (n < 16) return VT16[static_cast<size_t>(n)];
  if (n < 232) {
    static const int lv[6] = {0, 95, 135, 175, 215, 255};
    n -= 16;
    return Color{lv[n / 36], lv[(n / 6) % 6], lv[n % 6]};
  }
  int g = 8 + 10 * (n - 232);
  return Color{g, g, g};
}
}  // namespace

Canvas ansi_replay(const std::string& bytes, int cols, int rows) {
  Canvas c(std::max(1, cols), std::max(1, rows));
  for (auto& line : c.chars) std::fill(line.begin(), line.end(), U' ');
  Style cur;
  int x = 0, y = 0, sx = 0, sy = 0;
  std::u32string text = utf32(bytes);
  auto put = [&](char32_t ch) {
    if (x >= c.width) { x = 0; if (++y >= c.height) { y = c.height - 1; } }
    if (y >= 0 && y < c.height && x >= 0) { c.chars[static_cast<size_t>(y)][static_cast<size_t>(x)] = ch; c.styles[static_cast<size_t>(y)][static_cast<size_t>(x)] = cur; }
    ++x;
  };
  auto erase = [&](int y0, int x0, int x1) {
    for (int xx = x0; xx < x1 && xx < c.width; ++xx) if (y0 >= 0 && y0 < c.height) { c.chars[static_cast<size_t>(y0)][static_cast<size_t>(xx)] = U' '; c.styles[static_cast<size_t>(y0)][static_cast<size_t>(xx)] = Style(); }
  };
  for (size_t i = 0; i < text.size(); ++i) {
    char32_t ch = text[i];
    if (ch == 0x1b && i + 1 < text.size() && text[i + 1] == U'[') {
      size_t j = i + 2;
      std::string params;
      while (j < text.size() && ((text[j] >= U'0' && text[j] <= U'9') || text[j] == U';' || text[j] == U'?')) params += static_cast<char>(text[j++]);
      if (j >= text.size()) break;
      char fin = static_cast<char>(text[j]);
      std::vector<int> v;
      { size_t p = 0; while (p <= params.size()) { size_t q = params.find(';', p); if (q == std::string::npos) q = params.size(); std::string t = params.substr(p, q - p); v.push_back(t.empty() || t[0] == '?' ? 0 : std::atoi(t.c_str())); p = q + 1; } }
      auto arg = [&](size_t k, int d) { return k < v.size() && v[k] > 0 ? v[k] : d; };
      switch (fin) {
        case 'H': case 'f': y = std::min(c.height - 1, arg(0, 1) - 1); x = std::min(c.width - 1, arg(1, 1) - 1); break;
        case 'A': y = std::max(0, y - arg(0, 1)); break;
        case 'B': y = std::min(c.height - 1, y + arg(0, 1)); break;
        case 'C': x = std::min(c.width - 1, x + arg(0, 1)); break;
        case 'D': x = std::max(0, x - arg(0, 1)); break;
        case 'G': x = std::min(c.width - 1, arg(0, 1) - 1); break;
        case 'J': if (v[0] == 2 || v[0] == 3) { for (int r = 0; r < c.height; ++r) erase(r, 0, c.width); } else if (v[0] == 0) { erase(y, x, c.width); for (int r = y + 1; r < c.height; ++r) erase(r, 0, c.width); } break;
        case 'K': if (v[0] == 0) erase(y, x, c.width); else if (v[0] == 1) erase(y, 0, x + 1); else erase(y, 0, c.width); break;
        case 's': sx = x; sy = y; break;
        case 'u': x = sx; y = sy; break;
        case 'm':
          for (size_t k = 0; k < v.size(); ++k) {
            int n = v[k];
            if (n == 0) cur = Style();
            else if (n == 1) cur.bold = true;
            else if (n == 22) cur.bold = false;
            else if (n >= 30 && n <= 37) cur.fg = indexed(n - 30);
            else if (n >= 40 && n <= 47) cur.bg = indexed(n - 40);
            else if (n >= 90 && n <= 97) cur.fg = indexed(n - 90 + 8);
            else if (n >= 100 && n <= 107) cur.bg = indexed(n - 100 + 8);
            else if (n == 39) cur.fg.reset();
            else if (n == 49) cur.bg.reset();
            else if (n == 38 || n == 48) {
              std::optional<Color>& dst = n == 38 ? cur.fg : cur.bg;
              if (k + 2 < v.size() && v[k + 1] == 5) { dst = indexed(v[k + 2]); k += 2; }
              else if (k + 4 < v.size() && v[k + 1] == 2) { dst = Color{v[k + 2], v[k + 3], v[k + 4]}; k += 4; }
            }
          }
          break;
        default: break;
      }
      i = j;
      continue;
    }
    if (ch == 0x1b) { if (i + 1 < text.size()) ++i; continue; }
    if (ch == U'\r') { x = 0; continue; }
    if (ch == U'\n') { if (++y >= c.height) y = c.height - 1; continue; }
    if (ch == U'\b') { x = std::max(0, x - 1); continue; }
    if (ch == U'\t') { x = std::min(c.width - 1, (x / 8 + 1) * 8); continue; }
    if (ch < 0x20 || ch == 0x7f) continue;
    put(ch);
  }
  return c;
}

}  // namespace davisual::gfx
