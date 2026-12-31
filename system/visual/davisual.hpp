// SPDX-License-Identifier: BSD-2-Clause
// Daemonarchy visual SDK, C++17. Terminal graphics, effects, input actions and audio cues.
//
// Port of the former Python package daemonarchy_visual (docs/visual-sdk.md). The SDK keeps no installation state and
// performs no privileged operation: a host passes in observations and decides what an action means. Text is UTF-8;
// a canvas cell holds one Unicode code point. Versioning: API_VERSION is {major, minor}; a minor release only adds names.
#pragma once

#include <atomic>
#include <cstdint>
#include <functional>
#include <iosfwd>
#include <map>
#include <memory>
#include <mutex>
#include <condition_variable>
#include <deque>
#include <optional>
#include <random>
#include <string>
#include <thread>
#include <tuple>
#include <utility>
#include <vector>

namespace davisual {

constexpr int API_MAJOR = 2;  // 2.0: extension entries are Lua only (Python entries were removed)
constexpr int API_MINOR = 1;  // 2.1: the pixel layer (gfx.hpp)
// True if this SDK can serve code written for API "major.minor".
bool compatible(const std::string& requested);
bool compatible(int major, int minor);

// ---- UTF-8 -----------------------------------------------------------------------------------------------------
std::u32string utf32(const std::string& utf8);  // invalid bytes become U+FFFD
std::string utf8(const std::u32string& text);
std::string utf8(char32_t c);

// ---- palette ---------------------------------------------------------------------------------------------------
struct Color {
  int r = 0, g = 0, b = 0;
  bool operator==(const Color& o) const { return r == o.r && g == o.g && b == o.b; }
  bool operator!=(const Color& o) const { return !(*this == o); }
};
// A style is (foreground, background, bold); a missing color is the terminal's own.
struct Style {
  std::optional<Color> fg, bg;
  bool bold = false;
  Style() = default;
  Style(std::optional<Color> f, std::optional<Color> b = std::nullopt, bool bd = false) : fg(f), bg(b), bold(bd) {}
  bool operator==(const Style& o) const { return fg == o.fg && bg == o.bg && bold == o.bold; }
  bool operator!=(const Style& o) const { return !(*this == o); }
};

extern const std::vector<Color> VT16, WINAMP, SCOPE, LOGO, SPARKS;
extern const Color WHITE, GRAY, DIM, CYAN, GREEN, RED, YELLOW, PURPLE, MAGENTA, ORANGE;

class Colors {
 public:
  explicit Colors(std::string depth) : depth_(std::move(depth)) {}
  const std::string& depth() const { return depth_; }
  static int nearest(Color rgb, const std::vector<Color>& palette);
  static int xterm256(Color rgb);
  std::string sgr(const Style& style = Style()) const;

