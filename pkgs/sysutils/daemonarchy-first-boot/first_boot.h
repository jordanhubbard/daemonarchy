// daemonarchy-first-boot: what the installed system does once, early in its first boot, and the clock floor it keeps on every boot.
//
// The installer cannot do these in the installed tree (the running system has to: the console keymap, the locale of the login classes, the ssh
// daemon), so it leaves its answers in /var/db/daemonarchy/first-boot.conf (plain key=value lines, written by Answers::render) and the rc.d glue
// runs `daemonarchy-first-boot start`. Replaces 1.6.x daemonarchy_clock and the answers' half of daemonarchy_greeting.
#pragma once
#include <ctime>
#include <functional>
#include <string>
#include <vector>

namespace dfb {

constexpr const char *ANSWERS_FILE = "var/db/daemonarchy/first-boot.conf", *DONE_FILE = "var/db/daemonarchy/first-boot.done",
                     *CLOCK_FILE = "var/db/daemonarchy/clock";

struct Answers {
  std::string keymap;      // the vt(4) keymap file ("de.kbd"), empty: leave the console as it is
  std::string xkb_layout;  // for the desktop's input configuration, recorded only
  std::string locale;      // "de_DE.UTF-8", empty: leave the login classes
  std::string user, hostname;
  bool ssh_enable = false;
  std::string sound;       // the installer's sound choice (on, quiet, off), empty: automatic; daemonarchy.sound in loader.conf.local carries it
  std::string render() const;
  static Answers parse(const std::string &text);    // unknown lines are ignored; values are plain text (no quoting, no expansion)
};

// Everything the program does to the world goes through here, so a test can run it against a directory and record the commands.
struct Env {
  std::string root = "/";
  std::function<int(const std::vector<std::string> &)> run;      // exit status; 127: cannot run
  std::function<void(const std::string &)> say;                  // a line for the console
  std::function<time_t()> now;
  std::function<void(const std::string &)> cue;                   // a sound cue (chime.h)
  Env();                                                          // the real system
};

// The clock floor: a clock that starts before the last time the system was up (no battery clock, or one the firmware resets) is moved forward to it.
// Returns 0. ntpd makes it exact later.
int clock_start(Env &env);
int clock_save(Env &env);
// The one-time answers; a no-op when there is no answers file. The file is renamed to DONE_FILE, so this runs once. Returns the number of steps that failed.
int apply(Env &env);
// The rc.d `start`: the clock floor, the one-time answers (their welcome plays the greeting), and on every later boot the boot chime.
void start(Env &env);
// The text printed on the console at the end of the first boot's apply.
std::string welcome_text(const Answers &a);

// Writes name="value" in etc/rc.conf.local under root, replacing a line that sets name.
bool set_rc_var(const std::string &root, const std::string &name, const std::string &value);
// The `lang=` of the default login class in etc/login.conf; false when the file has no such line.
bool set_login_lang(const std::string &root, const std::string &locale);

}  // namespace dfb
