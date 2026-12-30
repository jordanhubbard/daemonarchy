// SPDX-License-Identifier: BSD-2-Clause
// Port of tests/visual-sdk.py: capabilities, drawing, timelines, input, audio, scenes and the sample host.
#include <unistd.h>

#include <cmath>
#include <condition_variable>
#include <iostream>
#include <mutex>
#include <sstream>

#include "sdk/visual/examples/sample_host.hpp"
#include "system/visual/davisual.hpp"

using namespace davisual;
using Strs = std::vector<std::string>;

static int failures = 0;
#define CHECK(c) do { if (!(c)) { ++failures; std::cerr << "FAIL line " << __LINE__ << ": " #c "\n"; } } while (0)
#define CHECK_EQ(a, b) do { auto x_ = (a); auto y_ = (b); if (!(x_ == y_)) { ++failures; std::cerr << "FAIL line " << __LINE__ << ": " #a " == " #b "\n"; } } while (0)
#define TEST(name) static void name()
#define RUN(name) do { std::cout << "run " #name "\n"; name(); } while (0)

static bool contains(const std::string& s, const std::string& n) { return s.find(n) != std::string::npos; }
static bool ends_with(const std::string& s, const std::string& n) { return s.size() >= n.size() && s.compare(s.size() - n.size(), n.size(), n) == 0; }

TEST(capability_tests) {
  CHECK_EQ(color_depth({{"TERM", "xterm-256color"}, {"COLORTERM", "truecolor"}}, true), "16");
  CHECK_EQ(color_depth({{"TERM", "xterm-256color"}, {"COLORTERM", "truecolor"}}, false), "truecolor");
  CHECK_EQ(color_depth({{"TERM", "xterm-256color"}}, false), "256");
  CHECK_EQ(color_depth({{"TERM", "vt100"}}, false), "8");
  CHECK_EQ(color_depth({{"TERM", "xterm"}, {"NO_COLOR", "1"}}, false), "none");
  CHECK_EQ(color_depth({{"TERM", "xterm"}, {"DAEMONARCHY_COLOR", "256"}}, true), "16");
  CHECK(unicode_ok({{"TERM", "xterm"}, {"LANG", "en_US.UTF-8"}}, false));
  CHECK(!unicode_ok({{"TERM", "xterm"}, {"LANG", "C"}}, false));
  CHECK(!unicode_ok({{"TERM", "cons25"}}, true));
  CHECK(unicode_ok({{"TERM", "xterm"}, {"DAEMONARCHY_GLYPHS", "unicode"}}, false));
  Env x{{"TERM", "xterm"}};
  CHECK(detect_for(x, false, "", 80, 24).plain);
  CHECK_EQ(detect_for(x, false, "", 80, 24).tier(), "plain");
  CHECK(detect_for({{"TERM", "vt100"}}, true, "", 80, 24).plain);
  CHECK(detect_for({{"TERM", "xterm"}, {"DAEMONARCHY_CHARM", "off"}}, true, "", 80, 24).plain);
  auto rich = detect_for({{"TERM", "xterm-256color"}, {"COLORTERM", "truecolor"}, {"LANG", "C.UTF-8"}, {"DAEMONARCHY_REDUCED_MOTION", "1"}}, true, "", 80, 24);
  CHECK(!rich.plain);
  CHECK_EQ(rich.depth, "truecolor"); CHECK_EQ(rich.tier(), "rich"); CHECK(rich.reduced);
  CHECK(detect_for(x, true, "/dev/ttyv0", 80, 24).console);
  Capabilities a; a.width = 30; CHECK(a.small());
  Capabilities b; b.height = 10; CHECK(b.small());
  CHECK(!Capabilities().small());
  CHECK(compatible("2.0")); CHECK(compatible(2, 0)); CHECK(!compatible("1.0")); CHECK(compatible("2.1")); CHECK(!compatible("2.2")); CHECK(!compatible("3.0")); CHECK(!compatible("x"));
}

