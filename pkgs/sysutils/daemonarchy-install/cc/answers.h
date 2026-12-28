// The unattended install's answers: daemonarchy-install.conf on a drive labelled CIDATA, or the URL (or path) of one. The file is the 1.6.x
// key=value format (read as data, never run by a shell), or a JSON object in the installer's configuration format. Either way the result is
// the configuration the interview would have produced.
#pragma once
#include <functional>
#include <string>
#include <vector>

#include "interview.h"
#include "manifests.h"
#include "model.h"

namespace dinst {

constexpr const char *ANSWERS_NAME = "daemonarchy-install.conf";

// key=value lines (or JSON) to a configuration object. `notes` receives the keys of the 1.6.x format that this installer does not use, so a
// person can see they were read and ignored; unknown keys and unsupported values are refused (ConfigError) rather than guessed at.
// A plain `password` is hashed here (the hash, never the password, goes on).
Json parse_answers(const std::string &text, std::vector<std::string> *notes = nullptr, const HashRun &run = nullptr);

// What the file leaves to the machine: `disk=auto` is the one disk that is free (anything else is refused, with the disks named), the profile is
// the default one when the file names none, and naming a disk is the authority to erase it (confirm_erase). Throws ConfigError.
struct Resolved {
  Json config;
  Profile profile;
};
// `exclude` names disks that are never chosen or accepted (the drive the answers came from). Optical (cd*) and memory (md*) disks never are.
Resolved resolve_answers(Json answers, const std::vector<Disk> &disks, const std::vector<Profile> &profiles, const std::string &arch,
                         const std::vector<std::string> &exclude = {});

// The machine a drive labelled CIDATA is read on; defaults use the real one.
struct CidataEnv {
  std::function<bool(const std::string &path)> exists;
  std::function<int(const std::vector<std::string> &argv)> run;      // mount, umount; the exit status
  std::function<bool(const std::string &path, std::string *text)> read;
  std::function<std::string(const std::vector<std::string> &argv)> output;   // a program's standard output ("" when it cannot run)
  std::function<std::string()> make_dir;                             // a fresh empty directory to mount on; "" when none can be made
  std::function<void(const std::string &dir)> remove_dir;
  CidataEnv();
};
// The text of daemonarchy-install.conf on the CIDATA drive; false when no such drive is present. Throws ConfigError when there is a drive
// and it cannot be mounted or has no such file (an unattended install that cannot read its answers must not fall back to asking).
// `disk` (when given) receives the disk the drive is, as geom label status names it ("nda2"), so an install never chooses it.
bool read_cidata(const CidataEnv &env, std::string *text, std::string *disk = nullptr);

// SPEC is "cidata" (the drive), a path, or an http(s) URL. "auto" is "cidata" when the drive is there and false when it is not.
// Returns false only for "auto" with no drive.
bool load_answers_text(const std::string &spec, std::string *text, const CidataEnv &env = CidataEnv(), const HttpGet &get = http_get,
                       std::string *cidata_disk = nullptr);

// The prompter of an unattended install: it asks nothing. What a screen would have asked ends the install, naming the question; messages go to
// the log (standard error); a yes/no question is answered no.
class UnattendedPrompter : public Prompter {
 public:
  explicit UnattendedPrompter(std::ostream *log = nullptr);
  void say(const std::string &text) override;
  std::string ask(const std::string &prompt, const std::string &def = "") override;
  std::string password(const std::string &prompt) override;
  bool yesno(const std::string &prompt, bool def = false) override;
  std::string choose(const std::string &prompt, const std::vector<std::pair<std::string, std::string>> &items) override;

 private:
  std::ostream *log_;
};

}  // namespace dinst
