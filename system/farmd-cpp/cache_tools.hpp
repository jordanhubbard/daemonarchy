// SPDX-License-Identifier: BSD-2-Clause
// Two small tools for the shared Bazel cache: a TCP relay (`farmctl cache relay`) and a throwaway HTTP cache (`farmctl cache serve`).
#pragma once
#include <atomic>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#include "http.hpp"

namespace farmd {

// TCP relay so the FreeBSD VMs of a worker host reach the shared Bazel cache. A VM on QEMU user networking sees its host as
// 10.0.2.2, so the host listens on its loopback (default 127.0.0.1:9200) and forwards every connection to the cache server. A dumb
// byte pipe: no caching, no authentication, nothing logged but errors.
class CacheRelay {
 public:
  CacheRelay(std::string dest_host, int dest_port) : host_(std::move(dest_host)), port_(dest_port) {}
  ~CacheRelay() { stop(); }
  bool listen(const std::string& bind_host, int port, std::string* err);   // port 0 picks one
  int port() const { return lport_; }
  void start();                                                           // accept loop in a background thread
  void stop();

 private:
  void handle(int client);
  std::string host_;
  int port_, lport_ = 0, fd_ = -1;
  std::atomic<bool> stop_{false};
  std::atomic<int> active_{0};
  std::thread th_;
};

// A Bazel HTTP remote cache in a directory: GET/HEAD/PUT /ac/<sha256> and /cas/<sha256>. A cas upload must hash to its name.
// Unauthenticated, plain HTTP: for a trial on a trusted network.
Response cache_handle(const std::string& root, const Request& rq);

// farmctl cache relay|serve ARGS (after the subcommand). Runs until SIGINT or SIGTERM.
int cache_main(const std::string& sub, const std::vector<std::string>& args);

}  // namespace farmd