TEST(drawing_tests) {
  Color red{255, 0, 0};
  CHECK_EQ(Colors("none").sgr(Style(red)), "\033[0m");
  CHECK(contains(Colors("truecolor").sgr(Style(red)), "38;2;255;0;0"));
  CHECK(contains(Colors("256").sgr(Style(red, std::nullopt, true)), "38;5;"));
  CHECK_EQ(Colors("16").sgr(Style(red)), "\033[0;91m");
  CHECK_EQ(Colors("8").sgr(Style(red, Color{0, 0, 0})), "\033[0;31;40m");
  CHECK(gradient(LOGO, 0.0) == LOGO.front());
  CHECK(gradient(LOGO, 1.0) == LOGO.back());

  Canvas c(10, 3);
  c.put(8, 0, "abcdef");
  c.put(-2, 1, "xyz");
  CHECK_EQ(c.plain()[0], "        ab");
  CHECK_EQ(c.plain()[1], "z");
  Canvas d(10, 3);
  d.put(8, 0, "abcdef");
  d.put(-2, 1, "xyz");
  CHECK(d.changes(&c, Colors("none")).empty());
  d.put(0, 2, "q");
  auto out = d.changes(&c, Colors("none"));
  CHECK_EQ(out.size(), size_t(1));
  CHECK(out[0].rfind("\033[3;1H", 0) == 0);

  Canvas e(4, 2);
  e.put(0, 1, "wxyz");
  std::string all;
  for (auto& s : e.changes(nullptr, Colors("none"))) all += s;
  CHECK(!contains(all, "z"));

  Canvas f(12, 5);
  Glyphs ascii(false);
  f.box(0, 0, 6, 3, ascii);
  f.sprite(7, 0, {"ab", " c"}, [](char32_t, int, int) { return Style(RED); });
  f.bar(0, 4, 8, 0.5, ascii);
  CHECK_EQ(f.plain()[0], "+----+ ab");
  CHECK_EQ(f.plain()[1], "|    |  c");
  CHECK_EQ(f.plain()[4], "####....");

  std::ostringstream o;
  Screen screen(o, Colors("none"));
  screen.enter();
  screen.present(screen.canvas(20, 5));
  CHECK(contains(o.str(), "\033[2J"));
  o.str("");
  screen.present(screen.canvas(20, 5));
  CHECK_EQ(o.str(), "");
  screen.present(screen.canvas(30, 6));
  CHECK(contains(o.str(), "\033[2J"));
  screen.leave();
  CHECK(contains(o.str(), "\033[?25h"));

  Rect r(0, 0, 80, 24);
  auto lr = r.split_h(20);
  CHECK(lr.first.w == 20 && lr.second.x == 20 && lr.second.w == 60);
  auto tb = r.split_v(3);
  CHECK(tb.first.h == 3 && tb.second.y == 3 && tb.second.h == 21);
  CHECK(r.centered(10, 4) == Rect(35, 10, 10, 4));
  CHECK(r.inset(2) == Rect(2, 2, 76, 20));
}

TEST(motion_tests) {
  Tween t(0, 10, 2.0, "ease_in");
  CHECK(t.value() == 0);
  t.advance(1.0);
  CHECK(std::fabs(t.value() - 2.5) < 1e-9);
  t.advance(5.0);
  CHECK(t.done());
  CHECK(t.value() == 10);

  Strs hits;
  Timeline tl;
  tl.at(0.5, [&] { hits.push_back("a"); }).at(0.2, [] { throw std::runtime_error("x"); }).every(0.3, [&] { hits.push_back("t"); });
  tl.advance(0.25); tl.advance(0.35); tl.advance(0.4);
  CHECK_EQ(std::count(hits.begin(), hits.end(), "a"), 1);
  CHECK(std::count(hits.begin(), hits.end(), "t") >= 2);

  ManualClock mc;
  mc.sleep(0.5); mc.sleep(-1);
  CHECK(mc.now() == 0.5);

  auto cells = [](unsigned seed) {
    Fireworks f(40, 20, seed);
    for (int i = 0; i < 30; ++i) f.step(1.0 / 15);
    std::vector<std::tuple<int, int, std::string>> v;
    for (auto& c : f.cells()) v.emplace_back(c.x, c.y, c.ch);
    std::sort(v.begin(), v.end());
    return v;
  };
  CHECK(cells(7) == cells(7));
  CHECK(!(cells(7) == cells(8)));
  Particles p(10, 10);
  p.emit(5, 5, 8, {6, 14}, {0.1, 0.1});
  p.step(1.0);
  CHECK(p.cells().empty());
  CHECK_EQ(typed("hello", 0.0), "h");
  CHECK_EQ(typed("hello", 10.0), "hello");
}

