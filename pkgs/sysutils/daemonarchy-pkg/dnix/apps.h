// The application catalog of a source and the installs it offers: the optional parts of a distribution (what the manifests
// list as "optional", and components nobody asked for) as installable sets, added to a running system through the same verified
// fetch, unpack, layout and generations as everything else.
//
// The catalog is the file apps.json at the root of a source:
//   {"format":"daemonarchy-apps/1","arch":"amd64","signatures":[...],
//    "apps":[{"name":"rsync","title":"rsync","comment":"...","category":"net","kind":"optional","version":"3.4.1",
//             "set":"<set digest>","note":"why it is not default","size":N,"installed_size":N,"requires":["name",...]}]}
// Its digest is the SHA-256 of its canonical JSON without "signatures"; a signature is a Nix-style Ed25519 signature over
// "daemonarchy-dist-apps/1 <digest>" (PROVISIONAL, with SIGN-001). The catalog only names sets: whatever it says, the set it
// points to is fetched by digest and must carry a valid signature of its own, so a forged catalog can offer a signed set but never
// anything unsigned.
#pragma once
#include <string>
#include <vector>

#include "generation.h"

namespace dnix {

constexpr const char *kAppsFormat = "daemonarchy-apps/1";
constexpr const char *kAppsMessage = "daemonarchy-dist-apps/1 ";
constexpr const char *kAppsFile = "apps.json";

struct App {
  std::string name, title, comment, category, kind = "optional", version, set, note;
  int64_t size = 0, installed_size = 0;
  std::vector<std::string> requires_;
};

struct Catalog {
  std::string arch, digest, status;   // status: "verified" or "unsigned-dev"
  std::vector<App> apps;              // sorted by name
  const App *find(const std::string &name) const;
};

// Read and check apps.json from the sources (the first copy that parses and verifies). expect_arch "" accepts any.
Catalog read_catalog(Sources &sources, const Keys &keys, bool allow_unsigned_dev, const std::string &expect_arch);
Catalog parse_catalog(const std::string &text, const Keys &keys, bool allow_unsigned_dev, const std::string &expect_arch);
std::string native_arch();   // "amd64" or "aarch64" for this build

struct Installed {
  std::string name, version, set;
};
// The named sets of the current generation other than the first (the system itself): what was added later.
std::vector<Installed> installed_apps(const std::string &root);

// Apps whose name or comment contain every word, best first (exact name, prefix, substring, comment).
std::vector<const App *> search_apps(const Catalog &c, const std::string &query);

// Install the named apps and what they require, each as its own set, in order. An app already installed at the catalog's
// version is left alone; one installed at another version is an error (upgrade it). Returns the generation made last (0: nothing to do).
int install_apps(PackageOptions &o, const Catalog &c, const std::vector<std::string> &names, Sources &sources);
// Remove apps; refuses one that an installed app requires (unless that one is removed too).
int remove_apps(PackageOptions &o, const Catalog &c, const std::vector<std::string> &names);
// Upgrade the named installed apps (none named: every installed app the catalog has at another set) to the catalog's sets.
int upgrade_apps(PackageOptions &o, const Catalog &c, const std::vector<std::string> &names, Sources &sources);

}  // namespace dnix
