// The compatibility view of the old /usr/src and /usr/ports paths, generated from the taxonomy map of the installed monorepo (source.py).
#pragma once
#include <map>
#include <set>
#include <string>
#include <vector>

#include "model.h"

namespace dinst {

struct MapError : std::runtime_error { using std::runtime_error::runtime_error; };
struct MapRow { std::string current, neu, kind, origin; };

constexpr const char *PORTS_ROOT = "/usr/ports", *LINK_RECORD = "var/db/daemonarchy/compat-links.json";

std::vector<MapRow> parse_map(const std::string &text);
// (links sorted by link, skipped reasons with counts)
std::pair<std::vector<std::pair<std::string, std::string>>, std::map<std::string, int>> compat_links(const std::vector<MapRow> &rows);

struct LinkReport {
  std::vector<std::string> made;
  std::vector<std::pair<std::string, std::string>> conflicts;   // link, why
  std::map<std::string, int> skipped;
  bool exclude = false;
};
// Make the view from rows. dry_run changes nothing. tracked: the paths git tracks in the checkout (null: look, or none without .git).
LinkReport regenerate(const std::string &root, const std::vector<MapRow> &rows, bool dry_run = false);

}  // namespace dinst