TEST(input_tests) {
  auto k = decode_keys("\x1b[A \r\x1bOC");
  CHECK((k.first == Strs{"up", " ", "enter", "right"}));
  k = decode_keys("\x1b");
  CHECK(k.first.empty() && k.second == "\x1b");
  k = decode_keys("\x1b", true);
  CHECK((k.first == Strs{"esc"}));
  k = decode_keys("\x1b[99;1~x");
  CHECK((k.first == Strs{"x"}));

  KeyMap km;
  CHECK((km.actions({"left", "a", " ", "p", "q", "z"}) == Strs{"left", "left", "fire", "pause", "quit"}));
  for (auto& kv : km.mapping) CHECK(std::find(ACTIONS.begin(), ACTIONS.end(), kv.second) != ACTIONS.end());
  CHECK((KeyMap({{"x", "fire"}}).actions({"x", "a"}) == Strs{"fire"}));

  ListSource src({{"left"}, {"fire"}});
  CHECK((src.poll() == Strs{"left"}));
  CHECK((src.poll() == Strs{"fire"}));
  CHECK(src.poll().empty());
  CHECK(src.eof);
  int fds[2];
  CHECK(pipe(fds) == 0);
  CHECK(write(fds[1], "\x1b[Dq", 4) == 4);
  FdSource fd(fds[0]);
  CHECK((fd.poll(0.5) == Strs{"left", "quit"}));
  close(fds[1]);
  fd.poll(0.1); fd.poll(0.1);
  CHECK(fd.eof);
  close(fds[0]);
}

class Bad : public Audio {
 protected:
  bool play(const std::string&) override { throw std::runtime_error("device gone"); }
};

TEST(audio_tests) {
  RecordingAudio rec;
  CHECK(rec.cue("laser"));
  CHECK(!rec.cue("not-a-cue"));
  rec.muted = true;
  CHECK(!rec.cue("hit"));
  CHECK((rec.heard == Strs{"laser"}));
  CHECK(!NullAudio().cue("laser"));
  CHECK(!Bad().cue("blip"));
  RecordingAudio t;
  CHECK(t.blip(440, 100, "sq", 0.3));
  CHECK(!t.blip(NAN, 100));
  CHECK(!t.blip(440, 100, "saw"));

  std::mutex mu;
  std::condition_variable cv;
  bool gate = false;
  Strs played;
  ThreadedAudio a([&](const std::string& n) {
    std::unique_lock<std::mutex> l(mu);
    cv.wait_for(l, std::chrono::seconds(2), [&] { return gate; });
    played.push_back(n);
  }, 2);
  bool dropped_one = false;
  for (int i = 0; i < 10; ++i) if (!a.cue("blip")) dropped_one = true;
  CHECK(dropped_one);
  CHECK(a.dropped() > 0);
  { std::lock_guard<std::mutex> l(mu); gate = true; }
  cv.notify_all();
  a.close();
}

class Counter : public Scene {
 public:
  Counter() { title = "counter"; }
  int n = 0;
  Strs seen;
  void start(Context&) override { n = 0; seen.clear(); }
  void update(double, Context& ctx, const Strs& actions) override {
    ++n;
    seen.insert(seen.end(), actions.begin(), actions.end());
    if (std::find(actions.begin(), actions.end(), "fire") != actions.end()) ctx.audio->cue("laser");
    if (n >= 5) { done = true; result = "five"; }
  }
  void draw(Canvas& canvas, Context&) override { canvas.put(0, 0, "n=" + std::to_string(n)); }
  Strs plain_lines(Context&) override { return {"plain counter"}; }
};

struct Run { RunResult result; std::string text; };
static Run run_one(Scene& s, std::vector<Strs> script, Capabilities caps = [] { Capabilities c; c.width = 60; c.height = 20; return c; }(),
                   RunOptions o = RunOptions()) {
  std::ostringstream out;
  if (!o.clock) o.clock = std::make_shared<ManualClock>();
  ListSource src(std::move(script));
  auto r = run_scene(s, caps, out, src, o);
  return {r, out.str()};
}

