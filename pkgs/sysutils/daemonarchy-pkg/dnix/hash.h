// SHA-256 and SHA-512 (FIPS 180-4) and the small encodings the distribution format uses. No dependencies.
#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace dnix {

using Bytes = std::vector<uint8_t>;

class Sha256 {
 public:
  Sha256();
  void update(const void *data, size_t len);
  std::array<uint8_t, 32> finish();

 private:
  void block(const uint8_t *p);
  uint32_t h_[8];
  uint8_t buf_[64];
  size_t fill_ = 0;
  uint64_t total_ = 0;
};

std::array<uint8_t, 32> sha256(const void *data, size_t len);
std::array<uint8_t, 64> sha512(const void *data, size_t len);

std::string hex(const uint8_t *p, size_t n);
inline std::string hex(const std::array<uint8_t, 32> &a) { return hex(a.data(), a.size()); }
// Nix's base32 of a hash (its own alphabet, least significant bits first).
std::string nix32(const uint8_t *p, size_t n);
// base64 (standard alphabet, padding required); false when the text is not valid base64.
bool base64_decode(const std::string &text, Bytes *out);

}  // namespace dnix
