// SPDX-License-Identifier: BSD-2-Clause
// Daemonarchy visual SDK, pixel layer (API 2.1). A device-independent RGBA surface that games and animations draw on, and the
// backends that present it: terminal cells (half blocks, quadrants, Braille, shade glyphs, best fit per cell at 16, 256 or 24-bit
// colour) and the FreeBSD vt(4) framebuffer. Design and evidence: docs/roadmap/ansi-ui-sdk.md.
//
// Blending is done in linear light (sRGB values are decoded first), so fades and anti-aliased edges are not too dark.
// Alpha is straight (not premultiplied). Out-of-range drawing is clipped.
#pragma once

#include <cstdint>
#include <map>
#include <memory>
#include <random>
#include <string>
#include <utility>
#include <vector>

#include "davisual.hpp"

namespace davisual::gfx {

constexpr int GFX_API_MINOR = 1;

// ---- colour ----------------------------------------------------------------------------------------------------
struct Px {
  uint8_t r = 0, g = 0, b = 0, a = 255;
  bool operator==(const Px& o) const { return r == o.r && g == o.g && b == o.b && a == o.a; }
  bool operator!=(const Px& o) const { return !(*this == o); }
};
Px rgb(int r, int g, int b, int a = 255);
Px from_color(const Color& c);
Color to_color(const Px& p);
Px parse_hex(const std::string& hex);  // "#rrggbb" or "#rrggbbaa"; anything else is opaque black
float srgb_to_linear(uint8_t v);
uint8_t linear_to_srgb(float v);
// Mix in linear light. The result keeps a lerp of the alpha.
Px lerp(Px a, Px b, double t);
// Source-over compositing in linear light; `cover` scales the source alpha (0..1).
Px over(Px dst, Px src, double cover = 1.0);
// Additive light (glows, sparks): dst + src * cover in linear light, clamped.
Px add(Px dst, Px src, double cover = 1.0);
Px scale(Px p, double f);  // brightness in linear light (f > 1 clamps)
Px hsv(double h, double s, double v);  // h in degrees

// Palettes the cell backend and `quantize` can target.
const std::vector<Px>& palette_vt16();     // the vt(4) console palette (dev/vt/colors/vt_termcolors.c)
const std::vector<Px>& palette_xterm256(); // 6x6x6 cube (16..231) and 24 greys (232..255); indices 0..15 are the vt16 colours
int nearest(const std::vector<Px>& palette, Px p);

// ---- easing ----------------------------------------------------------------------------------------------------
namespace ease {
double smoothstep(double t);
double cubic_in(double t);
double cubic_out(double t);
double cubic_in_out(double t);
double back_out(double t);
double bounce_out(double t);
double elastic_out(double t);
}  // namespace ease
// By name: linear, in, out, in_out, smooth, cubic_in, cubic_out, cubic_in_out, back, bounce, elastic. Unknown: linear.
double apply_ease(const std::string& name, double t);

// ---- surface ---------------------------------------------------------------------------------------------------
enum class Dither { None, Bayer4, Bayer8, FloydSteinberg };
enum class Flip { None = 0, X = 1, Y = 2, Both = 3 };

class Surface {
 public:
  Surface() : w(0), h(0) {}
  Surface(int width, int height, Px fill = Px{0, 0, 0, 255});
  int w, h;
  std::vector<Px> px;

  bool inside(int x, int y) const { return x >= 0 && y >= 0 && x < w && y < h; }
  Px get(int x, int y) const;  // transparent black outside
  void set(int x, int y, Px p);
  void blend(int x, int y, Px p, double cover = 1.0);