TEST(scene_tests) {
  { Counter s; auto r = run_one(s, {{}, {}, {}, {}, {}, {}});
    CHECK_EQ(r.result.reason, "done"); CHECK_EQ(r.result.result, "five"); CHECK(contains(r.text, "n=1"));
    CHECK(ends_with(r.text, "\033[0m\033[?25h\033[2J\033[H")); }
  { Counter s; Capabilities c; c.plain = true; c.depth = "none"; auto r = run_one(s, {}, c);
    CHECK_EQ(r.result.reason, "plain"); CHECK_EQ(r.text, "plain counter\n"); }
  { Counter s; auto r = run_one(s, {{}, {"pause"}, {}, {}, {"pause"}, {}, {"quit"}});
    CHECK_EQ(r.result.reason, "quit"); CHECK_EQ(s.n, 3); }
  { Counter s; auto rec = std::make_shared<RecordingAudio>(); RunOptions o; o.audio = rec;
    run_one(s, {{"left", "fire"}, {"mute"}, {"fire"}}, Capabilities{"16", true, false, false, false, 60, 20, true}, o);
    CHECK((s.seen == Strs{"left", "fire", "fire"})); CHECK((rec->heard == Strs{"laser"})); }
  { Counter s; int calls = 0; RunOptions o; o.preempt = [&] { return ++calls > 1; };
    auto r = run_one(s, std::vector<Strs>(50), Capabilities{"16", true, false, false, false, 60, 20, true}, o);
    CHECK_EQ(r.result.reason, "preempted"); CHECK(s.n < 5); }
  { Counter s; int i = 0; RunOptions o;
    const std::pair<int, int> sizes[] = {{60, 20}, {60, 20}, {20, 8}, {20, 8}, {60, 20}, {60, 20}, {60, 20}, {60, 20}};
    o.size = [&] { return sizes[(i++) % 8]; };
    auto r = run_one(s, std::vector<Strs>(20), Capabilities{"16", true, false, false, false, 60, 20, true}, o);
    CHECK(contains(r.text, "Terminal too small")); CHECK_EQ(r.result.reason, "done"); }
  { Counter s; RunOptions o; o.suspended = [] { return true; }; o.max_frames = 0;
    run_one(s, std::vector<Strs>(6), Capabilities{"16", true, false, false, false, 60, 20, true}, o); CHECK_EQ(s.n, 0); }
  { // a long stall is clamped
    struct Jumpy : ManualClock { double now() override { time += 30.0; return time; } };
    struct Probe : Scene { std::vector<double> steps;
      void update(double dt, Context&, const Strs&) override { steps.push_back(dt); done = steps.size() >= 2; } } probe;
    RunOptions o; o.clock = std::make_shared<Jumpy>();
    Capabilities c; c.depth = "none"; c.width = 60; c.height = 20;
    std::ostringstream out; ListSource src(std::vector<Strs>(5)); run_scene(probe, c, out, src, o);
    for (double dt : probe.steps) CHECK(dt <= MAX_STEP); }
}

TEST(ansi_tests) {
  CHECK_EQ(ansi::clear(), "\033[H\033[2J");
  CHECK_EQ(ansi::move(0, 0), "\033[1;1H");
  CHECK_EQ(ansi::move(9, 4), "\033[5;10H");
  CHECK_EQ(ansi::cursor(true), "\033[?25h"); CHECK_EQ(ansi::cursor(false), "\033[?25l");
  CHECK_EQ(ansi::restore(), "\033[0m\033[H\033[2J\033[?25h");
  CHECK_EQ(ansi::title("log"), "\033]2;log\033\\");
  CHECK_EQ(ansi::title("a\x1b]0;evil\x07" "b"), "\033]2;a]0;evilb\033\\");
  CHECK(ansi::title(std::string(500, 'x')).size() <= 90);
}

