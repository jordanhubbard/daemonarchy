// daemonarchy-tui: Daemonarchy's own terminal screens, for the installer, the network setup and the live session. One screen at a time, drawn with
// plain ANSI/vt100 (the vt(4) console and a serial line alike): the Daemonarchy logo, the step the person is on, the question, and a menu, a text field, a
// password field, Yes/No buttons or a message to acknowledge. No curses, no library of another project: the same rows come out on a serial console as on the
// framebuffer, and a test can feed the keys through a pipe and read what was drawn.
//
// Keys: Enter accepts, Up/Down (or k/j, Tab) move in a menu, Left or Esc go back where Back is offered (set_back), Esc elsewhere leaves, Backspace and
// Ctrl-U edit. In a text field the first printable key replaces the suggested value; Enter takes whatever is shown. Ctrl-C is the terminal's: it
// raises SIGINT (the session program decides what that means); with no terminal (a pipe), it ends the screen as Cancelled.
#pragma once
#include <csignal>
#include <functional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "fx.h"

namespace dtui {

struct Cancelled : std::runtime_error {
  explicit Cancelled(const std::string &w = "cancelled") : std::runtime_error(w) {}
};
// Back was asked for (Left or Esc where set_back(true)). A Cancelled, so a caller that does not navigate ends as it would on Esc.
struct Back : Cancelled {
  Back() : Cancelled("back") {}
};

using Items = std::vector<std::pair<std::string, std::string>>;   // key, text

struct Options {
  std::string logo_path = "/usr/local/share/daemonarchy-installer/logo.txt";   // the block-letter logo (release/live/logo.txt)
  int rows = 0, cols = 0;      // 0: ask the terminal, then LINES/COLUMNS, then 24 x 80
  bool color = true;           // false for TERM=dumb or NO_COLOR (the caller's decision; see Options::from_environment)
  // Animated logo and transitions between screens (fx.h): on a terminal that can show them (DAEMONARCHY_FX=off turns them off, =on forces them).
  // `sleep` paces the frames (null: really sleeps); tests pass their own.
  bool effects = true;
  std::function<void(double)> sleep;
  static Options from_environment();
};

// The text of a screen, word-wrapped to `width` columns (a blank line stays blank; words longer than the width are cut). Exposed for tests.
std::vector<std::string> wrap(const std::string &text, int width);

class Terminal {
 public:
  // in_fd reads the keys, out_fd gets the screens; when in_fd is a terminal it is put in cbreak mode for the length of each question only.
  Terminal(int in_fd, int out_fd, Options options = {});
  ~Terminal();
  Terminal(const Terminal &) = delete;
  Terminal &operator=(const Terminal &) = delete;

  // The line under the logo, e.g. "Step 3 of 9: Account"; shown on every screen until changed.
  void set_title(const std::string &title) { title_ = title; }
  void set_back(bool on) { back_ = on; }
  // A flag the caller's SIGINT handler sets (installed without SA_RESTART): a screen waiting for a key then ends as Cancelled instead of waiting on.
  void set_interrupt_flag(volatile std::sig_atomic_t *flag) { intr_ = flag; }

  // The welcome screen: the big logo, the tagline and "Press Enter to begin". Returns after Enter.
  void welcome(const std::string &tagline, const std::string &hint = "Press Enter to begin");
  // Read and acknowledge a message ([ OK ]); a long one scrolls with Up/Down.
  void notice(const std::string &text);
  // A message while work goes on: drawn, nothing is waited for.
  void status(const std::string &text);
  std::string input(const std::string &prompt, const std::string &def = "");
  std::string password(const std::string &prompt);
  bool yesno(const std::string &prompt, bool def);
  // Returns the key of the chosen item; `def` is the key preselected ("" for the first).
  std::string menu(const std::string &prompt, const Items &items, const std::string &def = "");

  int rows() const { return rows_; }
  int cols() const { return cols_; }

 private:
  struct Frame;
  Frame begin(const std::string &prompt, int reserve, bool big_logo = false);
  int key();                      // one key, see the constants in tui.cc; throws Cancelled at the end of input
  std::string read_line_field(const std::string &prompt, const std::string &def, bool secret);
  void raw_on();
  void raw_off();
  void put(const std::string &s);
  void write_all(const std::string &s);   // straight to the terminal

  int in_, out_, rows_, cols_;
  fx::Caps fx_;
  std::string screen_;            // what the terminal shows now (the bytes since the last clear), the "before" of the next transition
  Options opt_;
  std::string title_;
  bool back_ = false;
  volatile std::sig_atomic_t *intr_ = nullptr;
  bool tty_ = false, raw_ = false;
  std::string saved_;             // the saved termios (opaque bytes)
  std::string pending_;           // keys read ahead (an escape sequence is decoded from here)
};

}  // namespace dtui
