// SPDX-License-Identifier: BSD-2-Clause
// The fleet service's components page: browse what can be built and start farm builds. Both are `farmctl` itself (`list --all --json`,
// `build --farm --json`) run in the service's checkout, so the page and the command line behave the same.
#pragma once
#include <mutex>
#include <string>
#include <vector>

#include "json.hpp"

namespace farmd {

struct FleetBuildsOptions {
  std::string repo;                     // the checkout to list and build (empty: the components page is off)
  std::string farmctl = "farmctl";
  std::string farm_config;              // --config of the builds (empty: farmctl's own default)
  std::string dir;                      // where each started build keeps its records
  size_t max_running = 2;               // builds started from the page that may run at once
  double list_ttl = 600;                // seconds a component listing is reused
};

class FleetBuilds {
 public:
  explicit FleetBuilds(FleetBuildsOptions o) : o_(std::move(o)) {}
  bool enabled() const { return !o_.repo.empty(); }
  // {"ok", "count", "shown", "components": [...]} of those matching the patterns (space separated globs; "" or "*" : all), at most `limit`.
  Json components(const std::string& patterns, size_t limit, bool refresh);
  // {"labels": [...], "abis": "amd64"|"aarch64"|"", "verbose": bool} -> {"ok", "id"}. Only listed components are accepted.
  Json start(const Json& request);
  Json list();                          // the builds started from this page, newest first
  Json get(const std::string& id, size_t last = 400);   // its state and last records

 private:
  bool load(bool refresh, std::string* err);   // mu_ held
  std::string state_of(const std::string& id) const;
  FleetBuildsOptions o_;
  std::mutex mu_;
  Json cache_;                          // the "components" array
  double cached_at_ = 0;
  int seq_ = 0;
};

}  // namespace farmd