TEST(overlay_and_inline_tests) {
  { std::ostringstream o;
    Screen screen(o, Colors("none"), {10, 5}, false, std::make_pair(6, 2));
    screen.enter();
    Canvas c = screen.canvas(200, 50);
    CHECK(c.width == 6 && c.height == 2);
    c.put(0, 0, "ab"); c.put(5, 1, "z");
    screen.present(c);
    CHECK(!contains(o.str(), "2J")); CHECK(contains(o.str(), "\033[6;11H")); CHECK(contains(o.str(), "z"));
    screen.leave();
    CHECK(!contains(o.str(), "2J")); CHECK(!contains(o.str(), "?25")); }
  { std::ostringstream o;
    Screen screen(o, Colors("none"), {0, 0}, true, std::nullopt, true);
    screen.enter();
    CHECK(o.str().rfind("\033[?1049h", 0) == 0);
    screen.leave();
    CHECK(ends_with(o.str(), "\033[?25h\033[?1049l")); CHECK(!contains(o.str(), "\033[2J\033[H")); }
  { Counter s; std::ostringstream out; Capabilities c; c.depth = "none"; c.width = 60; c.height = 20;
    Screen screen(out, Colors("none"), {0, 3}, false, std::make_pair(12, 1));
    NoInput none; RunOptions o; o.clock = std::make_shared<ManualClock>(); o.screen = &screen; o.max_frames = 3;
    auto r = run_scene(s, c, out, none, o);
    CHECK_EQ(r.reason, "done"); CHECK(!contains(out.str(), "2J"));
    Counter s2; std::ostringstream out2; RunOptions o2; o2.clock = std::make_shared<ManualClock>(); o2.keep = true;
    NoInput none2; run_scene(s2, c, out2, none2, o2);
    std::string t = out2.str();
    std::string after = t.substr(t.find("\033[?25l"));
    after = after.substr(after.find("\033[2J") + 4);
    CHECK(!contains(after, "\033[2J\033[H")); }
  { NoInput n; CHECK(n.poll().empty()); CHECK(!n.eof); }

  auto lines = [](bool plain, bool reduced, bool uni) {
    Capabilities c; c.depth = "256"; c.plain = plain; c.reduced = reduced; c.unicode = uni; return c; };
  for (int mode = 0; mode < 2; ++mode) {
    Capabilities c = lines(mode == 0, mode == 1, true);
    Colors colors(c.depth); ManualClock clock; std::string out;
    auto w = [&](const std::string& s) { out += s; };
    inline_fx::type_line(c, colors, w, clock, "Title", 2);
    inline_fx::result_line(c, colors, w, clock, true, "DNS", 2);
    inline_fx::result_line(c, colors, w, clock, false, "Clock");
    inline_fx::pulse_line(c, colors, w, clock, "Careful");
    CHECK_EQ(out, "  Title\n  √ DNS\n× Clock\n ▲ Careful ▲ \n");
    CHECK(clock.now() == 0.0); CHECK(!contains(out, "\033"));
  }
  { Capabilities c = lines(true, false, false); Colors colors(c.depth); ManualClock clock; std::string out;
    inline_fx::result_line(c, colors, [&](const std::string& s) { out += s; }, clock, true, "DNS");
    CHECK_EQ(out, "ok DNS\n"); }
  { Capabilities c = lines(false, false, true); Colors colors(c.depth); ManualClock clock; std::string out;
    auto w = [&](const std::string& s) { out += s; };
    inline_fx::type_line(c, colors, w, clock, "Select install disk");
    inline_fx::result_line(c, colors, w, clock, true, "DNS");
    inline_fx::pulse_line(c, colors, w, clock, "All data will be destroyed");
    CHECK(ends_with(out, "\033[0m\n")); CHECK(clock.now() < 1.6); CHECK(clock.now() > 0.5);
    CHECK_EQ(std::count(out.begin(), out.end(), '\n'), 3); }
}

TEST(sample_host_tests) {
  Capabilities c; c.depth = "256"; c.width = 70; c.height = 22;
  sample::Hello hello;
  std::ostringstream out;
  ListSource src({{"right"}, {"fire"}, {}, {}, {"quit"}});
  RunOptions o; o.audio = std::make_shared<RecordingAudio>(); o.clock = std::make_shared<ManualClock>();
  CHECK_EQ(run_scene(hello, c, out, src, o).reason, "quit");
  Canvas frame(70, 22);
  Capabilities calm = c; calm.reduced = true;  // no fireworks over the title: the burst positions are seeded, not fixed
  Context ctx(&calm);
  hello.draw(frame, ctx);
  std::string all;
  for (auto& l : frame.plain()) all += l + "\n";
  CHECK(contains(all, "Daemonarchy visual SDK"));
  Capabilities p; p.plain = true; p.depth = "none";
  sample::Hello h2; std::ostringstream plain; ListSource none({});
  run_scene(h2, p, plain, none);
  CHECK(contains(plain.str(), "Run this in a color terminal"));
}

int main() {
  RUN(capability_tests); RUN(drawing_tests); RUN(motion_tests); RUN(input_tests); RUN(audio_tests);
  RUN(scene_tests); RUN(ansi_tests); RUN(overlay_and_inline_tests); RUN(sample_host_tests);
  std::cout << (failures ? "FAILED\n" : "davisual_test: all passed\n");
  return failures ? 1 : 0;
}
