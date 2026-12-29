// SPDX-License-Identifier: BSD-2-Clause
// Small tools for the shared Bazel cache: a TCP relay (`farmctl cache relay`), a throwaway HTTP cache (`farmctl cache serve`, optionally reading
// through to a read-only upstream cache) and a read-only HTTP proxy (`farmctl cache proxy`). The last two are what cloud workers use
// (docs/roadmap/cloud-cache.md): the release cache can be read from the cloud but never written.
#pragma once
#include <atomic>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "http.hpp"
#include "s3.hpp"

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

// Counters of one cache tool, served as JSON on GET /_stats. Bytes are response body bytes.
struct CacheStats {
  std::atomic<unsigned long long> hits{0};            // answered from the local directory
  std::atomic<unsigned long long> upstream_hits{0};   // local miss, found upstream (and stored locally by `serve`)
  std::atomic<unsigned long long> misses{0};          // not found anywhere
  std::atomic<unsigned long long> puts{0};            // accepted local writes
  std::atomic<unsigned long long> rejected{0};        // write methods refused by a read-only tool
  std::atomic<unsigned long long> upstream_errors{0}; // upstream unreachable or a bad answer (counted as a miss)
  std::atomic<unsigned long long> bytes_local{0};     // body bytes sent from the local directory
  std::atomic<unsigned long long> bytes_upstream{0};  // body bytes fetched from upstream
  std::atomic<unsigned long long> s3_hits{0}, s3_puts{0}, s3_errors{0}, bytes_s3{0};   // the S3 tier: found there, stored there, failed, body bytes read from it
  std::string json() const;
};

// A bucket behind a local cache (the cloud cache's durable tier). With `iam_role` the credentials are the EC2 instance role's temporary ones from IMDSv2,
// fetched when needed and renewed before they expire; nothing is stored. Thread safe.
class S3Tier {
 public:
  S3Tier(S3Options o, bool iam_role) : o_(std::move(o)), iam_(iam_role) {}
  bool get(const std::string& key, std::string* body, bool* found, std::string* err);
  bool put(const std::string& key, const std::string& body, std::string* err);
  bool probe(std::string* err);   // one signed list of the bucket: the credentials and the bucket policy work
 private:
  bool store(S3Store* out, std::string* err);
  std::mutex mu_;
  S3Options o_;
  bool iam_;
  long long expires_ = 0;
};

// The same cache with a read-through upstream: a GET/HEAD that misses locally is fetched from `upstream` ("http://host:port") with GET only,
// checked (a cas blob must hash to its name) and stored locally. The upstream is never written. An empty `upstream` is plain cache_handle.
// `stats` may be null.
Response cache_handle_through(const std::string& root, const std::string& upstream, CacheStats* stats, const Request& rq);

// Read-only proxy: GET and HEAD of /ac/<sha256> and /cas/<sha256> are forwarded to `upstream`; every other method answers 405 (Allow: GET, HEAD)
// without touching the upstream, so a client behind it can never write to or delete from the cache in front. No local storage.
// Local directory first, then the S3 tier (a hit is stored locally), then the read-only upstream (a hit is stored locally and in the S3 tier); a PUT goes to the
// directory and the S3 tier. `s3` and `upstream` may be empty/null.
Response cache_handle_tiered(const std::string& root, const std::string& upstream, S3Tier* s3, CacheStats* stats, const Request& rq);

Response cache_proxy_handle(const std::string& upstream, CacheStats* stats, const Request& rq);

// farmctl cache relay|serve ARGS (after the subcommand). Runs until SIGINT or SIGTERM.
int cache_main(const std::string& sub, const std::vector<std::string>& args);

}  // namespace farmd
