// SPDX-License-Identifier: BSD-2-Clause
// The release ledger of `farmctl build`: an append-only JSON-lines file with one line per event of a release run (run start, node built or failed
// or blocked, worker exclusion, gc, run end). Each line is written with one write(2) on an O_APPEND descriptor, so a run that is killed (SIGKILL, a
// crash, a reboot of the driver host) loses nothing already recorded, and a restart replays the file to find what is already built.
// See docs/release-builds.md, "Restarting a release".
#pragma once
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <vector>

#include "json.hpp"

namespace farmd {
namespace drv {
namespace release {

class Ledger {
 public:
  Ledger() = default;
  Ledger(const Ledger&) = delete;
  Ledger& operator=(const Ledger&) = delete;
  ~Ledger();
  // Opens PATH for appending, creating it (and its directory) when missing. A file that ends in a torn line (the run was killed in the middle of a
  // write) gets a newline first so that the next event starts on a line of its own.
  bool open(const std::string& path, std::string* err);
  bool is_open() const { return fd_ >= 0; }
  // Adds "ev" (the event name) and "t" (UTC time) to `fields` and appends the line. Safe to call from any thread; false when the write failed.
  bool append(const std::string& ev, Json fields);
  const std::string& path() const { return path_; }
 private:
  std::mutex mu_;
  int fd_ = -1;
  std::string path_;
};

// What a ledger says: for each commit, the nodes that were built (by ABI), and the manifests of the last run.
struct LedgerState {
  struct Manifest { std::string name, gate; bool background = false; };
  std::string commit, command;                                                       // of the last run_start
  std::vector<Manifest> manifests;                                                    // of the last run_start
  std::map<std::string, std::map<std::string, std::set<std::string>>> built;          // commit -> ABI -> labels
  std::map<std::string, std::set<std::string>> caches;                                // commit -> the remote caches its runs filled (run_start)
  size_t runs = 0, events = 0, torn = 0;                                              // run_starts, lines read, lines that were not a complete JSON object
  bool ended = false;                                                                 // the last run has a run_end
  std::set<std::string> built_for(const std::string& commit, const std::string& abi) const;
};

// Reads a ledger. A line that does not parse (the torn last line of a killed run, or a damaged one) is skipped and counted. false only when the
// file cannot be read. A node_failed or node_blocked event after a node_built of the same commit/ABI/label takes the node out of `built`.
bool replay_ledger(const std::string& path, LedgerState* out, std::string* err);

// The ledger that belongs to a --report or --resume argument: DIR -> DIR/release.ledger.jsonl; X.ledger.jsonl -> itself; X.json -> X.ledger.jsonl.
std::string ledger_path_for(const std::string& arg);
// The report snapshot of a ledger path (X.ledger.jsonl -> X.json), or of a directory (DIR/release.json).
std::string report_path_for(const std::string& arg);

}  // namespace release
}  // namespace drv
}  // namespace farmd