  void clear(Px p = Px{0, 0, 0, 255});
  void rect(int x, int y, int rw, int rh, Px p);
  void frame(int x, int y, int rw, int rh, Px p, int thickness = 1);
  void hline(int x, int y, int length, Px p);
  void vline(int x, int y, int length, Px p);
  // Anti-aliased shapes in float coordinates (a pixel centre is at +0.5).
  void line(double x0, double y0, double x1, double y1, Px p, double width = 1.0);
  void disc(double cx, double cy, double r, Px p);
  void ring(double cx, double cy, double r, double thickness, Px p);
  void polygon(const std::vector<std::pair<double, double>>& pts, Px p);  // even-odd, exact horizontal and 4x vertical coverage
  void polyline(const std::vector<std::pair<double, double>>& pts, Px p, double width = 1.0, bool closed = false);
  void round_rect(double x, double y, double rw, double rh, double radius, Px p);
  // Gradients (linear light). `stops` are evenly spaced.
  void gradient_v(int x, int y, int rw, int rh, const std::vector<Px>& stops);
  void gradient_h(int x, int y, int rw, int rh, const std::vector<Px>& stops);
  void gradient_radial(double cx, double cy, double r, Px centre, Px edge);  // edge alpha may be 0 for a glow
  // Copy `src` here at (x, y): opacity scales alpha. Source-over.
  void blit(const Surface& src, int x, int y, double opacity = 1.0, Flip flip = Flip::None);
  // Draw a sub-rectangle of `src`.
  void blit_region(const Surface& src, int sx, int sy, int sw, int sh, int dx, int dy, double opacity = 1.0, Flip flip = Flip::None);
  // Stretch `src` to a rectangle here: nearest or bilinear (linear light).
  void blit_scaled(const Surface& src, int dx, int dy, int dw, int dh, bool bilinear = false, double opacity = 1.0);
  Surface scaled(int nw, int nh, bool bilinear) const;
  // Shrink by averaging every source pixel that falls in a destination pixel (in linear light): text and thin lines survive a large reduction.
  Surface reduced(int nw, int nh) const;
  Surface crop(int x, int y, int cw, int ch) const;
  void fade_to(Px colour, double t);  // every pixel toward `colour` (alpha kept)
  void brightness(double f);
  void multiply_alpha(double f);

  // A sprite from rows of characters and a character-to-colour map; characters not in the map are transparent.
  static Surface from_rows(const std::vector<std::string>& rows, const std::map<char, Px>& colours);
};

// A grid of equally sized tiles from a set; index < 0 draws nothing.
struct TileMap {
  int tile_w = 8, tile_h = 8, cols = 0, rows = 0;
  std::vector<int> tiles;
  std::vector<Surface> set;
  void draw(Surface& dst, int x, int y) const;
  int at(int c, int r) const { return (c < 0 || r < 0 || c >= cols || r >= rows) ? -1 : tiles[r * cols + c]; }
};

// ---- text ------------------------------------------------------------------------------------------------------
// The built-in font is the Terminus BSD Console 8x16 (the vt(4) default font), printable ASCII. `scale` enlarges by whole
// factors; `smooth` upsamples coverage bilinearly and sharpens it with a smoothstep, which gives anti-aliased edges at any size.
constexpr int FONT_W = 8, FONT_H = 16;
int text_width(const std::string& text, int scale = 1);
void draw_text(Surface& s, int x, int y, const std::string& text, Px colour, int scale = 1, bool smooth = false);
void draw_text_shadow(Surface& s, int x, int y, const std::string& text, Px colour, Px shadow, int scale = 1, bool smooth = false);
void draw_text_gradient(Surface& s, int x, int y, const std::string& text, const std::vector<Px>& stops, int scale = 1, bool smooth = false);
bool glyph_bit(char c, int x, int y);  // pixel of the 8x16 glyph

// ---- quantisation and dithering ----------------------------------------------------------------------------------
// Map every pixel to the nearest colour of `palette`, with ordered (Bayer) or error-diffusion dithering. Alpha is kept.
Surface quantize(const Surface& src, const std::vector<Px>& palette, Dither dither = Dither::None);

// ---- transitions -----------------------------------------------------------------------------------------------
enum class Transition { Fade, WipeLeft, WipeRight, WipeUp, WipeDown, Dissolve, SlideLeft, SlideRight, Iris, Blinds, Zoom };
bool transition_kind(const std::string& name, Transition* out);  // fade wipe_left wipe_right wipe_up wipe_down dissolve slide_left slide_right iris blinds zoom
const std::vector<std::string>& transition_names();
// The frame between `a` (t = 0) and `b` (t = 1); both must be the same size. `seed` varies the dissolve pattern.
Surface transition(const Surface& a, const Surface& b, Transition kind, double t, uint32_t seed = 1);

// ---- sub-cell particles ----------------------------------------------------------------------------------------
class Sparks {
 public:
  explicit Sparks(unsigned seed = 1993, double gravity = 90.0) : rng_(seed), gravity_(gravity) {}
  void emit(double x, double y, int count, double speed = 60.0, double life = 0.8, Px colour = Px{255, 200, 80, 255}, double spread = 360.0,
            double direction = 0.0);
  void step(double dt);
  void draw(Surface& s, double glow = 1.5) const;  // additive, each spark fades and cools over its life
  size_t count() const { return list_.size(); }

