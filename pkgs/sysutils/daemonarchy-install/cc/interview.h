// The interactive questions (frontend.py: PlainPrompter, DialogPrompter, hash_password, interview, migrate_interview).
#pragma once
#include <functional>
#include <iosfwd>
#include <string>
#include <vector>

#include "manifests.h"
#include "model.h"

namespace dinst {

extern const char *const PRIVACY;
// The repository "Install daemonarchy sources" clones when the chosen profile has no signed source set.
constexpr const char *DEFAULT_SOURCE_GIT = "https://github.com/jordanhubbard/daemonarchy.git";

// Run argv with ``input`` on its stdin (when not null) and return its exit status; its stdout goes to ``out``. stderr (and stdin
// when there is no input) stay on the terminal, which is where bsddialog draws.
int run_capture(const std::vector<std::string> &argv, const std::string *input, std::string *out);

// crypt(3) SHA-512 hash of ``password`` from ``openssl passwd -6 -stdin``; the password is only on its standard input.
using HashRun = std::function<std::string(const std::vector<std::string> &argv, const std::string &input)>;
std::string hash_password(const std::string &password, const HashRun &run = nullptr);

class PlainPrompter : public Prompter {
 public:
  using Secret = std::function<std::string(const std::string &prompt)>;
  PlainPrompter(std::istream *in = nullptr, std::ostream *out = nullptr, Secret secret = nullptr);   // null: the console
  void say(const std::string &text) override;
  std::string ask(const std::string &prompt, const std::string &def = "") override;
  std::string password(const std::string &prompt) override;
  bool yesno(const std::string &prompt, bool def = false) override;
  std::string choose(const std::string &prompt, const std::vector<std::pair<std::string, std::string>> &items) override;

 protected:
  std::istream *in_;
  std::ostream *out_;
  Secret secret_;
};

// The same questions through bsddialog, which draws on the terminal and answers on its standard output.
class DialogPrompter : public PlainPrompter {
 public:
  using Run = std::function<int(const std::vector<std::string> &argv, std::string *out)>;
  explicit DialogPrompter(std::string binary = "bsddialog", Run run = nullptr);
  void say(const std::string &text) override;
  std::string ask(const std::string &prompt, const std::string &def = "") override;
  std::string password(const std::string &prompt) override;
  bool yesno(const std::string &prompt, bool def = false) override;
  std::string choose(const std::string &prompt, const std::vector<std::pair<std::string, std::string>> &items) override;

 private:
  std::string dialog(const std::vector<std::string> &args);
  std::string binary_;
  Run run_;
};

// Ask what the install needs; returns the configuration as JSON (validated by parse_config). Asks for the disk to be erased by name.
Json interview(Prompter &p, const std::vector<Disk> &disks, const std::vector<Profile> &profiles, const std::string &arch, const std::vector<std::string> &sources,
               const std::vector<std::string> &trusted_keys, const Profile *chosen, const HashRun &run = nullptr);

// Where the new /usr/src comes from, for a machine that has the old /usr/src and /usr/ports. Nothing is changed by asking.
Json migrate_interview(Prompter &p, const std::vector<std::string> &sources, const std::vector<std::string> &trusted_keys);

}  // namespace dinst
