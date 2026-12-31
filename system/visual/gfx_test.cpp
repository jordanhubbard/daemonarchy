// SPDX-License-Identifier: BSD-2-Clause
// Tests of the pixel layer: colour maths, drawing, text, quantisation, transitions, PNG and the terminal-cell backend.
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <set>

#include "system/visual/gfx.hpp"

using namespace davisual;
using namespace davisual::gfx;

static int failures = 0;
#define CHECK(c) do { if (!(c)) { ++failures; std::cerr << "FAIL line " << __LINE__ << ": " #c "\n"; } } while (0)
#define TEST(name) static void name()
#define RUN(name) do { std::cout << "run " #name "\n"; name(); } while (0)

static std::string tmpdir() { const char* t = std::getenv("TEST_TMPDIR"); return t ? t : "/tmp"; }
static bool near(int a, int b, int tol) { return std::abs(a - b) <= tol; }

TEST(colour_tests) {
  Px mid = lerp(Px{0, 0, 0, 255}, Px{255, 255, 255, 255}, 0.5);
  CHECK(near(mid.r, 188, 2));  // half the light of white is 188 in sRGB, not 128
  CHECK(lerp(Px{10, 20, 30, 255}, Px{200, 100, 50, 255}, 0) == (Px{10, 20, 30, 255}));
  CHECK(lerp(Px{10, 20, 30, 255}, Px{200, 100, 50, 255}, 1) == (Px{200, 100, 50, 255}));
  Px o = over(Px{0, 0, 0, 255}, Px{255, 255, 255, 128});
  CHECK(o.a == 255 && o.r > 150 && o.r < 230);
  CHECK(over(Px{1, 2, 3, 255}, Px{9, 9, 9, 0}) == (Px{1, 2, 3, 255}));
  CHECK(parse_hex("#ff8000") == (Px{255, 128, 0, 255}));
  CHECK(parse_hex("#ff800040") == (Px{255, 128, 0, 64}));
  CHECK(parse_hex("nope") == (Px{0, 0, 0, 255}));
  CHECK(hsv(0, 1, 1) == (Px{255, 0, 0, 255}));
  CHECK(palette_vt16().size() == 16 && palette_xterm256().size() == 256);
  CHECK(nearest(palette_vt16(), Px{250, 250, 250, 255}) == 15);
  CHECK(apply_ease("bounce", 1.0) == 1.0 && apply_ease("nope", 0.25) == 0.25 && ease::back_out(0.7) > 1.0);
}

TEST(drawing_tests) {
  Surface s(20, 20, Px{0, 0, 0, 255});
  s.rect(2, 2, 4, 4, Px{255, 0, 0, 255});
  CHECK(s.get(2, 2).r == 255 && s.get(5, 5).r == 255 && s.get(6, 6).r == 0);
  s.rect(-5, 0, 100, 1, Px{0, 255, 0, 255});  // clipped, no crash
  CHECK(s.get(0, 0).g == 255 && s.get(19, 0).g == 255);
  Surface l(20, 20, Px{0, 0, 0, 255});
  l.line(1, 1, 18, 9, Px{255, 255, 255, 255}, 1.0);
  int partial = 0;
  for (auto& p : l.px) if (p.r > 0 && p.r < 255) ++partial;
  CHECK(partial > 10);  // anti-aliased edge pixels
  Surface d(40, 40, Px{0, 0, 0, 255});
  d.disc(20, 20, 10, Px{255, 255, 255, 255});
  double sum = 0;
  for (auto& p : d.px) sum += srgb_to_linear(p.r);
  CHECK(std::fabs(sum - 3.14159 * 100) < 12);  // coverage sums to the area of the disc
  Surface p(20, 20, Px{0, 0, 0, 255});
  p.polygon({{2, 2}, {12, 2}, {12, 12}, {2, 12}}, Px{255, 255, 255, 255});
  double area = 0;
  for (auto& q : p.px) area += srgb_to_linear(q.r);
  CHECK(std::fabs(area - 100) < 1.0);
  Surface g(1, 11);
  g.gradient_v(0, 0, 1, 11, {Px{0, 0, 0, 255}, Px{255, 255, 255, 255}});
  CHECK(g.get(0, 0).r == 0 && g.get(0, 10).r == 255 && g.get(0, 5).r > 150);
  Surface sp = Surface::from_rows({"ab", ".a"}, {{'a', Px{1, 2, 3, 255}}, {'b', Px{4, 5, 6, 255}}});
  CHECK(sp.w == 2 && sp.get(1, 0).r == 4 && sp.get(0, 1).a == 0);
  Surface dst(4, 2, Px{0, 0, 0, 255});
  dst.blit(sp, 0, 0, 1.0, Flip::X);
  CHECK(dst.get(0, 0).r == 4 && dst.get(1, 0).r == 1);
  Surface big = sp.scaled(8, 4, false);
  CHECK(big.get(7, 0).r == 4 && big.get(0, 3).a == 0);
  Surface sm = sp.scaled(8, 4, true);
  Surface half(4, 2, Px{255, 255, 255, 255});
  half.rect(0, 0, 2, 2, Px{0, 0, 0, 255});
  Surface red = half.reduced(2, 1);   // a black half and a white half
  CHECK(red.get(0, 0).r == 0 && red.get(1, 0).r == 255);
  Surface mixed = half.reduced(1, 1);  // half the light of white: 188 in sRGB
  CHECK(near(mixed.get(0, 0).r, 188, 2));
  CHECK(sm.w == 8);
}

