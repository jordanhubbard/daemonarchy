// SPDX-License-Identifier: BSD-2-Clause
#pragma once
#include <string>

namespace farmd {
std::string sha256_hex(const std::string& data);
// Raw 32-byte digest and HMAC-SHA256 (raw 32 bytes), for request signing.
std::string sha256_bin(const std::string& data);
std::string hmac_sha256(const std::string& key, const std::string& msg);
std::string hex_of(const std::string& raw);
std::string sha256_file_hex(const std::string& path, bool* ok);
bool ct_equal(const std::string& a, const std::string& b);  // constant-time for equal lengths
}  // namespace farmd
