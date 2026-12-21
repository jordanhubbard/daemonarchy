// Lay unpacked packages out in a root file system from their nix-support/install-manifest (same rules as
// daemonarchy_install/pkglayout.py and nix-install): f/h/s/d entries, relative destinations, never below a symbolic link,
// a file installed by two packages is refused, records under var/db/daemonarchy/nix-install for verify.
#pragma once
#include <string>
#include <vector>

#include "json.h"

namespace dnix {

struct LayoutEntry {
  char kind;                 // f, d, h, s
  std::string dest, arg;     // f: real mode; d: mode; h/s: link target
};
struct Record {
  std::string mode, dest, base;
};

std::vector<LayoutEntry> parse_install_manifest(const std::string &text, const std::string &where);
// Install every package (base names in store_dir) into target; returns the records of the files placed.
std::vector<Record> lay_out(const std::string &store_dir, std::vector<std::string> bases, const std::string &target, bool allow_overwrite);
void write_records(const std::string &target, const std::string &set_digest, std::vector<std::string> bases, std::vector<Record> records);
// Problems found (files missing or at the wrong mode, store paths missing); empty means the install is whole.
std::vector<std::string> verify_records(const std::string &target, const std::string &store_dir);

constexpr const char *kRecordDir = "var/db/daemonarchy/nix-install";

}  // namespace dnix
