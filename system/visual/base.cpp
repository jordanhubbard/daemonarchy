// SPDX-License-Identifier: BSD-2-Clause
// UTF-8, palette, glyphs, capabilities, layout and ansi helpers.
#include <sys/ioctl.h>
#include <unistd.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>

#include "davisual.hpp"

extern char** environ;

namespace davisual {

bool compatible(int major, int minor) { return major == API_MAJOR && minor <= API_MINOR; }
bool compatible(const std::string& requested) {
  size_t dot = requested.find('.');
  if (dot == std::string::npos || dot == 0) return false;
  auto num = [](const std::string& s, int* out) {
    if (s.empty() || s.size() > 6) return false;
    for (char c : s) if (c < '0' || c > '9') return false;
    *out = std::atoi(s.c_str());
    return true;
  };
  size_t end = requested.find('.', dot + 1);
  int major, minor;
  if (!num(requested.substr(0, dot), &major) || !num(requested.substr(dot + 1, end == std::string::npos ? std::string::npos : end - dot - 1), &minor)) return false;
  return compatible(major, minor);
}

std::u32string utf32(const std::string& s) {
  std::u32string out;
  size_t i = 0;
  while (i < s.size()) {
    unsigned char c = s[i];
    char32_t cp = 0xFFFD;
    size_t n = 1;
    auto cont = [&](size_t k) { return i + k < s.size() && (static_cast<unsigned char>(s[i + k]) & 0xC0) == 0x80; };
    if (c < 0x80) cp = c;
    else if (c >= 0xC2 && c <= 0xDF && cont(1)) { cp = ((c & 0x1F) << 6) | (s[i + 1] & 0x3F); n = 2; }
    else if (c >= 0xE0 && c <= 0xEF && cont(1) && cont(2)) {
      char32_t v = ((c & 0x0F) << 12) | ((s[i + 1] & 0x3F) << 6) | (s[i + 2] & 0x3F);
      if (v >= 0x800 && (v < 0xD800 || v > 0xDFFF)) { cp = v; n = 3; }
    } else if (c >= 0xF0 && c <= 0xF4 && cont(1) && cont(2) && cont(3)) {
      char32_t v = ((c & 0x07) << 18) | ((s[i + 1] & 0x3F) << 12) | ((s[i + 2] & 0x3F) << 6) | (s[i + 3] & 0x3F);
      if (v >= 0x10000 && v <= 0x10FFFF) { cp = v; n = 4; }
    }
    out += cp;
    i += n;
  }
  return out;
}
std::string utf8(char32_t c) {
  std::string o;
  if (c < 0x80) o += static_cast<char>(c);
  else if (c < 0x800) { o += static_cast<char>(0xC0 | (c >> 6)); o += static_cast<char>(0x80 | (c & 0x3F)); }
  else if (c < 0x10000) { o += static_cast<char>(0xE0 | (c >> 12)); o += static_cast<char>(0x80 | ((c >> 6) & 0x3F)); o += static_cast<char>(0x80 | (c & 0x3F)); }
  else { o += static_cast<char>(0xF0 | (c >> 18)); o += static_cast<char>(0x80 | ((c >> 12) & 0x3F)); o += static_cast<char>(0x80 | ((c >> 6) & 0x3F)); o += static_cast<char>(0x80 | (c & 0x3F)); }
  return o;
}
std::string utf8(const std::u32string& t) {
  std::string o;
  for (char32_t c : t) o += utf8(c);
  return o;
}

// ---- palette ----
const std::vector<Color> VT16 = {{0, 0, 0}, {128, 0, 0}, {0, 128, 0}, {196, 161, 0}, {51, 102, 163}, {128, 0, 128}, {0, 128, 128},
                                 {191, 191, 191}, {46, 51, 54}, {255, 0, 0}, {0, 255, 0}, {255, 255, 0}, {115, 158, 207},
                                 {255, 0, 255}, {0, 255, 255}, {255, 255, 255}};
const std::vector<Color> WINAMP = {{0, 210, 70}, {180, 230, 0}, {255, 220, 0}, {255, 120, 0}, {255, 40, 40}};
const std::vector<Color> SCOPE = {{0, 220, 255}, {120, 120, 255}, {255, 60, 220}};
const std::vector<Color> LOGO = {{255, 70, 70}, {230, 50, 140}, {132, 93, 249}};
const Color WHITE{240, 240, 240}, GRAY{150, 150, 150}, DIM{90, 90, 100};
const Color CYAN{0, 230, 255}, GREEN{0, 220, 90}, RED{255, 60, 60}, YELLOW{255, 220, 0}, PURPLE{132, 93, 249};
const Color MAGENTA{230, 50, 140}, ORANGE{255, 120, 0};
const std::vector<Color> SPARKS = {YELLOW, ORANGE, CYAN, {255, 60, 220}, GREEN, WHITE};

int Colors::nearest(Color rgb, const std::vector<Color>& palette) {
  int best = 0;
  long best_d = -1;
  for (size_t i = 0; i < palette.size(); ++i) {
    long dr = palette[i].r - rgb.r, dg = palette[i].g - rgb.g, db = palette[i].b - rgb.b;
    long d = dr * dr * 3 + dg * dg * 4 + db * db * 2;
    if (best_d < 0 || d < best_d) { best_d = d; best = static_cast<int>(i); }
  }
  return best;
}
int Colors::xterm256(Color rgb) {
  auto level = [](int v) { return v < 48 ? 0 : v < 115 ? 1 : (v - 35) / 40; };
  int r = std::min(5, level(rgb.r)), g = std::min(5, level(rgb.g)), b = std::min(5, level(rgb.b));
  int cube = 16 + 36 * r + 6 * g + b;
  static const int steps[] = {0, 95, 135, 175, 215, 255};
  Color cube_rgb{steps[r], steps[g], steps[b]};
  int avg = (rgb.r + rgb.g + rgb.b) / 3;
  int gray = std::max(0, std::min(23, avg < 8 ? 0 : (avg - 8) / 10));
  int gv = 8 + gray * 10;
  auto dist = [&](Color o) { return (rgb.r - o.r) * (rgb.r - o.r) + (rgb.g - o.g) * (rgb.g - o.g) + (rgb.b - o.b) * (rgb.b - o.b); };
  return dist(cube_rgb) <= dist(Color{gv, gv, gv}) ? cube : 232 + gray;
}
std::string Colors::sgr(const Style& style) const {
  std::string codes = "0";
  if (style.bold) codes += ";1";
  if (depth_ != "none") {
    const std::optional<Color>* rgbs[2] = {&style.fg, &style.bg};
    int bases[2] = {30, 40};
    for (int k = 0; k < 2; ++k) {
      if (!*rgbs[k]) continue;
      Color c = **rgbs[k];
      int base = bases[k];
      if (depth_ == "truecolor") codes += ";" + std::to_string(base + 8) + ";2;" + std::to_string(c.r) + ";" + std::to_string(c.g) + ";" + std::to_string(c.b);
      else if (depth_ == "256") codes += ";" + std::to_string(base + 8) + ";5;" + std::to_string(xterm256(c));
      else if (depth_ == "16") { int i = nearest(c, VT16); codes += ";" + std::to_string(i < 8 ? base + i : base + 60 + i - 8); }
      else codes += ";" + std::to_string(base + nearest(c, std::vector<Color>(VT16.begin(), VT16.begin() + 8)));
    }
  }
  return "\033[" + codes + "m";
}
Color mix(Color a, Color b, double t) {
  t = std::max(0.0, std::min(1.0, t));
  return {static_cast<int>(a.r + (b.r - a.r) * t), static_cast<int>(a.g + (b.g - a.g) * t), static_cast<int>(a.b + (b.b - a.b) * t)};
}
Color gradient(const std::vector<Color>& stops, double t) {
  t = std::nearbyint(std::max(0.0, std::min(1.0, t)) * 12) / 12;  // 12 steps so neighbouring cells share a sequence
  int span = static_cast<int>(stops.size()) - 1;
  int index = std::min(span - 1, static_cast<int>(t * span));
  return mix(stops[index], stops[index + 1], t * span - index);
}

// ---- glyphs ----
Glyphs::Glyphs(bool u) : unicode(u) {
  if (u) {
    levels = {" ", "▁", "▂", "▃", "▄", "▅", "▆", "▇", "█"};
    h = "─"; v = "│"; corners = {"╭", "╮", "╰", "╯"}; full = "█"; empty = "░"; cap = "▀";
    icons = {{"done", "●"}, {"active", "▶"}, {"pending", "○"}, {"skipped", "·"}, {"failed", "✗"}};
    dot = "·";
  } else {
    levels = {" ", ".", ":", "-", "=", "+", "*", "#", "%"};
    h = "-"; v = "|"; corners = {"+", "+", "+", "+"}; full = "#"; empty = "."; cap = "-";
    icons = {{"done", "*"}, {"active", ">"}, {"pending", "o"}, {"skipped", "-"}, {"failed", "x"}};
    dot = "|";
  }
}

// ---- capabilities ----
Env environment() {
  Env e;
  for (char** p = environ; p && *p; ++p) {
    const char* eq = std::strchr(*p, '=');
    if (eq) e[std::string(*p, eq - *p)] = eq + 1;
  }
  return e;
}
static std::string get(const Env& e, const char* k) { auto it = e.find(k); return it == e.end() ? "" : it->second; }
static bool in(const std::string& s, std::initializer_list<const char*> l) { for (auto x : l) if (s == x) return true; return false; }
static std::string lower(std::string s) { for (auto& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c))); return s; }
static std::string upper(std::string s) { for (auto& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c))); return s; }

