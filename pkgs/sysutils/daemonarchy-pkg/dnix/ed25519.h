// Ed25519 signature verification (RFC 8032), public keys only. Not constant time: it only ever handles public data.
#pragma once
#include <cstddef>
#include <cstdint>

namespace dnix {

// True if sig (64 bytes) is a valid signature of msg under pub (32 bytes).
bool ed25519_verify(const uint8_t pub[32], const uint8_t *msg, size_t len, const uint8_t sig[64]);

}  // namespace dnix