TEST(text_tests) {
  CHECK(text_width("abc", 2) == 3 * 8 * 2);
  CHECK(glyph_bit('A', 3, 2) || glyph_bit('A', 4, 2));  // the top of the A
  CHECK(!glyph_bit('A', 0, 0) && !glyph_bit(' ', 3, 5));
  Surface s(80, 20, Px{0, 0, 0, 255});
  draw_text(s, 0, 0, "Hi", Px{255, 255, 255, 255});
  int lit = 0;
  for (auto& p : s.px) lit += p.r == 255;
  CHECK(lit > 20);
  Surface big(160, 40, Px{0, 0, 0, 255});
  draw_text(big, 0, 0, "Hi", Px{255, 255, 255, 255}, 2, true);
  int partial = 0;
  for (auto& p : big.px) partial += p.r > 0 && p.r < 255;
  CHECK(partial > 20);  // smooth text has anti-aliased edges
  Surface plain(160, 40, Px{0, 0, 0, 255});
  draw_text(plain, 0, 0, "Hi", Px{255, 255, 255, 255}, 2, false);
  int pp = 0;
  for (auto& p : plain.px) pp += p.r > 0 && p.r < 255;
  CHECK(pp == 0);
  // Integer-only path: a stable snapshot key.
  Surface a(32, 16, Px{0, 0, 0, 255}), b(32, 16, Px{0, 0, 0, 255});
  draw_text(a, 0, 0, "DA", Px{255, 255, 255, 255});
  draw_text(b, 0, 0, "DA", Px{255, 255, 255, 255});
  CHECK(hash(a) == hash(b));
  b.set(0, 0, Px{1, 0, 0, 255});
  CHECK(hash(a) != hash(b));
}

TEST(quantize_tests) {
  Surface ramp(64, 4);
  for (int x = 0; x < 64; ++x) ramp.rect(x, 0, 1, 4, Px{static_cast<uint8_t>(x * 4), static_cast<uint8_t>(x * 4), static_cast<uint8_t>(x * 4), 255});
  for (Dither d : {Dither::None, Dither::Bayer4, Dither::Bayer8, Dither::FloydSteinberg}) {
    Surface q = quantize(ramp, palette_vt16(), d);
    std::set<uint32_t> used;
    for (auto& p : q.px) used.insert((p.r << 16) | (p.g << 8) | p.b);
    bool all = true;
    for (auto u : used) {
      bool found = false;
      for (auto& c : palette_vt16()) found |= (static_cast<uint32_t>((c.r << 16) | (c.g << 8) | c.b) == u);
      all &= found;
    }
    CHECK(all);
  }
  // Error diffusion keeps the local average: a mid grey becomes a mix, not one colour.
  Surface flat(32, 32, Px{100, 100, 100, 255});
  Surface fs = quantize(flat, palette_vt16(), Dither::FloydSteinberg);
  std::set<uint32_t> kinds;
  for (auto& p : fs.px) kinds.insert(p.r);
  CHECK(kinds.size() >= 2);
  Surface plain = quantize(flat, palette_vt16(), Dither::None);
  std::set<uint32_t> one;
  for (auto& p : plain.px) one.insert(p.r);
  CHECK(one.size() == 1);
}

