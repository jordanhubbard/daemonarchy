// mklogo: renders the Daemonarchy block-letter logo (logo.txt) into the kernel's boot splash, sys/dev/vt/logo/logo_daemonarchy.c.
//
//   mklogo logo.txt > pkgs/kernel/core/dev/vt/logo/logo_daemonarchy.c
//
// vt(4) draws vt_logo_image (a 1 bit per pixel bitmap, most significant bit first, rows padded to a byte) in the middle of the framebuffer while the
// kernel boots with the console muted (boot -m), as the installer medium and the installed system do. It was the FreeBSD logo; this makes it ours.
// A character cell becomes 6 x 12 pixels: a full block is all set, the upper and lower half blocks set their half, a space is clear.
// A build tool, not part of the product; the output is checked in (the kernel does not run it).
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <string>
#include <vector>

namespace {
constexpr int CW = 6, CH = 12;

std::vector<std::u32string> read_lines(const char *path) {
  std::ifstream in(path, std::ios::binary);
  std::vector<std::u32string> rows;
  std::string line;
  while (std::getline(in, line)) {
    std::u32string u;
    for (size_t i = 0; i < line.size();) {
      unsigned char c = (unsigned char)line[i];
      int n = c < 0x80 ? 1 : (c >> 5) == 6 ? 2 : (c >> 4) == 14 ? 3 : 4;
      char32_t cp = n == 1 ? c : c & (0xff >> (n + 1));
      for (int k = 1; k < n && i + k < line.size(); k++) cp = (cp << 6) | ((unsigned char)line[i + k] & 0x3f);
      u.push_back(cp);
      i += (size_t)n;
    }
    rows.push_back(u);
  }
  while (!rows.empty() && rows.back().empty()) rows.pop_back();
  return rows;
}
}  // namespace

int main(int argc, char **argv) {
  if (argc != 2) { fputs("usage: mklogo logo.txt > logo_daemonarchy.c\n", stderr); return 64; }
  auto rows = read_lines(argv[1]);
  size_t cols = 0;
  for (auto &r : rows) cols = r.size() > cols ? r.size() : cols;
  if (rows.empty() || cols == 0) { fputs("mklogo: empty logo\n", stderr); return 1; }
  int W = (int)cols * CW, H = (int)rows.size() * CH, stride = (W + 7) / 8;
  std::vector<uint8_t> bits((size_t)stride * H, 0);
  auto set = [&](int x, int y) { bits[(size_t)y * stride + x / 8] |= (uint8_t)(0x80 >> (x % 8)); };
  for (size_t r = 0; r < rows.size(); r++)
    for (size_t c = 0; c < rows[r].size(); c++) {
      char32_t ch = rows[r][c];
      int y0 = 0, y1 = 0;
      if (ch == U'\u2588') { y0 = 0; y1 = CH; }            // full block
      else if (ch == U'\u2580') { y0 = 0; y1 = CH / 2; }   // upper half
      else if (ch == U'\u2584') { y0 = CH / 2; y1 = CH; }  // lower half
      else if (ch != U' ') { y0 = 0; y1 = CH; }            // anything else is ink
      for (int y = y0; y < y1; y++)
        for (int x = 0; x < CW; x++) set((int)c * CW + x, (int)r * CH + y);
    }
  printf("/*-\n * SPDX-License-Identifier: BSD-2-Clause\n *\n"
         " * The Daemonarchy boot splash, drawn by vt(4) while the kernel boots with the console muted. Generated from release/live/logo.txt by\n"
         " * release/live/mklogo.cc (mklogo logo.txt > this file); do not edit. It replaces logo_freebsd.c: the symbols are the same.\n */\n\n"
         "#include <sys/cdefs.h>\n"
         "unsigned int vt_logo_width = %d;\nunsigned int vt_logo_height = %d;\nunsigned int vt_logo_depth = 1;\n\n"
         "unsigned char vt_logo_image[] = {",
         W, H);
  for (size_t i = 0; i < bits.size(); i++) printf("%s0x%02x,", i % 12 == 0 ? "\n\t" : " ", bits[i]);
  printf("\n};\n");
  return 0;
}
