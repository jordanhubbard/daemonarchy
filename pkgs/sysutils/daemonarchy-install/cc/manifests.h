// Distribution manifests in the installer (manifests.py): where they come from, how one is chosen, what is trusted. The root of trust is the signed set.
#pragma once
#include <functional>
#include <map>
#include <string>
#include <vector>

#include "model.h"
#include "pkgs/sysutils/daemonarchy-pkg/dnix/dist.h"

namespace dinst {

struct ManifestError : std::runtime_error { using std::runtime_error::runtime_error; };

constexpr const char *MEDIA_DIR = "usr/local/share/daemonarchy-installer/manifests", *MANIFEST_FORMAT = "daemonarchy-manifest/1",
                     *SIGNED = "signed", *UNSIGNED = "unsigned", *BOUND = "bound-by-set";
constexpr size_t MANIFEST_LIMIT = 1 << 20;

struct Manifest {
  Json data;
  std::string digest, standalone, origin, location, name, version, title, description;
  std::vector<std::string> arches;
  bool bound = false;     // set by bind() once a verified set names this digest
  std::string trust() const { return bound ? BOUND : standalone; }
  bool needs_confirmation() const { return !bound && standalone != SIGNED; }
  std::string warning() const;
  std::string summary() const;
};

// The questions of the interview, asked through one of these (Plain on the console, or bsddialog).
struct Cancelled : std::runtime_error { using std::runtime_error::runtime_error; };
// The person asked to go back one screen (Back in the dialog, "<" on the console). A Cancelled, so a caller that does not navigate ends as before.
struct GoBack : Cancelled { GoBack() : Cancelled("back") {} };
class Prompter {
 public:
  virtual ~Prompter() = default;
  // A new screen of the interview begins: n of total, its title. A prompter may draw a header; from the second screen on it offers Back.
  virtual void step(int n, int total, const std::string &title) { (void)n; (void)total; (void)title; }
  // choose() with the item `def` (a key) preselected.
  virtual std::string choose_from(const std::string &prompt, const std::vector<std::pair<std::string, std::string>> &items, const std::string &def) {
    (void)def;
    return choose(prompt, items);
  }
  virtual void say(const std::string &text) = 0;
  virtual std::string ask(const std::string &prompt, const std::string &def = "") = 0;
  virtual std::string password(const std::string &prompt) = 0;
  virtual bool yesno(const std::string &prompt, bool def = false) = 0;
  virtual std::string choose(const std::string &prompt, const std::vector<std::pair<std::string, std::string>> &items) = 0;   // returns the key
};

Manifest parse_manifest(const std::string &raw, const std::string &origin, const std::string &location, const std::vector<std::string> &trusted_keys,
                        const std::string &want_digest = "");
void bind_manifest(Manifest &m, const SetInfo &info);   // a verified set that names this digest makes it trusted; one naming another is refused

struct Media {
  std::string dir;
  std::vector<Profile> profiles;
  std::map<std::string, Manifest> by_digest, by_name;
  std::vector<std::string> problems;
  Media(const std::string &root, const std::vector<std::string> &trusted_keys);
};

using HttpGet = std::function<std::string(const std::string &url, size_t limit)>;
std::string http_get(const std::string &url, size_t limit = MANIFEST_LIMIT);

std::vector<Profile> fetch_catalog(const std::vector<std::string> &sources);          // catalog.json, else profiles.json
std::vector<Profile> catalog_from_spec(const std::string &spec, const HttpGet &get = http_get);
Manifest fetch_manifest(const std::string &digest, const Media &media, const std::vector<std::string> &sources, const std::vector<std::string> &trusted_keys);
Manifest manifest_from_spec(const std::string &spec, const Media &media, const std::vector<std::string> &sources, const std::vector<std::string> &trusted_keys,
                            const HttpGet &get = http_get);
const Profile &profile_for(const std::vector<Profile> &profiles, const std::string &arch, const Manifest *m, const std::string &name = "", const std::string &digest = "");
const Profile *default_profile(const std::vector<Profile> &profiles, const std::string &arch);   // one profile: it; one marked default: it; else null
// The interactive choice. Returns the profile and the list it came from.
std::pair<Profile, std::vector<Profile>> choose_profile(Prompter &p, const Media &media, const std::string &arch, const std::vector<std::string> &sources,
                                                       const std::vector<std::string> &trusted_keys, bool allow_download = true, const HttpGet &get = http_get);
bool confirm_manifest(const Manifest &m, Prompter *p, bool confirmed);   // an unverified manifest installs only after the operator says so

}  // namespace dinst