 private:
  struct Spark { double x, y, vx, vy, life, max; Px colour; };
  std::mt19937 rng_;
  double gravity_;
  std::vector<Spark> list_;
};

// ---- PNG (frame snapshots) -------------------------------------------------------------------------------------
std::vector<uint8_t> encode_png(const Surface& s);  // 8-bit RGBA, stored (uncompressed) deflate: simple and exact
bool write_png(const Surface& s, const std::string& path);
uint64_t hash(const Surface& s);  // FNV-1a over the pixels: a compact snapshot key for tests

// ---- terminal cells --------------------------------------------------------------------------------------------
// One terminal cell shows a block of pixels. Half: 1x2 pixels (8x8 each), Quad: 2x4 (4x4 each, so
// pixels are square), Braille: 2x4 (one colour for the dots). Quad mixes the quadrants with the quarter-height blocks. The best
// (glyph, foreground, background) is chosen per cell for the palette of `depth`. With `shades`, the 25/50/75 percent shade glyphs
// are candidates too: one cell then shows a blend of two palette colours, which is what makes fades smooth in 16 colours.
enum class CellMode { Half, Quad, Braille };
struct CellOptions {
  std::string depth = "truecolor";  // truecolor, 256, 16 or 8
  CellMode mode = CellMode::Quad;
  bool shades = true;               // only used below truecolor
  bool unicode = true;              // false: ASCII density ramp, one colour pair per cell
  Px under = Px{0, 0, 0, 255};      // what transparent pixels show
};
int cell_pixels_w(CellMode m);
int cell_pixels_h(CellMode m);
// Draw `s` on `canvas` with its top-left cell at (cx, cy). Cells whose pixels are all transparent are left alone.
void render_cells(const Surface& s, Canvas& canvas, int cx, int cy, const CellOptions& options);
// The depth string for a Capabilities (truecolor/256/16/8); the vt(4) console is 16.
std::string cell_depth(const Capabilities& caps);

// What the vt(4) console would show for `canvas`: 8x16 cells, the Terminus ASCII glyphs, the block elements (halves, quadrants, the three
// shades as Terminus draws them) and Braille dots; any other glyph is drawn as a box. Colours are snapped to the palette of `depth`.
// For previews, screendump-style snapshots and tests; not a terminal emulator.
Surface rasterize(const Canvas& canvas, const std::string& depth = "16");

// Replay terminal output (cursor moves, erases, SGR colours of 8/16/256/24-bit, UTF-8 text) onto a canvas of `cols` x `rows`: what a
// terminal of that size would show after the bytes. For screendump-style checks of the installer screens (see `ansi-shot`).
Canvas ansi_replay(const std::string& bytes, int cols, int rows);

// ---- framebuffer (FreeBSD vt(4))   -------------------------------------------------------------------------------
// True pixels on the console. Opens the console tty, switches it to graphics mode (vt stops drawing text), maps the frame buffer
// and restores text mode when destroyed. Available only on FreeBSD with a 32 bits per pixel frame buffer; open() says why not.
class Framebuffer {
 public:
  static std::unique_ptr<Framebuffer> open(int tty_fd, std::string* why = nullptr);
  ~Framebuffer();
  Framebuffer(const Framebuffer&) = delete;
  Framebuffer& operator=(const Framebuffer&) = delete;
  int width() const { return w_; }
  int height() const { return h_; }
  // Copy `s` to the screen, centred (the rest is cleared on the first call); a larger surface is cropped.
  void present(const Surface& s);
  void restore();  // back to text mode; idempotent

 private:
  Framebuffer() = default;
  int fd_ = -1, w_ = 0, h_ = 0, stride_ = 0, rshift_ = 16, gshift_ = 8, bshift_ = 0;
  size_t size_ = 0;
  uint8_t* mem_ = nullptr;
  bool graphics_ = false, cleared_ = false;
};

}  // namespace davisual::gfx
