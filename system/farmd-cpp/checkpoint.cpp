// SPDX-License-Identifier: BSD-2-Clause
#include "checkpoint.hpp"

#include <cstdio>

namespace farmd {
namespace {
std::string epoch_name(long long e) {
  char b[32];
  snprintf(b, sizeof b, "%012lld", e < 0 ? 0 : e);
  return b;
}
}  // namespace

bool S3Sink::put(const std::string& key, long long epoch, const std::string& body, std::string* err) {
  if (!store_.put("jobs/" + key + "/" + epoch_name(epoch) + ".json", body, err)) return false;
  auto it = last_.find(key);
  if (it != last_.end() && it->second < epoch) {
    std::string ignore;
    store_.del("jobs/" + key + "/" + epoch_name(it->second) + ".json", &ignore);   // best effort: load() picks the highest epoch anyway
  }
  if (it == last_.end() || it->second < epoch) last_[key] = epoch;
  return true;
}

bool S3Sink::load(std::vector<std::string>* bodies, std::string* err) {
  std::vector<std::string> keys;
  if (!store_.list("jobs/", &keys, err)) return false;
  std::map<std::string, std::string> best;   // job key -> highest-epoch object name
  for (const auto& k : keys) {                // jobs/KEY/EPOCH.json
    size_t a = k.find('/'), b = k.rfind('/');
    if (a == std::string::npos || b == a) continue;
    std::string job = k.substr(a + 1, b - a - 1);
    auto it = best.find(job);
    if (it == best.end() || k > it->second) best[job] = k;   // fixed-width epoch: string order is numeric order
  }
  bool ok = true;
  for (const auto& kv : best) {
    std::string body;
    bool found = false;
    if (!store_.get(kv.second, &body, &found, err)) { ok = false; continue; }
    if (found) bodies->push_back(body);
  }
  return ok;
}

}  // namespace farmd
