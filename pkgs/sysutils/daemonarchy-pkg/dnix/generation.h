// Generations of a root's package set, in the installer's existing model (daemonarchy_install/apply.py ``h_generation``):
//
//   nix/var/nix/profiles/system            -> system-N-link                 the current generation
//   nix/var/nix/profiles/system-N-link     -> /nix/store/<hash>-daemonarchy-system-<profile>
//   <that store path>/nix-support/set-digest   the first set (the installer's boot entry names it)
//                                profile       the profile name
//                                paths         one /nix/store/<base> per line: every package of the generation
//                                sets          (added here) one line per set: "<digest> <base>..."
//                                set-names     (added here) one line per set: "<digest> <name> <version>"
//
// A generation made by the Python installer has no ``sets`` file: it is one set whose packages are all its ``paths``.
// <hash> is the SHA-256 of "<digest>:<profile>" (one set; identical to the installer) or of the sorted digests joined by
// "," and ":<profile>" (several), in Nix base32 of its first 20 bytes.
#pragma once
#include <map>
#include <string>
#include <vector>

#include "dist.h"
#include "layout.h"

namespace dnix {

struct GenSet {
  std::string digest;
  std::vector<std::string> bases;      // the packages this set brought, store base names
  std::string name, version;           // from the set manifest ("" for a generation made before names were recorded)
};
struct Generation {
  int number = 0;
  std::string target;                  // /nix/store/<name>
  std::string profile;
  std::vector<GenSet> sets;
  std::vector<std::string> paths() const;   // every package, sorted, unique
};

constexpr const char *kStore = "nix/store";
constexpr const char *kProfiles = "nix/var/nix/profiles";

std::vector<int> generation_numbers(const std::string &root);     // ascending
int current_generation(const std::string &root);                   // 0 when there is none
Generation read_generation(const std::string &root, int number);   // throws Error
// Create (or find: same sets and profile) the generation; it does not become current. Returns its number.
int make_generation(const std::string &root, const std::string &profile, const std::vector<GenSet> &sets);
void set_current(const std::string &root, int number);

struct PackageOptions {
  std::string root;
  std::string profile = "dnix";        // used when the root has no generation yet
  bool allow_boot = false;             // a package that installs below boot/ changes the boot chain: refused unless asked
  Keys keys;
  bool allow_unsigned_dev = false;
  std::function<void(const std::string &)> log;
};

// Install a set: unpack (verified), new generation = current + this set, lay out, record, make it current. Returns the number.
int install_set(PackageOptions &o, const std::string &set_digest, Sources &sources);
// A new generation without a set (the packages only it brought are no longer part of the system); files of those packages go.
int remove_set(PackageOptions &o, const std::string &set_digest);
// Replace one set by another in one new generation.
int upgrade_set(PackageOptions &o, const std::string &old_digest, const std::string &new_digest, Sources &sources);
// Make an earlier generation current again (0: the one before the current): files leave and arrive as the difference says.
int rollback(PackageOptions &o, int to);
// Keep the newest ``keep`` generations (and the current one); delete the others' links and every store path no kept generation needs.
struct GcResult {
  int generations_removed = 0, paths_removed = 0;
};
GcResult collect_garbage(PackageOptions &o, int keep);

}  // namespace dnix
