// SPDX-License-Identifier: BSD-2-Clause
// Safe self-update: verified (when verification is configured), atomic, rollback-able, drain-aware. farmd and its builders
// hold no signing key: verification uses only PUBLIC material (an ssh allowed-signers file or pinned digests).
//
// Layout under install_root:  releases/VERSION/{farmd,farmctl,VERSION}   current -> releases/VERSION   update-state
// Bundle: a ustar tar with farmd, farmctl (optional) and VERSION at its top level (`farmd bundle` writes one).
#pragma once
#include <atomic>
#include <mutex>
#include <stdexcept>
#include <string>
#include <vector>

#include "json.hpp"

namespace farmd {

class Farm;

struct UpdateError : std::runtime_error { using std::runtime_error::runtime_error; };

struct UpdateConfig {
  std::string install_root, url, allowed_signers, identity = "farmd-release", pinned_digests;
  int interval = 3600, keep = 3;
  bool drain = true;
};

// The release this process is: install_root/current/VERSION (after an update install), else a VERSION file in the directory
// of the executable (a host that runs straight from a deploy directory, e.g. ~/farmd/bin), else the version built in.
std::string running_version(const std::string& install_root);

constexpr int kRestartStatus = 75;
constexpr const char* kUpdateNamespace = "farmd-update@daemonarchy";

std::string base64_encode(const std::string& in);
std::vector<int> parse_version(const std::string& v);               // throws UpdateError
bool version_newer(const std::string& a, const std::string& b);     // a > b
std::vector<std::pair<std::string, std::string>> load_pins(const std::string& path);   // (version, sha256 hex)

// "verified", or "unverified" when neither allowed_signers nor pinned_digests is configured. Throws UpdateError on a failed check.
std::string verify_bundle(const std::string& bundle, const std::string& version, const std::string& sig, const UpdateConfig& cfg);

// Extracts regular files and directories only; rejects links, devices, absolute or ".." names, oversized members.
void extract_tar(const std::string& tar_path, const std::string& dest);
struct BundleFile { std::string name, data; bool exec = false; };
void write_bundle(const std::string& out, const std::vector<BundleFile>& files);   // ustar, top-level names only

void selftest_tree(const std::string& tree);                          // runs TREE/farmd selftest in a clean environment
std::string install_release(const UpdateConfig& cfg, const std::string& bundle, const std::string& version);   // returns previous version or ""
void mark_healthy(const std::string& root);

struct UpdateState {
  std::string pending, previous, rolled_back;
  int attempts = 0;
  std::vector<std::string> failed;
};
UpdateState read_state(const std::string& root);
void write_state(const std::string& root, const UpdateState& st);

class Updater {
 public:
  Updater(const UpdateConfig& cfg, Farm* farm, std::string running_version) : cfg_(cfg), farm_(farm), version_(std::move(running_version)) {}
  bool enabled() const { return !cfg_.install_root.empty(); }
  Json state();
  Json check_now();                                                   // pull: latest.json, bundle, signature from cfg.url
  // now=true installs at once even with tasks running (a rolling restart that keeps a build going); refused unless the farm keeps its tasks
  // across a restart (shutdown_tasks=keep), because farmd re-adopts them. Without it the install waits for the node to be idle.
  Json push(const std::string& data, const std::string& version, const std::string& sig_b64, bool now = false);
  void tick();                                                        // call about once a second: auto-pull, install when idle, mark healthy
  bool restart_requested() const { return restart_.load(); }
  std::atomic<long long> installs_{0}, installs_now_{0};      // for metrics: releases installed by this process, and those applied with tasks running

 private:
  Json maybe_install_locked(Json res);
  std::string fetch(const std::string& name, const std::string& dest);
  UpdateConfig cfg_;
  Farm* farm_;
  std::string version_;
  std::mutex mu_;
  std::string pending_version_, pending_bundle_;
  bool pending_now_ = false;
  Json last_ = Json::object();
  std::atomic<bool> restart_{false};
  double next_check_ = 0, started_ = 0;
  bool healthy_marked_ = false;
};

}  // namespace farmd
