// SPDX-License-Identifier: BSD-2-Clause
// Daemonarchy's flourishes (port of charm.py): the mascot, sparkles, fireworks and short terminal animations,
// drawn with //system/visual. Decorative and tied to real events; none implies progress. Nothing here fails a caller.
#pragma once

#include <iosfwd>
#include <memory>
#include <string>
#include <vector>

#include "system/visual/davisual.hpp"

namespace dainstall::charm {

constexpr int MASCOT_W = 12, MASCOT_H = 5;

const std::vector<std::string> &mascot_frame(const std::string &expression, bool unicode);
davisual::Style mascot_style(char32_t ch, int row, int col);
// Blinks and glances are decorative; "work" follows a measured level.
std::string mascot_expression(double now, const std::string &mood = "idle", double level = 0.0, bool reduced = false);

// Where and how to draw. `play` is called with a sound cue name; the default sends it to the sound server.
struct Term {
  Term(std::ostream &out, davisual::Capabilities caps, std::shared_ptr<davisual::Clock> clock,
       std::function<void(const std::string &)> play = nullptr);
  std::ostream &out;
  davisual::Capabilities caps;
  davisual::Colors colors;
  std::shared_ptr<davisual::Clock> clock;
  std::function<void(const std::string &)> play;
  void write(const std::string &text);
};

void transition(Term &t, const std::string &title, int left = 0);
void result(Term &t, bool ok, const std::string &text, int left = 0);
void warn(Term &t, const std::string &text, int left = 0);
void cheer(Term &t, const std::string &title, const std::string &subtitle = "");
std::vector<std::string> read_logo(const std::string &path);
// `stop` is polled; true ends the animation.
void attract(Term &t, const std::string &logo_path, int top, std::function<bool()> stop, int max_frames = -1);
void welcome(Term &t, const std::string &logo_path, int logo_row, int tagline_row, int hint_row,
             const std::string &tagline, const std::string &hint);
void logo_frame(Term &t, const std::string &logo_path, int left);

// The command line of charm; returns 0 always.
int run(int argc, char **argv);

}  // namespace dainstall::charm
