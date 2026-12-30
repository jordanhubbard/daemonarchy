// SPDX-License-Identifier: BSD-2-Clause
// ansi-shot OUTPUT.bin OUT.png [COLSxROWS] [16|truecolor]: replay recorded terminal output (a `script` capture, a pty log, a screen's
// bytes) as a terminal of that size would show it, written as a PNG in the vt(4) console's own cell look.
#include <cstdio>
#include <fstream>
#include <sstream>

#include "gfx.hpp"

int main(int argc, char** argv) {
  if (argc < 3) { std::fprintf(stderr, "usage: ansi-shot IN OUT.png [COLSxROWS] [16|truecolor]\n"); return 2; }
  int cols = 80, rows = 25;
  if (argc > 3) std::sscanf(argv[3], "%dx%d", &cols, &rows);
  std::string depth = argc > 4 ? argv[4] : "16";
  std::ifstream in(argv[1], std::ios::binary);
  std::stringstream ss;
  ss << in.rdbuf();
  davisual::Canvas c = davisual::gfx::ansi_replay(ss.str(), cols, rows);
  return davisual::gfx::write_png(davisual::gfx::rasterize(c, depth), argv[2]) ? 0 : 1;
}