 private:
  std::string depth_;
};
Color mix(Color a, Color b, double t);
Color gradient(const std::vector<Color>& stops, double t);

// ---- glyphs ----------------------------------------------------------------------------------------------------
struct Glyphs {
  explicit Glyphs(bool unicode);
  bool unicode;
  std::vector<std::string> levels;  // nine intensity glyphs
  std::string h, v, full, empty, cap, dot;
  std::vector<std::string> corners;  // tl tr bl br
  std::map<std::string, std::string> icons;  // done active pending skipped failed
};

// ---- capabilities ----------------------------------------------------------------------------------------------
using Env = std::map<std::string, std::string>;
Env environment();  // the process environment
std::string color_depth(const Env& env, bool console);  // none, 8, 16, 256 or truecolor
bool unicode_ok(const Env& env, bool console);
bool reduced_motion(const Env& env);

struct Capabilities {
  std::string depth = "16";
  bool unicode = true, reduced = false, plain = false, console = false;
  int width = 80, height = 24;
  bool audio = true;
  bool small() const { return width < 40 || height < 16; }
  std::string tier() const { return plain ? "plain" : (depth == "none" || depth == "8" || depth == "16") ? "basic" : "rich"; }
};
// Negotiate for a terminal described explicitly (tests, recordings) or for a file descriptor.
Capabilities detect_for(const Env& env, bool tty, const std::string& ttyname, int width, int height);
Capabilities detect(const Env& env, int fd);
Capabilities detect(int fd = 1);
std::pair<int, int> terminal_size(int fd);

// ---- canvas and screen -----------------------------------------------------------------------------------------
struct Rect {
  int x, y, w, h;
  Rect(int x_, int y_, int w_, int h_) : x(x_), y(y_), w(w_ < 0 ? 0 : w_), h(h_ < 0 ? 0 : h_) {}
  Rect inset(int dx, int dy) const { return Rect(x + dx, y + dy, w - 2 * dx, h - 2 * dy); }
  Rect inset(int d) const { return inset(d, d); }
  std::pair<Rect, Rect> split_h(int left) const;
  std::pair<Rect, Rect> split_v(int top) const;
  Rect centered(int cw, int ch) const;
  bool contains(int px, int py) const { return x <= px && px < x + w && y <= py && py < y + h; }
  bool operator==(const Rect& o) const { return x == o.x && y == o.y && w == o.w && h == o.h; }
};
int center_x(int width, int text_width);

class Canvas {
 public:
  Canvas(int width, int height);
  int width, height;
  std::vector<std::u32string> chars;
  std::vector<std::vector<Style>> styles;
  // Out-of-range drawing is clipped. `width` limits the cells written (-1: to the right edge).
  void put(int x, int y, const std::string& text, const Style& style = Style(), int width = -1);
  void put(int x, int y, const std::u32string& text, const Style& style = Style(), int width = -1);
  void fill(int x, int y, int w, int h, const std::string& ch = " ", const Style& style = Style());
  void hline(int x, int y, int length, const std::string& ch = "-", const Style& style = Style());
  void vline(int x, int y, int length, const std::string& ch = "|", const Style& style = Style());
  void box(int x, int y, int w, int h, const Glyphs& glyphs, const Style& style = Style());
  // Rows of text; a space is transparent unless `transparent` says otherwise. `style_of` may vary the style per cell.
  void sprite(int x, int y, const std::vector<std::string>& rows, const Style& style = Style(), char32_t transparent = U' ');
  void sprite(int x, int y, const std::vector<std::string>& rows,
              const std::function<Style(char32_t, int, int)>& style_of, char32_t transparent = U' ');
  void bar(int x, int y, int width, double fraction, const Glyphs& glyphs, const Style& style = Style(),
           const std::optional<Style>& empty_style = std::nullopt);
  static std::string serialize(const std::u32string& chars, const std::vector<Style>& styles, const Colors& colors);
  std::vector<std::string> rows(const Colors& colors) const;
  // Terminal output turning `previous` (may be null) into this frame. `origin` is this canvas's top-left on the
  // terminal; `full` says it fills the terminal, and only then is the bottom-right cell skipped.
  std::vector<std::string> changes(const Canvas* previous, const Colors& colors, std::pair<int, int> origin = {0, 0},
                                   bool full = true) const;
  std::vector<std::string> plain() const;  // rows without trailing whitespace, UTF-8
};

// Owns a terminal region: sizes the canvas, diffs frames and restores the terminal on leave.
class Screen {
 public:
  Screen(std::ostream& out, Colors colors, std::pair<int, int> origin = {0, 0}, bool full = true,
         std::optional<std::pair<int, int>> size = std::nullopt, bool alt = false);
  Canvas canvas(int width, int height) const;
  void enter();
  void leave(bool clear = true);
  void present(const Canvas& canvas);
  bool full() const { return full_; }

