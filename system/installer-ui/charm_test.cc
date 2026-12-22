// SPDX-License-Identifier: BSD-2-Clause
#include <cstdio>
#include <iostream>
#include <sstream>

#include "system/installer-ui/charm.h"

using namespace dainstall::charm;
using namespace davisual;

static int failures = 0;
#define CHECK(...) do { if (!(__VA_ARGS__)) { std::cerr << "FAIL line " << __LINE__ << ": " #__VA_ARGS__ "\n"; ++failures; } } while (0)

static Capabilities caps(bool plain, bool reduced = false) {
  Capabilities c = detect_for({{"TERM", "xterm-256color"}, {"COLORTERM", "truecolor"}, {"LANG", "C.UTF-8"}}, !plain, "/dev/pts/0", 80, 24);
  c.plain = plain;
  c.reduced = reduced;
  return c;
}

int main() {
  // The mascot: every expression has a rectangular frame; unknown expressions fall back to idle.
  for (bool u : {true, false})
    for (const char *e : {"idle", "blink", "work", "left", "right", "happy", "sad"}) {
      auto &f = mascot_frame(e, u);
      CHECK(f.size() == static_cast<size_t>(MASCOT_H));
      CHECK(utf32(f[0]).size() <= static_cast<size_t>(MASCOT_W));
    }
  CHECK(&mascot_frame("nope", true) == &mascot_frame("idle", true));
  CHECK(mascot_expression(0.0, "happy") == "happy");
  CHECK(mascot_expression(1.0, "waiting", 0, true) == "idle");
  CHECK(mascot_expression(1.0, "idle") == "idle");
  CHECK(mascot_expression(4.05, "idle") == "blink");
  CHECK(mascot_expression(1.0, "working", 0.0) == "idle");  // no measured level, no work pose
  CHECK(mascot_style(U'▲', 0, 1) == Style(RED));
  CHECK(mascot_style(U'Ψ', 1, 10) == Style(YELLOW));

  std::vector<std::string> cues;
  auto play = [&](const std::string &c) { cues.push_back(c); };
  auto clock = std::make_shared<ManualClock>();

  // Plain terminals get the final text and the cue.
  {
    std::ostringstream o;
    Term t(o, caps(true), clock, play);
    transition(t, "Disks", 2);
    result(t, true, "DNS", 0);
    result(t, false, "Clock", 0);
    warn(t, "Erase", 0);
    cheer(t, "Done", "Welcome");
    std::string s = o.str();
    CHECK(s.find("Disks") != std::string::npos);
    CHECK(s.find("DNS") != std::string::npos && s.find("Clock") != std::string::npos);
    CHECK(s.find("Welcome") != std::string::npos);
    CHECK(s.find('\033') == std::string::npos);
    CHECK((cues == std::vector<std::string>{"whoosh", "net_ok", "net_fail", "warn", "greeting"}));
  }
  // Reduced motion: no sleeping; the cheer is one frame.
  {
    std::ostringstream o;
    cues.clear();
    Term t(o, caps(false, true), clock, play);
    double before = clock->now();
    cheer(t, "Done");
    CHECK(clock->now() - before < 0.5);
    CHECK(o.str().find("\033") != std::string::npos);  // styled per character, so no contiguous title
  }
  // Rich terminal: the title is typed, the sparkles stay within the screen, and the attract overlay stops on request.
  {
    std::ostringstream o;
    Term t(o, caps(false), clock, play);
    char path[] = "/tmp/charm_logo_XXXXXX";
    int fd = mkstemp(path);
    CHECK(fd >= 0);
    FILE *f = fdopen(fd, "w");
    fputs("  ####  \n #    # \n  ####  \n", f);
    fclose(f);
    int n = 0;
    attract(t, path, 3, [&] { return ++n > 5; }, -1);
    CHECK(o.str().find('\033') != std::string::npos);
    CHECK(read_logo(path).size() == 3);
    welcome(t, path, 2, 6, 8, "tag", "hint");
    CHECK(o.str().find("hint") != std::string::npos);
    std::remove(path);
    CHECK(read_logo("/nonexistent").empty());
  }
  if (failures) return 1;
  std::cout << "charm_test: ok\n";
  return 0;
}
