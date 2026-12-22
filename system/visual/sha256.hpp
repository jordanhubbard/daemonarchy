// SPDX-License-Identifier: BSD-2-Clause
#pragma once
#include <string>

namespace davisual_util {
std::string sha256_hex(const std::string& data);
std::string sha256_file_hex(const std::string& path, bool* ok);
bool ct_equal(const std::string& a, const std::string& b);  // constant-time for equal lengths
}  // namespace davisual_util
