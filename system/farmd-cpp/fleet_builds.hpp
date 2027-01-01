// SPDX-License-Identifier: BSD-2-Clause
// The fleet service's components page: browse what can be built and start farm builds. Both are `farmctl` itself (`list --all --json`,
// `build --farm --json`) run in the service's checkout, so the page and the command line behave the same.
#pragma once
#include <memory>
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
  // Those matching the patterns (space separated globs; "" or "*": all), in a category ("" : every one), one page of them from `offset`:
  // {"ok", "total" (all components), "count" (matching), "offset", "shown", "categories": [{id, count}] (of the matches of the patterns), "components",
  // "age_s", "refreshing"}. While there is no listing yet it does not wait for one: {"ok": false, "pending": true, "waited_s"}.
  Json components(const std::string& patterns, const std::string& category, size_t offset, size_t limit, bool refresh);
  void prewarm();   // lists in the background, so that the first visit does not wait for it
  // {"kind": "components" (default) | "package" | "world" | "ports" | "release", "labels": [...], "abis": "amd64"|"aarch64"|"", "verbose": bool}
  // -> {"ok", "id"}. Only listed components are accepted; "package" takes one label and one ABI and leaves its built files as a gzip tar.
  Json start(const Json& request);
  Json cancel(const std::string& id);   // interrupts a running build: farmctl cancels its tasks
  std::string log_text(const std::string& id) const;        // everything the build printed ("" when there is no such build)
  std::string package_path(const std::string& id, std::string* name) const;   // the archive of a succeeded "package" build ("" when there is none)
  // Every component with what it depends on (`farmctl list --all --graph --json`), cached like the listing. Null with *err when it cannot be had.
  Json graph(std::string* err);
  Json list();                          // the builds started from this page, newest first
  Json get(const std::string& id, size_t last = 400, bool output = true);   // its state and last records (output: with what recipes print)

 private:
  // The listing, kept on disk too: an old one is served while a new one is read in the background. Shared with that thread, which may outlive this.
  struct Listing { std::mutex mu; Json components; double at = 0, asked = 0; bool running = false; std::string error; };
  void refresh_listing(bool force);
  Json listing();                       // the components, or Null while there are none yet
  std::string state_of(const std::string& id) const;
  FleetBuildsOptions o_;
  std::mutex mu_;
  std::shared_ptr<Listing> listing_ = std::make_shared<Listing>();
  Json graph_;                          // components with deps
  double graph_at_ = 0;
  std::mutex graph_mu_;                 // the graph query takes minutes: it does not hold up the listing or a build
  int seq_ = 0;
};

}  // namespace farmd