 private:
  void write(const std::string& text);
  std::ostream& out_;
  Colors colors_;
  std::pair<int, int> origin_;
  bool full_;
  std::optional<std::pair<int, int>> fixed_;
  bool alt_;
  std::unique_ptr<Canvas> previous_;
  std::optional<std::pair<int, int>> size_;
  bool entered_ = false;
};

namespace ansi {
extern const char* const RESET;
std::string clear();
std::string move(int x, int y);
std::string cursor(bool visible);
std::string title(const std::string& text);  // non-printable characters removed, at most 80
std::string restore();
}  // namespace ansi

// ---- motion ----------------------------------------------------------------------------------------------------
class Clock {
 public:
  virtual ~Clock() = default;
  virtual double now() = 0;
  virtual void sleep(double seconds) = 0;
};
class MonotonicClock : public Clock {
 public:
  double now() override;
  void sleep(double seconds) override;
};
// A clock tests and recordings advance by hand; sleeping advances it.
class ManualClock : public Clock {
 public:
  explicit ManualClock(double start = 0.0) : time(start) {}
  double now() override { return time; }
  void sleep(double seconds) override { time += seconds > 0 ? seconds : 0; }
  double time;
};

double linear(double t);
double ease_in(double t);
double ease_out(double t);
double ease_in_out(double t);

class Tween {
 public:
  Tween(double start, double end, double duration, const std::string& ease = "linear");
  Tween(double start, double end, double duration, std::function<double(double)> ease);
  double advance(double dt);
  double value() const;
  bool done() const { return age_ >= duration_; }

 private:
  double start_, end_, duration_, age_ = 0.0;
  std::function<double(double)> ease_;
};

// Callbacks at times, advanced by advance(dt). A timeline never sleeps and never throws into its host: a callback
// that throws is dropped.
class Timeline {
 public:
  Timeline& at(double when, std::function<void()> fn);
  Timeline& every(double period, std::function<void()> fn, double start = 0.0);
  double advance(double dt);
  bool done() const { return events_.empty(); }
  double age() const { return age_; }

 private:
  struct Event { double when; std::function<void()> fn; double period; bool repeat; };
  double age_ = 0.0;
  std::vector<std::shared_ptr<Event>> events_;
};

// ---- effects ---------------------------------------------------------------------------------------------------
struct Particle { double x, y, vx, vy, life; Color color; };
struct ParticleCell { int x, y; std::string ch; Color color; };
class Particles {
 public:
  Particles(int width, int height, unsigned seed = 1993, double gravity = 6.0);
  virtual ~Particles() = default;
  void emit(double x, double y, int count, std::pair<double, double> speed = {6, 14}, std::pair<double, double> life = {0.9, 1.6},
            std::optional<Color> color = std::nullopt, double flatten = 0.5);
  void step(double dt);
  std::vector<ParticleCell> cells(bool unicode = true) const;  // each live particle fades through four stages
  std::vector<Particle> particles;

 protected:
  double uniform(double a, double b);
  int width_, height_;
  std::mt19937 random_;
  double gravity_;
};
class Fireworks : public Particles {
 public:
  Fireworks(int width, int height, unsigned seed = 1993) : Particles(width, height, seed) {}
  void burst();
  void step(double dt, bool spawning = true);

 private:
  double next_burst_ = 0.0, age_ = 0.0;
};
std::string typed(const std::string& text, double age, double per_char = 0.018, double limit = 0.3);
void gradient_text(Canvas& canvas, int x, int y, const std::string& text, const std::vector<Color>& stops, double shift = 0.0,
                   bool bold = true);
double pulse(double age, double period = 1.0);

// ---- input -----------------------------------------------------------------------------------------------------
extern const std::vector<std::string> ACTIONS;
// Split terminal input into keys; the second member of the pair is what was not consumed.
std::pair<std::vector<std::string>, std::string> decode_keys(std::string buffer, bool final_ = false);

class KeyMap {
 public:
  KeyMap();  // the default suits games: arrows or WASD, space to fire, p pause, q or Esc to quit
  explicit KeyMap(std::map<std::string, std::string> mapping) : mapping(std::move(mapping)) {}
  std::vector<std::string> actions(const std::vector<std::string>& keys) const;
  std::map<std::string, std::string> mapping;
};

// A source of actions. poll() never blocks longer than `timeout` seconds; eof says input has ended.
class Source {
 public:
  virtual ~Source() = default;
  virtual std::vector<std::string> poll(double timeout = 0.0) = 0;
  bool eof = false;
};
class FdSource : public Source {
 public:
  explicit FdSource(int fd, KeyMap keymap = KeyMap()) : fd_(fd), keymap_(std::move(keymap)) {}
  std::vector<std::string> poll(double timeout = 0.0) override;

