// SPDX-License-Identifier: BSD-2-Clause
#pragma once
#include <cstddef>
#include <string>

namespace farmd {
// Incremental hasher: a body that is not held in memory (a shard being downloaded) is hashed as it passes.
class Sha256 {
 public:
  Sha256();
  ~Sha256();
  Sha256(const Sha256&) = delete;
  Sha256& operator=(const Sha256&) = delete;
  void update(const void* data, size_t n);
  std::string finish_hex();   // once
 private:
  struct Impl;
  Impl* impl_;
};
std::string sha256_hex(const std::string& data);
// Raw 32-byte digest and HMAC-SHA256 (raw 32 bytes), for request signing.
std::string sha256_bin(const std::string& data);
std::string hmac_sha256(const std::string& key, const std::string& msg);
std::string hex_of(const std::string& raw);
std::string sha256_file_hex(const std::string& path, bool* ok);
bool ct_equal(const std::string& a, const std::string& b);  // constant-time for equal lengths
}  // namespace farmd