TEST(transition_tests) {
  Surface a(32, 24, Px{255, 0, 0, 255}), b(32, 24, Px{0, 0, 255, 255});
  for (auto& name : transition_names()) {
    Transition k;
    CHECK(transition_kind(name, &k));
    CHECK(hash(transition(a, b, k, 0.0)) == hash(a));
    CHECK(hash(transition(a, b, k, 1.0)) == hash(b));
    Surface m = transition(a, b, k, 0.5);
    CHECK(m.w == 32 && m.h == 24);
    CHECK(hash(m) != hash(a) && hash(m) != hash(b));
  }
  CHECK(!transition_kind("nope", nullptr));
  Surface w = transition(a, b, Transition::WipeRight, 0.5);
  CHECK(w.get(0, 5).b > 200 && w.get(31, 5).r > 200);  // wipe right: b reveals from the left
  Surface s = transition(a, b, Transition::SlideLeft, 0.5);
  CHECK(s.get(0, 0).r == 255 && s.get(31, 0).b == 255);
}

TEST(png_tests) {
  Surface s(3, 2, Px{10, 20, 30, 255});
  auto png = encode_png(s);
  CHECK(png.size() > 50 && png[1] == 'P' && png[2] == 'N' && png[3] == 'G');
  CHECK(png[png.size() - 8] == 'I' || png[png.size() - 8] == 0);  // ends with IEND chunk
  CHECK(write_png(s, tmpdir() + "/gfx_test.png"));
}

static std::string row0(const Canvas& c) { return c.plain().empty() ? "" : c.plain()[0]; }

TEST(cell_tests) {
  CellOptions o;
  o.depth = "truecolor";
  o.mode = CellMode::Half;
  Surface two(1, 2);
  two.set(0, 0, Px{255, 0, 0, 255});
  two.set(0, 1, Px{0, 0, 255, 255});
  Canvas c(1, 1);
  render_cells(two, c, 0, 0, o);
  CHECK(row0(c) == "\xE2\x96\x80");  // upper half block
  CHECK(c.styles[0][0].fg && c.styles[0][0].fg->r == 255 && c.styles[0][0].bg && c.styles[0][0].bg->b == 255);
  // A solid colour is one background colour, no glyph.
  Surface solid(2, 4, Px{40, 90, 200, 255});
  o.mode = CellMode::Quad;
  Canvas c2(1, 1);
  render_cells(solid, c2, 0, 0, o);
  CHECK(c2.chars[0][0] == U' ' && c2.styles[0][0].bg && c2.styles[0][0].bg->g == 90);
  // Quadrants: one lit pixel.
  Surface one(2, 4, Px{0, 0, 0, 255});
  one.set(1, 0, Px{255, 255, 255, 255});
  one.set(1, 1, Px{255, 255, 255, 255});
  Canvas c3(1, 1);
  render_cells(one, c3, 0, 0, o);
  CHECK(c3.chars[0][0] == 0x259D);  // upper right quadrant
  // Transparent pixels leave the canvas alone.
  Surface clear(2, 4, Px{0, 0, 0, 0});
  Canvas c4(1, 1);
  c4.put(0, 0, "x");
  render_cells(clear, c4, 0, 0, o);
  CHECK(c4.chars[0][0] == U'x');
  // 16 colours: every colour used is in the vt palette, and a grey fade uses shade glyphs.
  o.depth = "16";
  Surface fade(40, 4);
  for (int x = 0; x < 40; ++x) fade.rect(x, 0, 1, 4, Px{static_cast<uint8_t>(x * 6), static_cast<uint8_t>(x * 6), static_cast<uint8_t>(x * 6), 255});
  Canvas c5(20, 1);
  render_cells(fade, c5, 0, 0, o);
  std::set<char32_t> glyphs;
  bool inpal = true;
  for (int x = 0; x < 20; ++x) {
    glyphs.insert(c5.chars[0][x]);
    for (auto col : {c5.styles[0][x].fg, c5.styles[0][x].bg}) {
      bool f = false;
      for (auto& v : VT16) f |= (col && v == *col);
      inpal &= f;
    }
  }
  CHECK(inpal);
  CHECK(glyphs.count(0x2591) + glyphs.count(0x2592) + glyphs.count(0x2593) > 0);
  CellOptions ns = o;
  ns.shades = false;
  Canvas c6(20, 1);
  render_cells(fade, c6, 0, 0, ns);
  for (int x = 0; x < 20; ++x) CHECK(c6.chars[0][x] != 0x2591 && c6.chars[0][x] != 0x2592 && c6.chars[0][x] != 0x2593);
  // 256 colours: exact palette entries come back through the terminal's own mapping.
  o.depth = "256";
  Canvas c7(20, 1);
  render_cells(fade, c7, 0, 0, o);
  CHECK(c7.styles[0][10].bg || c7.styles[0][10].fg);
  // Braille and ASCII.
  CellOptions br;
  br.depth = "truecolor"; br.mode = CellMode::Braille;
  Surface dots(2, 4, Px{0, 0, 0, 255});
  dots.set(0, 0, Px{255, 255, 255, 255});
  Canvas c8(1, 1);
  render_cells(dots, c8, 0, 0, br);
  CHECK(c8.chars[0][0] == 0x2801);
  CellOptions as;
  as.depth = "8"; as.unicode = false; as.mode = CellMode::Half;
  Surface lit(1, 2, Px{255, 255, 255, 255});
  Canvas c9(1, 1);
  render_cells(lit, c9, 0, 0, as);
  CHECK(c9.chars[0][0] == U'@');
  // Output goes through the ordinary Screen path.
  Colors col("16");
  auto rows = c5.rows(col);
  CHECK(!rows.empty() && rows[0].find("\033[") != std::string::npos);
}

