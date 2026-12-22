// SPDX-License-Identifier: BSD-2-Clause
// A cell canvas, drawing primitives, and a screen that writes only what changed.
#include <algorithm>
#include <ostream>

#include "davisual.hpp"

namespace davisual {

Canvas::Canvas(int w, int h) : width(w), height(h), chars(h, std::u32string(w, U' ')), styles(h, std::vector<Style>(w)) {}

void Canvas::put(int x, int y, const std::string& text, const Style& style, int width_limit) { put(x, y, utf32(text), style, width_limit); }
void Canvas::put(int x, int y, const std::u32string& text, const Style& style, int width_limit) {
  if (y < 0 || y >= height || x >= width) return;
  int limit = width_limit < 0 ? width : std::min(width, x + width_limit);
  for (char32_t c : text) {
    if (x >= limit) break;
    if (x >= 0) { chars[y][x] = c; styles[y][x] = style; }
    ++x;
  }
}
void Canvas::fill(int x, int y, int w, int h, const std::string& ch, const Style& style) {
  std::u32string c = utf32(ch), line;
  for (int i = 0; i < std::max(0, w); ++i) line += c;
  for (int row = std::max(0, y); row < std::min(height, y + h); ++row) put(x, row, line, style);
}
void Canvas::hline(int x, int y, int length, const std::string& ch, const Style& style) {
  std::u32string c = utf32(ch), line;
  for (int i = 0; i < std::max(0, length); ++i) line += c;
  put(x, y, line, style);
}
void Canvas::vline(int x, int y, int length, const std::string& ch, const Style& style) {
  for (int row = y; row < y + std::max(0, length); ++row) put(x, row, ch, style);
}
void Canvas::box(int x, int y, int w, int h, const Glyphs& g, const Style& style) {
  if (w < 2 || h < 2) return;
  std::string bar;
  for (int i = 0; i < w - 2; ++i) bar += g.h;
  put(x, y, g.corners[0] + bar + g.corners[1], style);
  put(x, y + h - 1, g.corners[2] + bar + g.corners[3], style);
  vline(x, y + 1, h - 2, g.v, style);
  vline(x + w - 1, y + 1, h - 2, g.v, style);
}
void Canvas::sprite(int x, int y, const std::vector<std::string>& rows, const Style& style, char32_t transparent) {
  sprite(x, y, rows, [&](char32_t, int, int) { return style; }, transparent);
}
void Canvas::sprite(int x, int y, const std::vector<std::string>& rows, const std::function<Style(char32_t, int, int)>& style_of,
                    char32_t transparent) {
  for (size_t row = 0; row < rows.size(); ++row) {
    std::u32string text = utf32(rows[row]);
    for (size_t col = 0; col < text.size(); ++col)
      if (text[col] != transparent) put(x + static_cast<int>(col), y + static_cast<int>(row), std::u32string(1, text[col]), style_of(text[col], static_cast<int>(row), static_cast<int>(col)));
  }
}
void Canvas::bar(int x, int y, int w, double fraction, const Glyphs& g, const Style& style, const std::optional<Style>& empty_style) {
  int filled = static_cast<int>(std::max(0.0, std::min(1.0, fraction)) * w);
  std::string a, b;
  for (int i = 0; i < filled; ++i) a += g.full;
  for (int i = 0; i < w - filled; ++i) b += g.empty;
  put(x, y, a, style);
  put(x + filled, y, b, empty_style ? *empty_style : style);
}

std::string Canvas::serialize(const std::u32string& chars, const std::vector<Style>& styles, const Colors& colors) {
  std::string out;
  bool first = true;
  Style current;
  for (size_t i = 0; i < chars.size(); ++i) {
    if (first || styles[i] != current) { out += colors.sgr(styles[i]); current = styles[i]; first = false; }
    out += utf8(chars[i]);
  }
  return out;
}
std::vector<std::string> Canvas::rows(const Colors& colors) const {
  std::vector<std::string> out;
  for (int y = 0; y < height; ++y) out.push_back(serialize(chars[y], styles[y], colors));
  return out;
}
std::vector<std::string> Canvas::changes(const Canvas* previous, const Colors& colors, std::pair<int, int> origin, bool full) const {
  std::vector<std::string> out;
  for (int y = 0; y < height; ++y) {
    int first = 0, last = width - 1;
    if (previous) {
      auto& oc = previous->chars[y];
      auto& os = previous->styles[y];
      if (chars[y] == oc && styles[y] == os) continue;
      auto differs = [&](int i) { return chars[y][i] != oc[i] || styles[y][i] != os[i]; };
      first = 0;
      while (first < width && !differs(first)) ++first;
      last = width - 1;
      while (last >= 0 && !differs(last)) --last;
    }
    if (full && y == height - 1) last = std::min(last, width - 2);  // never write the bottom-right cell: some terminals scroll
    if (last < first) continue;
    std::vector<Style> st(styles[y].begin() + first, styles[y].begin() + last + 1);
    out.push_back("\033[" + std::to_string(y + 1 + origin.second) + ";" + std::to_string(first + 1 + origin.first) + "H" +
                  serialize(chars[y].substr(first, last - first + 1), st, colors) + "\033[0m");
  }
  return out;
}
std::vector<std::string> Canvas::plain() const {
  std::vector<std::string> out;
  for (auto& row : chars) {
    std::u32string r = row;
    while (!r.empty() && (r.back() == U' ' || r.back() == U'\t' || r.back() == 0xA0)) r.pop_back();
    out.push_back(utf8(r));
  }
  return out;
}

Screen::Screen(std::ostream& out, Colors colors, std::pair<int, int> origin, bool full, std::optional<std::pair<int, int>> size, bool alt)
    : out_(out), colors_(std::move(colors)), origin_(origin), full_(full), fixed_(size), alt_(alt) {}

Canvas Screen::canvas(int width, int height) const {
  if (fixed_) return Canvas(fixed_->first, fixed_->second);  // an overlay has the size of its region
  if (!full_) return Canvas(std::max(1, width), std::max(1, height));
  return Canvas(std::max(10, std::min(width, 400)), std::max(3, std::min(height, 200)));
}
void Screen::enter() {
  entered_ = true;
  if (full_) write(std::string(alt_ ? "\033[?1049h" : "") + "\033[?25l\033[0m\033[2J");
  else write("\033[0m");
}
void Screen::leave(bool clear) {
  if (entered_) {
    if (full_) write("\033[0m\033[?25h" + std::string(alt_ ? "\033[?1049l" : (clear ? "\033[2J\033[H" : "")));
    else write("\033[0m");
  }
  entered_ = false;
}
void Screen::present(const Canvas& canvas) {
  std::string pieces;
  std::pair<int, int> sz{canvas.width, canvas.height};
  if (!size_ || *size_ != sz) {
    size_ = sz;
    previous_.reset();
    if (full_) pieces += "\033[0m\033[2J";
  }
  for (auto& piece : canvas.changes(previous_.get(), colors_, origin_, full_)) pieces += piece;
  previous_ = std::make_unique<Canvas>(canvas);
  if (!pieces.empty()) write(pieces);
}
void Screen::write(const std::string& text) {
  out_ << text;
  out_.flush();
  out_.clear();  // a broken stream never fails the host
}

}  // namespace davisual
