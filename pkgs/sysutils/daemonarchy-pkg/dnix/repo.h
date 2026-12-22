// The repository configuration of a system: where packages come from and which public keys are trusted.
//
//   <root>/etc/daemonarchy/repos.json
//     {"format":"daemonarchy-repos/1","sources":["https://host/dist","/mnt/dist"],"keys":["name:base64"],
//      "allow_unsigned_dev":false,"cafile":""}
//
// Public keys only; no private key is read or written anywhere. When the file does not exist the keys default to the installer's
// own record, `trusted-public-keys` of <root>/etc/nix/nix.conf, and there are no sources. A source of "discover" (the installer's
// peer discovery) is not read by this client and is reported, not ignored silently.
#pragma once
#include <string>
#include <vector>

#include "json.h"

namespace dnix {

constexpr const char *kReposFormat = "daemonarchy-repos/1";
constexpr const char *kReposPath = "etc/daemonarchy/repos.json";

struct RepoConfig {
  std::vector<std::string> sources, keys;
  bool allow_unsigned_dev = false;
  std::string cafile;
  std::vector<std::string> notes;   // what was left out and why (e.g. "discover")

  // Read <root>/etc/daemonarchy/repos.json (or path). strict: refuse a file that is not owned by root or that others can write
  // (what a privileged helper wants). Throws Error on a malformed file.
  static RepoConfig load(const std::string &root, const std::string &path = "", bool strict = false);
  std::string text() const;                                   // canonical JSON of the file
  void write(const std::string &root) const;                  // atomically, mode 0644; creates etc/daemonarchy
};

}  // namespace dnix
