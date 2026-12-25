// Ed25519 (RFC 8032): verification, and signing for the builder tools. Not constant time: use it for public data and throwaway keys only (the end-to-end
// harness signs its test sets with a key made for the run); a release key is never held by this code.
#pragma once
#include <cstddef>
#include <cstdint>

namespace dnix {

// True if sig (64 bytes) is a valid signature of msg under pub (32 bytes).
bool ed25519_verify(const uint8_t pub[32], const uint8_t *msg, size_t len, const uint8_t sig[64]);

// The signature (64 bytes) of msg under the key of `seed` (32 bytes); pub (32 bytes) receives the public key.
void ed25519_sign(const uint8_t seed[32], const uint8_t *msg, size_t len, uint8_t pub[32], uint8_t sig[64]);

}  // namespace dnix