std::string color_depth(const Env& env, bool console) {
  std::string forced = get(env, "DAEMONARCHY_COLOR"), term = get(env, "TERM"), depth;
  if (env.count("NO_COLOR") || forced == "none") return "none";
  if (forced == "8" || forced == "16" || forced == "256" || forced == "truecolor") depth = forced;
  else if (in(term, {"vt100", "vt102", "vt220", "ansi", "cons25"}) || term.rfind("vt", 0) == 0) depth = "8";
  else if (term.find("256color") != std::string::npos) {
    depth = "256";
    std::string ct = lower(get(env, "COLORTERM"));
    if (ct == "truecolor" || ct == "24bit") depth = "truecolor";
  } else depth = "16";
  if (console && (depth == "256" || depth == "truecolor")) depth = "16";
  return depth;
}
bool unicode_ok(const Env& env, bool console) {
  std::string forced = get(env, "DAEMONARCHY_GLYPHS");
  if (forced == "ascii" || forced == "unicode") return forced == "unicode";
  if (in(get(env, "TERM"), {"vt100", "vt102", "vt220", "ansi", "cons25", "dumb"})) return false;
  if (console) return true;  // vt(4) is UTF-8 and its fonts carry block, box and braille glyphs
  std::string locale = upper(get(env, "LC_ALL") + " " + get(env, "LC_CTYPE") + " " + get(env, "LANG"));
  return locale.find("UTF-8") != std::string::npos || locale.find("UTF8") != std::string::npos;
}
bool reduced_motion(const Env& env) { return in(lower(get(env, "DAEMONARCHY_REDUCED_MOTION")), {"1", "yes", "true"}); }

