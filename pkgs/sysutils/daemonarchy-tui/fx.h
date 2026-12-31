// daemonarchy-tui effects: the animated logo and the transition between two screens, drawn with the pixel layer of the visual SDK
// (system/visual/gfx.hpp). A screen is the bytes the program wrote to the terminal; it is replayed into cells, rendered to pixels, mixed
// frame by frame (dissolve, wipe, iris...) and put back on the terminal as best-fit cells for the colours the terminal has (16 on the vt(4)
// console, with shade glyphs for the in-between colours). The last frame written is always the real screen, byte for byte.
#pragma once
#include <functional>
#include <string>
#include <vector>

namespace dtui::fx {

struct Caps {
  bool enabled = false;      // a terminal that can show it: a tty, colour, Unicode, no reduced motion, big enough
  std::string depth = "16";  // truecolor, 256, 16 or 8
};
// Decide from the output descriptor and the environment (TERM, LANG/LC_ALL, DAEMONARCHY_REDUCED_MOTION, DAEMONARCHY_FX=off|on).
Caps detect(int out_fd, int cols, int rows, bool color);

using Put = std::function<void(const std::string &)>;
using Sleep = std::function<void(double seconds)>;

// The frames only (for tests and previews): from `before` to `after` on a cols x rows terminal; kind is a gfx transition name or "auto".
// Each element is the terminal output that draws that frame over the previous one.
std::vector<std::string> transition_frames(const std::string &before, const std::string &after, int cols, int rows, const Caps &caps, const std::string &kind = "auto", int frames = 12);
// The logo revealed by a light sweep with a glow and sparks; the last frame is the logo as the static welcome screen draws it.
std::vector<std::string> intro_frames(const std::vector<std::string> &logo, int cols, int rows, const Caps &caps, int frames = 24);

// Play frames with a pause between them (the default sleeps; tests pass their own).
void play(const std::vector<std::string> &frames, const Put &put, double seconds_per_frame = 1.0 / 30, const Sleep &sleep = nullptr);

}  // namespace dtui::fx