 private:
  int fd_;
  KeyMap keymap_;
  std::string buffer_;
};
// Scripted actions for tests and recordings: one list of actions per poll.
class ListSource : public Source {
 public:
  explicit ListSource(std::vector<std::vector<std::string>> script) : script_(script.begin(), script.end()) {}
  std::vector<std::string> poll(double timeout = 0.0) override;

 private:
  std::deque<std::vector<std::string>> script_;
};
// No input and never ends: for animations whose host reads the keyboard itself.
class NoInput : public Source {
 public:
  std::vector<std::string> poll(double = 0.0) override { return {}; }
};
// cbreak mode for the life of the object; a no-op without a tty.
class Raw {
 public:
  explicit Raw(int fd);
  ~Raw();
  Raw(const Raw&) = delete;
  Raw& operator=(const Raw&) = delete;

 private:
  int fd_;
  bool active_ = false;
  struct Saved;
  std::unique_ptr<Saved> saved_;
};

// ---- audio -----------------------------------------------------------------------------------------------------
extern const std::vector<std::string> CUES;
// A request a host may honour, mute or ignore. Never blocks, never throws, never required.
class Audio {
 public:
  virtual ~Audio() = default;
  bool muted = false;
  bool cue(const std::string& name);  // unknown names are ignored
  // A synthesized tone (API 1.5): refused for an unknown wave or a non-finite or out-of-range value.
  bool blip(double freq, double ms, const std::string& wave = "sq", double volume = 0.3);
  virtual void close() {}

 protected:
  virtual bool play(const std::string& /*name*/) { return false; }
  virtual bool tone(double /*freq*/, double /*ms*/, const std::string& /*wave*/, double /*volume*/) { return false; }
};
class NullAudio : public Audio {};
// Remembers the cues requested (and tones, as "blip").
class RecordingAudio : public Audio {
 public:
  std::vector<std::string> heard;
  std::vector<std::tuple<double, double, std::string, double>> tones;

 protected:
  bool play(const std::string& name) override { heard.push_back(name); return true; }
  bool tone(double f, double ms, const std::string& w, double v) override { tones.emplace_back(f, ms, w, v); heard.push_back("blip"); return true; }
};
// Wraps a blocking backend so a cue never waits on it: a bounded queue and one worker thread; when full a cue is dropped.
class ThreadedAudio : public Audio {
 public:
  using PlayFn = std::function<void(const std::string&)>;
  using ToneFn = std::function<void(double, double, const std::string&, double)>;
  explicit ThreadedAudio(PlayFn play, size_t limit = 8, ToneFn tone = nullptr);
  ~ThreadedAudio() override;
  void close() override;
  std::atomic_int dropped_{0};
  int dropped() const { return dropped_.load(); }

 protected:
  bool play(const std::string& name) override;
  bool tone(double f, double ms, const std::string& w, double v) override;

