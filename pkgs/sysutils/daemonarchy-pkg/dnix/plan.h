// A plan: what an install, remove or upgrade of applications would do to the current generation, computed without changing
// anything, with an identity. The window shows a plan and the user approves it by its identity; the privileged helper recomputes the
// plan from the current state and runs it only when the identity is the same, so what runs is what was shown.
#pragma once
#include <string>
#include <vector>

#include "apps.h"

namespace dnix {

struct PlanItem {
  std::string kind;                  // "install", "upgrade" or "remove"
  std::string name, version, previous, set, previous_set;
  int64_t size = 0, installed_size = 0;
};

struct Plan {
  std::string action;                // install, remove or upgrade
  std::vector<std::string> requested;
  std::vector<PlanItem> items;       // in the order they run
  std::vector<std::string> problems; // why nothing can be done (the plan has no items then)
  std::string identity;              // SHA-256 hex of the canonical description
  int generation = 0;                // the generation the plan was made for (0: none)
  std::string catalog;               // digest of the catalog it was made from ("" for a removal without a catalog)
  int64_t download_bytes = 0, installed_bytes = 0;   // what the catalog says; installed bytes of a removal count negative
  Json describe() const;
  std::string text() const;          // for people
};

// catalog may be null for a removal (requirements are then not checked, and the plan says so)
Plan make_plan(const std::string &action, const std::vector<std::string> &names, const Catalog *catalog, const std::string &root);

// Run a plan through the generation operations, item by item; stops at the first failure and says which item failed.
// Returns the generation made last (0: nothing changed).
int run_plan(PackageOptions &o, const Plan &plan, const Catalog *catalog, Sources &sources);

}  // namespace dnix
