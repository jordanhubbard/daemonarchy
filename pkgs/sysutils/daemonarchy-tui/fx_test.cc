// Tests of the effects: the animated logo and the transitions between screens (fx.h), and their use by the screens.
#include <fcntl.h>
#include <unistd.h>

#include <cstdio>
#include <cstdlib>
#include <string>

#include "fx.h"
#include "system/visual/gfx.hpp"
#include "tui.h"

static int failures = 0;
#define CHECK(c) do { if (!(c)) { fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); failures++; } } while (0)

static bool has(const std::string &s, const std::string &t) { return s.find(t) != std::string::npos; }

static std::string screen(const std::string &word, int row) {
  return "\x1b[?25l\x1b[H\x1b[2J\x1b[" + std::to_string(row) + ";10H\x1b[1;95m" + word + "\x1b[0m";
}

int main() {
  using namespace dtui;
  // detection
  setenv("TERM", "xterm-256color", 1);
  setenv("DAEMONARCHY_FX", "off", 1);
  CHECK(!fx::detect(1, 80, 25, true).enabled);
  setenv("DAEMONARCHY_FX", "on", 1);
  CHECK(fx::detect(1, 80, 25, true).enabled);
  CHECK(!fx::detect(1, 80, 25, false).enabled);   // no colour
  CHECK(!fx::detect(1, 30, 25, true).enabled);    // too narrow
  setenv("DAEMONARCHY_REDUCED_MOTION", "1", 1);
  CHECK(!fx::detect(1, 80, 25, true).enabled);
  unsetenv("DAEMONARCHY_REDUCED_MOTION");

  fx::Caps caps;
  caps.enabled = true;
  caps.depth = "16";
  // transition: frames between two screens, ending on the real one
  std::string a = screen("BEFORE", 5), b = screen("AFTER", 12);
  auto frames = fx::transition_frames(a, b, 80, 25, caps, "dissolve", 8);
  CHECK(frames.size() == 8);
  CHECK(frames.back() == "\x1b[0m\x1b[2J" + b);
  std::string upto;
  for (size_t i = 0; i + 1 < frames.size(); ++i) upto += frames[i];
  CHECK(has(upto, "\x1b["));
  // the middle frames are neither of the screens: they show cells of both (replayed through the SDK interpreter)
  std::string half;
  for (size_t i = 0; i < 4; ++i) half += frames[i];
  davisual::Canvas mid = davisual::gfx::ansi_replay(half, 80, 25);
  int lit = 0;
  for (auto &row : mid.chars) for (char32_t c : row) lit += c != U' ';
  CHECK(lit > 0);
  // every kind of transition runs and ends on the screen
  for (auto &name : davisual::gfx::transition_names()) {
    auto f = fx::transition_frames(a, b, 60, 20, caps, name, 4);
    CHECK(f.size() == 4 && f.back() == "\x1b[0m\x1b[2J" + b);
  }
  // 256 colours and true colour give frames too
  caps.depth = "256";
  CHECK(fx::transition_frames(a, b, 60, 20, caps, "fade", 3).size() == 3);
  caps.depth = "16";

  // intro: the logo is revealed; the last frame shows it
  std::vector<std::string> logo = {"████████▄   ▄████████", "███   ▀███ ███    ███", "████████▀  ███    ███"};
  auto intro = fx::intro_frames(logo, 80, 25, caps, 10);
  CHECK(intro.size() == 11);
  std::string all;
  for (auto &f : intro) all += f;
  davisual::Canvas end = davisual::gfx::ansi_replay(all, 80, 25);
  int bright = 0;
  for (int y = 0; y < 25; ++y) for (int x = 0; x < 80; ++x) bright += end.chars[y][x] != U' ';
  CHECK(bright > 30);
  std::string first;
  davisual::Canvas start = davisual::gfx::ansi_replay(intro[0], 80, 25);
  int first_lit = 0;
  for (int y = 0; y < 25; ++y) for (int x = 0; x < 80; ++x) first_lit += start.chars[y][x] != U' ';
  CHECK(first_lit < bright);   // it starts mostly dark

  // play: paced by the injected sleep
  int slept = 0;
  std::string got;
  fx::play(frames, [&](const std::string &s) { got += s; }, 0.02, [&](double) { slept++; });
  CHECK(slept == (int)frames.size() && has(got, "AFTER"));

  // the screens use them when asked to: two menus with a transition between them
  int in_p[2], out_p[2];
  if (pipe(in_p) || pipe(out_p)) abort();
  std::string keys = "\n\n";
  if (write(in_p[1], keys.data(), keys.size()) < 0) abort();
  close(in_p[1]);
  fcntl(out_p[0], F_SETFL, O_NONBLOCK);
  Options o;
  o.rows = 25; o.cols = 80; o.logo_path = "/nonexistent/logo.txt";
  int sleeps = 0;
  o.sleep = [&](double) { sleeps++; };
  {
    Terminal t(in_p[0], out_p[1], o);
    t.menu("First", {{"a", "one"}, {"b", "two"}});
    t.menu("Second", {{"c", "three"}});
  }
  std::string drawn;
  char buf[8192];
  ssize_t n;
  while ((n = read(out_p[0], buf, sizeof buf)) > 0) drawn.append(buf, (size_t)n);
  CHECK(has(drawn, "First") && has(drawn, "Second"));
  CHECK(sleeps >= 8);   // the transition between the two menus was played
  // and not when they are off
  setenv("DAEMONARCHY_FX", "off", 1);
  sleeps = 0;
  int in2[2], out2[2];
  if (pipe(in2) || pipe(out2)) abort();
  if (write(in2[1], keys.data(), keys.size()) < 0) abort();
  close(in2[1]);
  {
    Terminal t(in2[0], out2[1], o);
    t.menu("First", {{"a", "one"}});
    t.menu("Second", {{"c", "three"}});
  }
  CHECK(sleeps == 0);
  close(in_p[0]); close(out_p[0]); close(out_p[1]); close(in2[0]); close(out2[0]); close(out2[1]);
  if (failures) { fprintf(stderr, "%d failures\n", failures); return 1; }
  puts("fx_test: all passed");
  return 0;
}