std::pair<int, int> terminal_size(int fd) {
  struct winsize ws;
  if (ioctl(fd, TIOCGWINSZ, &ws) == 0 && ws.ws_col > 0 && ws.ws_row > 0) return {ws.ws_col, ws.ws_row};
  return {80, 24};
}
Capabilities detect_for(const Env& env, bool tty, const std::string& ttyname, int width, int height) {
  Capabilities c;
  auto it = env.find("DAEMONARCHY_CONSOLE");
  bool console = (it != env.end() ? it->second : (ttyname.rfind("/dev/ttyv", 0) == 0 ? "vt" : "")) == "vt";
  bool plain = !tty || in(get(env, "TERM"), {"", "dumb", "vt100", "vt102", "vt220", "ansi", "cons25"}) || get(env, "DAEMONARCHY_CHARM") == "off";
  c.depth = plain ? "none" : color_depth(env, console);
  c.unicode = unicode_ok(env, console);
  c.reduced = reduced_motion(env);
  c.plain = plain;
  c.console = console;
  c.width = width;
  c.height = height;
  c.audio = get(env, "DAEMONARCHY_SOUND") != "off";
  return c;
}
Capabilities detect(const Env& env, int fd) {
  bool tty = isatty(fd);
  const char* name = tty ? ttyname(fd) : nullptr;
  auto sz = terminal_size(fd);
  return detect_for(env, tty, name ? name : "", std::max(1, sz.first), std::max(1, sz.second));
}
Capabilities detect(int fd) { return detect(environment(), fd); }

// ---- layout ----
std::pair<Rect, Rect> Rect::split_h(int left) const {
  left = std::max(0, std::min(w, left));
  return {Rect(x, y, left, h), Rect(x + left, y, w - left, h)};
}
std::pair<Rect, Rect> Rect::split_v(int top) const {
  top = std::max(0, std::min(h, top));
  return {Rect(x, y, w, top), Rect(x, y + top, w, h - top)};
}
Rect Rect::centered(int cw, int ch) const {
  cw = std::min(cw, w); ch = std::min(ch, h);
  return Rect(x + (w - cw) / 2, y + (h - ch) / 2, cw, ch);
}
int center_x(int width, int text_width) { return std::max(0, (width - text_width) / 2); }

// ---- ansi ----
namespace ansi {
const char* const RESET = "\033[0m";
std::string clear() { return "\033[H\033[2J"; }
std::string move(int x, int y) { return "\033[" + std::to_string(y + 1) + ";" + std::to_string(x + 1) + "H"; }
std::string cursor(bool visible) { return visible ? "\033[?25h" : "\033[?25l"; }
std::string title(const std::string& text) {
  std::u32string keep;
  for (char32_t c : utf32(text)) if (c >= 0x20 && c != 0x7f && !(c >= 0x80 && c < 0xA0)) keep += c;
  if (keep.size() > 80) keep.resize(80);
  return "\033]2;" + utf8(keep) + "\033\\";
}
std::string restore() { return std::string(RESET) + clear() + cursor(true); }
}  // namespace ansi

}  // namespace davisual