 private:
  struct Item { int kind; std::string name; double f, ms, v; std::string wave; };
  bool push(Item item);
  void run();
  PlayFn play_;
  ToneFn tone_;
  size_t limit_;
  std::mutex mu_;
  std::condition_variable cv_;
  std::deque<Item> queue_;
  bool closing_ = false;
  std::thread worker_;
};

// ---- inline flourishes -----------------------------------------------------------------------------------------
namespace inline_fx {
using Write = std::function<void(const std::string&)>;
// Line-oriented effects printed between a host's own prompts; plain terminals and reduced motion get the final text.
void type_line(const Capabilities& caps, const Colors& colors, const Write& write, Clock& clock, const std::string& text,
               int left = 0, const std::vector<Color>* stops = nullptr, double per_char = 0.018, double limit = 0.3);
void result_line(const Capabilities& caps, const Colors& colors, const Write& write, Clock& clock, bool ok, const std::string& text,
                 int left = 0);
void pulse_line(const Capabilities& caps, const Colors& colors, const Write& write, Clock& clock, const std::string& text,
                int left = 0);
}  // namespace inline_fx

// ---- scenes ----------------------------------------------------------------------------------------------------
// What a scene may see: capabilities, colors, glyphs, audio and the clock. No host state.
struct Context {
  Context(Capabilities* caps, std::shared_ptr<Audio> audio = nullptr, std::shared_ptr<Clock> clock = nullptr);
  Capabilities* caps;
  Colors colors;
  Glyphs glyphs;
  std::shared_ptr<Audio> audio;
  std::shared_ptr<Clock> clock;
  bool reduced() const { return caps->reduced; }
  int width() const { return caps->width; }
  int height() const { return caps->height; }
};

class Scene {
 public:
  virtual ~Scene() = default;
  std::string title;
  bool done = false;
  std::string result;  // free text; empty when none
  std::string failure;  // set when the scene failed (a plugin error); the scene is then done
  std::optional<std::pair<int, int>> min_size;  // columns, rows the scene needs
  virtual void start(Context&) {}
  virtual void update(double dt, Context& ctx, const std::vector<std::string>& actions) { (void)dt; (void)ctx; (void)actions; }
  virtual void draw(Canvas&, Context&) {}
  virtual std::vector<std::string> plain_lines(Context&) { return title.empty() ? std::vector<std::string>{} : std::vector<std::string>{title}; }
};

struct RunResult {
  std::string reason;  // done, quit, preempted, eof, plain
  std::string result;
  std::string failure;  // why a plugin scene failed, else empty
  int frames = 0;
};
constexpr double MAX_STEP = 0.1;  // a long stall never becomes one huge simulation step

struct RunOptions {
  std::shared_ptr<Audio> audio;
  std::shared_ptr<Clock> clock;
  int fps = 15;
  std::function<bool()> preempt;                         // true: stop at once
  std::function<std::pair<int, int>()> size;             // consulted every frame so a resize reflows
  std::function<bool()> suspended;                       // true while the scene is not visible
  std::optional<int> max_frames;
  bool keep = false;                                     // leave the last frame on screen
  Screen* screen = nullptr;                              // an overlay Screen animates part of a host's screen
};
// Run `scene` until it is done, the user quits, the host preempts it, or input ends. Plain terminals get
// plain_lines once.
RunResult run_scene(Scene& scene, Capabilities& caps, std::ostream& out, Source& source, const RunOptions& options = RunOptions());

// ---- arcade helpers --------------------------------------------------------------------------------------------
// Turns variable frame times into whole simulation steps of 1/rate seconds.
class FixedStep {
 public:
  explicit FixedStep(int rate = 30, int limit = 5) : step_(1.0 / rate), limit_(limit) {}
  int steps(double dt);

 private:
  double step_;
  int limit_;
  double carry_ = 0.0;
};
Rect playfield(const Canvas& canvas, int width, int height);
void frame(Canvas& canvas, const Rect& rect, const Context& ctx, const Style& style = Style(DIM));
void hud(Canvas& canvas, const Context& ctx, const std::string& title, int score, int lives = -1, int level = -1);
void footer(Canvas& canvas, const std::string& text);
void banner(Canvas& canvas, const std::string& text, const std::string& sub = "", bool good = true);

}  // namespace davisual
