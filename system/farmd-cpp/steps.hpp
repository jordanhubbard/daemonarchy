// SPDX-License-Identifier: BSD-2-Clause
// The step view: what a build is doing, package by package. upstream_build records each step a recipe begins and everything it prints
// (build/rules/steps.sh); this turns those records into lines, for a native `farmctl build //label` and for a farm release alike.
#pragma once
#include <algorithm>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace farmd::steps {

struct Event { long long t = 0; std::string label, step; };

// The events on the complete lines of a steps.events file, and how many bytes those lines take.
std::vector<Event> parse(const std::string& text, long long* consumed);

// The completed actions of native Bazel rules in a --build_event_publish_all_actions file, as event lines (the step is "+compile", "+link", ...:
// something done, not something running). Only whole lines are read.
std::string action_events(const std::string& build_events, long long now);
// A line of output as one JSON object, for a json view.
std::string output_record(const std::string& worker, const std::string& line);

// "45s", "3m12s", "1h02m".
std::string age(long long seconds);

class View {
 public:
  // `total`: the packages the build is made of (0: unknown, shown as ?).
  explicit View(size_t total = 0, bool json = false) : total_(total), json_(json) {}
  void total(size_t n) { total_ = n; }
  // The targets asked for, or more when the build turns out to hold more (dependency packages finish and count too).
  size_t total() const { return std::max(total_, done_.size() + running_.size()); }
  // Events read from one worker (empty: this host): one "===>" line per step begun or package done, not repeated.
  std::vector<std::string> feed(const std::vector<Event>& events, const std::string& worker, long long now);
  // A package Bazel reports built or failed. One that never began a step (cached, or with no recipe) is only counted.
  std::vector<std::string> finished(const std::string& label, bool ok, long long now);
  // "---- n/N done; 3 running: //a:b build 3m12s (worker), ..." ("" when nothing is running).
  std::string summary(long long now, size_t most = 6) const;
  size_t done() const { return done_.size(); }
  size_t ran() const { return ran_; }

 private:
  struct Running { std::string step, worker; long long since = 0; };
  // One record, as a "===>" line or, in json mode, as one JSON object.
  std::string record(const std::string& event, const std::string& label, const std::string& step, const std::string& worker, long long elapsed) const;
  size_t total_ = 0, ran_ = 0;
  bool json_ = false;
  std::map<std::string, long long> native_;   // labels whose actions have completed (no recipe): when the first one did
  std::map<std::string, Running> running_;
  std::set<std::string> done_, seen_;   // seen_: "label|step|time" already shown (a file read again after a retry)
};

// `farmctl build [-v] //label...`: builds them with Bazel on this host, showing the steps (and with -v everything they print). Bazel's exit status.
int local_build(const std::vector<std::string>& labels, const std::vector<std::string>& bazel_flags, bool verbose, bool json);

}  // namespace farmd::steps
