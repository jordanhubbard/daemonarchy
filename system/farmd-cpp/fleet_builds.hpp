// SPDX-License-Identifier: BSD-2-Clause
// The fleet service's components page: browse what can be built and start farm builds. Both are `farmctl` itself (`list --all --json`,
// `build --farm --json`) run in the service's checkout, so the page and the command line behave the same.
#pragma once
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <vector>

#include "component_query.hpp"
#include "json.hpp"

namespace farmd {

struct FleetBuildsOptions {
  std::string repo;                     // the checkout to list and build (empty: the components page is off)
  std::string farmctl = "farmctl";
  std::string farm_config;              // --config of the builds (empty: farmctl's own default)
  std::string dir;                      // where each started build keeps its records
  size_t max_running = 2;               // builds started from the page that may run at once
  double list_ttl = 600;                // seconds a component listing is reused
  query::Evidence evidence;             // what built() and packaged() go by (empty: the release ledgers of this user)
};

class FleetBuilds {
 public:
  explicit FleetBuilds(FleetBuildsOptions o) : o_(std::move(o)) {}
  bool enabled() const { return !o_.repo.empty(); }
  // Those the expression selects (component_query.hpp; "": all), one page of them from `offset`:
  // {"ok", "total" (all components), "count" (matching), "offset", "shown", "categories", "kinds": [{id, count}] (of the matches), "components",
  // "notes" (what built() went by), "age_s", "refreshing"}. While there is no listing yet it does not wait for one: {"ok": false, "pending": true, "waited_s"}.
  // "tree": the parsed expression (query::tree_of); "parts": the count of each of `parts` (-1: not to be had), the query builder's per-block counts.
  Json components(const std::string& expression, size_t offset, size_t limit, bool refresh, const std::vector<std::string>& parts = {});
  Json values(const std::string& property, const std::string& needle, size_t limit);   // {"ok", "values": [{id, count}]} for the builder's pick-lists
  void prewarm();   // lists in the background, so that the first visit does not wait for it
  // {"kind": "components" (default) | "package" | "world" | "ports" | "release", "labels": [...] or "query": EXPRESSION, "abis": "amd64"|"aarch64"|"",
  // "verbose": bool, "confirm": N} -> {"ok", "id"}. Only listed components are accepted; "package" takes one ABI and leaves their built files as a
  // gzip tar. More than kConfirm components need "confirm" to be their number, else {"ok": false, "needs_confirm": N}.
  Json start(const Json& request);
  Json cancel(const std::string& id);   // interrupts a running build: farmctl cancels its tasks
  std::string log_text(const std::string& id) const;        // everything the build printed ("" when there is no such build)
  std::string package_path(const std::string& id, std::string* name) const;   // the archive of a succeeded "package" build ("" when there is none)
  // Every component with its attributes and what it depends on, and what an expression selects of them. Null / false with *err when not to be had.
  std::shared_ptr<const query::Index> index(std::string* err);
  bool select(const query::Index& index, const std::string& expression, std::set<std::string>* out, std::vector<std::string>* notes, std::string* err) const;
  static constexpr size_t kConfirm = 20, kMaxBuild = 10000, kMaxPackage = 200;
  Json list();                          // the builds started from this page, newest first
  Json get(const std::string& id, size_t last = 400, bool output = true);   // its state and last records (output: with what recipes print)

 private:
  // The listing, kept on disk too: an old one is served while a new one is read in the background. Shared with that thread, which may outlive this.
  struct Listing { std::mutex mu; std::shared_ptr<const query::Index> index; double at = 0, asked = 0; bool running = false; std::string error; };
  void refresh_listing(bool force);
  std::string state_of(const std::string& id) const;
  FleetBuildsOptions o_;
  std::mutex mu_;
  std::shared_ptr<Listing> listing_ = std::make_shared<Listing>();
  int seq_ = 0;
};

}  // namespace farmd
