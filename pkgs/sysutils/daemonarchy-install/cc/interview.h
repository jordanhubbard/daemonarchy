// The interactive questions (frontend.py: PlainPrompter, ScreenPrompter, hash_password, interview, migrate_interview).
#pragma once
#include <functional>
#include <iosfwd>
#include <memory>
#include <string>
#include <vector>

#include "manifests.h"
#include "pkgs/sysutils/daemonarchy-tui/tui.h"
#include "model.h"

namespace dinst {

extern const char *const PRIVACY;
// The repository "Install daemonarchy sources" clones when the chosen profile has no signed source set.
constexpr const char *DEFAULT_SOURCE_GIT = "https://github.com/jordanhubbard/daemonarchy.git";

// Run argv with ``input`` on its stdin (when not null) and return its exit status; its stdout goes to ``out``. stderr (and stdin
// when there is no input) stay on the terminal, which is where the screens are drawn.
int run_capture(const std::vector<std::string> &argv, const std::string *input, std::string *out);

// crypt(3) SHA-512 hash of ``password`` from ``openssl passwd -6 -stdin``; the password is only on its standard input.
using HashRun = std::function<std::string(const std::vector<std::string> &argv, const std::string &input)>;
std::string hash_password(const std::string &password, const HashRun &run = nullptr);

class PlainPrompter : public Prompter {
 public:
  using Secret = std::function<std::string(const std::string &prompt)>;
  PlainPrompter(std::istream *in = nullptr, std::ostream *out = nullptr, Secret secret = nullptr);   // null: the console
  void say(const std::string &text) override;
  void step(int n, int total, const std::string &title) override;
  std::string ask(const std::string &prompt, const std::string &def = "") override;
  std::string password(const std::string &prompt) override;
  bool yesno(const std::string &prompt, bool def = false) override;
  std::string choose(const std::string &prompt, const std::vector<std::pair<std::string, std::string>> &items) override;
  std::string choose_from(const std::string &prompt, const std::vector<std::pair<std::string, std::string>> &items, const std::string &def) override;

 protected:
  std::istream *in_;
  std::ostream *out_;
  Secret secret_;
  bool back_ = false;     // from the second screen on, "<" goes back
};

// The same questions on Daemonarchy's own screens (//pkgs/sysutils/daemonarchy-tui): the logo, the step the person is on, and a menu, field, Yes/No or
// message for each question, with Back from the second screen on. The installer's only front end on a screen; PlainPrompter is for pipes and tests.
class ScreenPrompter : public Prompter {
 public:
  // The terminal the screens are drawn on: standard input for the keys, standard output for the screens, sized by the terminal.
  ScreenPrompter();
  explicit ScreenPrompter(dtui::Terminal &terminal);   // a terminal the caller owns (tests: pipes)
  void say(const std::string &text) override;
  void step(int n, int total, const std::string &title) override;
  std::string ask(const std::string &prompt, const std::string &def = "") override;
  std::string password(const std::string &prompt) override;
  bool yesno(const std::string &prompt, bool def = false) override;
  std::string choose(const std::string &prompt, const std::vector<std::pair<std::string, std::string>> &items) override;
  std::string choose_from(const std::string &prompt, const std::vector<std::pair<std::string, std::string>> &items, const std::string &def) override;

 private:
  std::unique_ptr<dtui::Terminal> own_;
  dtui::Terminal &t_;
};

// The charm skin: before each screen of the interview the mascot's transition line (the charm program of system/installer-ui) is drawn.
// Every question is the inner prompter's; a charm that is missing or fails changes nothing.
class CharmPrompter : public Prompter {
 public:
  using Run = std::function<int(const std::vector<std::string> &argv)>;
  CharmPrompter(Prompter &inner, std::string binary = "charm_cli", Run run = nullptr);
  void step(int n, int total, const std::string &title) override;
  void say(const std::string &text) override { inner_.say(text); }
  std::string ask(const std::string &prompt, const std::string &def = "") override { return inner_.ask(prompt, def); }
  std::string password(const std::string &prompt) override { return inner_.password(prompt); }
  bool yesno(const std::string &prompt, bool def = false) override { return inner_.yesno(prompt, def); }
  std::string choose(const std::string &prompt, const std::vector<std::pair<std::string, std::string>> &items) override { return inner_.choose(prompt, items); }
  std::string choose_from(const std::string &prompt, const std::vector<std::pair<std::string, std::string>> &items, const std::string &def) override {
    return inner_.choose_from(prompt, items, def);
  }

 private:
  Prompter &inner_;
  std::string binary_;
  Run run_;
};

// What the interview reads from the machine, so a test can give it another one.
struct InterviewEnv {
  std::string zoneinfo = "/usr/share/zoneinfo", keymaps = "/usr/share/vt/keymaps";
  int64_t ram = 0;                                                       // bytes; 0: ask the machine
  std::function<bool(const std::string &)> user_exists;                  // default: getpwnam
  std::function<std::string(const std::string &)> kenv;                  // default: kenv(8) ("smbios.system.maker", ...)
  std::function<void(const std::string &keymap)> load_keymap;            // default: kbdcontrol -l (the live preview of the keyboard screen)
  std::function<bool()> console_is_vt;                                    // default: standard input is a vt(4) console (/dev/ttyv*); only there is a layout tried live
  std::function<void(const std::string &)> cue;                          // default: play_cue
  std::function<void(const std::string &mode)> set_sound;                // default: set_sound (chime.h)
};

// Ask what the install needs, one screen after another with Back: keyboard (tried live), language, time zone (region, then zone), account (password
// strength, optional ssh key), host name, network, disk (swap size, what will happen to it in plain words, typed confirmation), the
// repository, crash reports, and a review that can send you back to any of them. Returns the configuration as JSON (validated by parse_config). Asks for the disk to be erased by name.
Json interview(Prompter &p, const std::vector<Disk> &disks, const std::vector<Profile> &profiles, const std::string &arch, const std::vector<std::string> &sources,
               const std::vector<std::string> &trusted_keys, const Profile *chosen, const HashRun &run = nullptr, const InterviewEnv &env = {});

// Where the new /usr/src comes from, for a machine that has the old /usr/src and /usr/ports. Nothing is changed by asking.
Json migrate_interview(Prompter &p, const std::vector<std::string> &sources, const std::vector<std::string> &trusted_keys);

}  // namespace dinst
