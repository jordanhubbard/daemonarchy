// Lay unpacked packages out in a root file system from their nix-support/install-manifest (same rules as
// daemonarchy_install/pkglayout.py and nix-install): f/h/s/d entries, relative destinations, never below a symbolic link,
// a file installed by two packages is refused, `o <owner> <group> <dest>` rows (the store keeps no ownership and no setuid) are
// applied when running as root after the mode is set: only root-owned, only for a file the same package installs, never a
// world-writable setuid/setgid file; records under var/db/daemonarchy/nix-install for verify.
#pragma once
#include <map>
#include <string>
#include <vector>

#include "json.h"

namespace dnix {

struct LayoutEntry {
  char kind;                 // f, d, h, s, o
  std::string dest, arg;     // f: real mode; d: mode; h/s: link target; o: owner
  std::string arg2;          // o: group
};
struct Record {
  std::string mode, dest, base;
  std::string owner;         // "owner:group" the file is meant to have (an `o` row); empty: whoever installed it
};

std::vector<LayoutEntry> parse_install_manifest(const std::string &text, const std::string &where);
// What lay_out has put in place so far (kept up to date as it goes, so a caller can undo a failed layout).
struct Placed {
  std::vector<Record> files;
  std::vector<std::string> links;   // destinations of symbolic and hard links
};
// Install every package (base names in store_dir) into target; returns the records of the files placed. ``owners``
// (dest -> package) are files already installed by other packages: a package that claims one is refused.
std::vector<Record> lay_out(const std::string &store_dir, std::vector<std::string> bases, const std::string &target, bool allow_overwrite,
                            const std::map<std::string, std::string> *owners = nullptr, Placed *placed = nullptr);

// The destinations a package installs (files, symbolic and hard links; directories are not removed), from its install-manifest.
std::vector<LayoutEntry> package_entries(const std::string &store_dir, const std::string &base);
struct Records {
  std::vector<std::string> closure;   // store base names
  std::vector<std::string> sets;      // "# set DIGEST" lines
  std::vector<Record> files;
};
Records read_records(const std::string &target);            // empty Records if there are none
void write_records(const std::string &target, const std::string &set_digest, std::vector<std::string> bases, std::vector<Record> records,
                   const std::vector<std::string> &more_sets = {});
// Problems found (files missing or at the wrong mode, or, as root, the wrong owner; store paths missing); empty means the install is whole.
std::vector<std::string> verify_records(const std::string &target, const std::string &store_dir);

constexpr const char *kRecordDir = "var/db/daemonarchy/nix-install";

}  // namespace dnix