TEST(replay_tests) {
  std::string out = "\033[2J\033[3;5H\033[1;31mHi\033[0m\033[1;1H\033[48;5;21m \033[48;2;1;2;3m \033[0m\r\nx\033[K";
  Canvas c = ansi_replay(out, 20, 5);
  CHECK(c.chars[2][4] == U'H' && c.chars[2][5] == U'i');
  CHECK(c.styles[2][4].fg && c.styles[2][4].fg->r == 128 && c.styles[2][4].bold);
  CHECK(c.styles[0][0].bg && c.styles[0][0].bg->b == 255 && c.styles[0][1].bg && c.styles[0][1].bg->b == 3);
  CHECK(c.chars[1][0] == U'x');
  Canvas moved = ansi_replay("ab\033[1Dc\033[2;1Hz", 5, 3);
  CHECK(moved.chars[0][1] == U'c' && moved.chars[1][0] == U'z');
}

TEST(sparks_tests) {
  Sparks sp(7);
  sp.emit(20, 20, 30, 50, 0.5);
  CHECK(sp.count() == 30);
  Surface s(40, 40, Px{0, 0, 0, 255});
  sp.step(0.1);
  sp.draw(s);
  int lit = 0;
  for (auto& p : s.px) lit += p.r > 0;
  CHECK(lit > 5);
  for (int i = 0; i < 20; ++i) sp.step(0.1);
  CHECK(sp.count() == 0);
}

TEST(framebuffer_tests) {
  std::string why;
  auto fb = Framebuffer::open(0, &why);
  CHECK(!fb);  // stdin of a test is not the console
  CHECK(!why.empty());
}

int main() {
  RUN(colour_tests); RUN(drawing_tests); RUN(text_tests); RUN(quantize_tests); RUN(transition_tests);
  RUN(png_tests); RUN(replay_tests); RUN(cell_tests); RUN(sparks_tests); RUN(framebuffer_tests);
  std::cout << (failures ? "FAILED\n" : "gfx_test: all passed\n");
  return failures ? 1 : 0;
}
