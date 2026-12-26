#include "ed25519.h"

#include <cstring>

#include "hash.h"

namespace dnix {
namespace {

typedef unsigned __int128 u128;

// 256-bit unsigned integers, four little-endian 64-bit limbs.
struct U {
  uint64_t v[4];
};

const U P = {{0xffffffffffffffedULL, 0xffffffffffffffffULL, 0xffffffffffffffffULL, 0x7fffffffffffffffULL}};
const U Q = {{0x5812631a5cf5d3edULL, 0x14def9dea2f79cd6ULL, 0, 0x1000000000000000ULL}};

U small(uint64_t x) { return U{{x, 0, 0, 0}}; }
bool is_zero(const U &a) { return !(a.v[0] | a.v[1] | a.v[2] | a.v[3]); }
bool eq(const U &a, const U &b) { return !memcmp(a.v, b.v, sizeof a.v); }
bool geq(const U &a, const U &b) {
  for (int i = 3; i >= 0; i--) {
    if (a.v[i] != b.v[i]) return a.v[i] > b.v[i];
  }
  return true;
}
// a + b, carry out of bit 256 returned.
uint64_t add_raw(const U &a, const U &b, U *r) {
  u128 c = 0;
  for (int i = 0; i < 4; i++) {
    c += (u128)a.v[i] + b.v[i];
    r->v[i] = (uint64_t)c;
    c >>= 64;
  }
  return (uint64_t)c;
}
// a - b, borrow out returned.
uint64_t sub_raw(const U &a, const U &b, U *r) {
  uint64_t borrow = 0;
  for (int i = 0; i < 4; i++) {
    u128 d = (u128)a.v[i] - b.v[i] - borrow;
    r->v[i] = (uint64_t)d;
    borrow = (uint64_t)(d >> 64) & 1;
  }
  return borrow;
}

// Field arithmetic modulo p = 2^255 - 19; every value is kept below p.
U fadd(const U &a, const U &b) {
  U r;
  uint64_t c = add_raw(a, b, &r);
  if (c || geq(r, P)) sub_raw(r, P, &r);
  return r;
}
U fsub(const U &a, const U &b) {
  U r;
  if (sub_raw(a, b, &r)) add_raw(r, P, &r);
  return r;
}
U fmul(const U &a, const U &b) {
  uint64_t t[8] = {0};
  for (int i = 0; i < 4; i++) {
    u128 c = 0;
    for (int j = 0; j < 4; j++) {
      c += (u128)a.v[i] * b.v[j] + t[i + j];
      t[i + j] = (uint64_t)c;
      c >>= 64;
    }
    t[i + 4] = (uint64_t)c;
  }
  // 2^256 = 38 (mod p): fold the high half into the low half, twice
  uint64_t r[5];
  u128 c = 0;
  for (int i = 0; i < 4; i++) {
    c += (u128)t[i] + (u128)t[i + 4] * 38;
    r[i] = (uint64_t)c;
    c >>= 64;
  }
  r[4] = (uint64_t)c;
  c = (u128)r[4] * 38;
  U out;
  for (int i = 0; i < 4; i++) {
    c += r[i];
    out.v[i] = (uint64_t)c;
    c >>= 64;
  }
  if (c) {                                   // one more carry: add 38 again (cannot carry out twice)
    u128 d = 38;
    for (int i = 0; i < 4; i++) {
      d += out.v[i];
      out.v[i] = (uint64_t)d;
      d >>= 64;
    }
  }
  while (geq(out, P)) sub_raw(out, P, &out);
  return out;
}
U fpow(U base, const U &e) {
  U r = small(1);
  for (int i = 0; i < 256; i++) {
    if (e.v[i / 64] >> (i % 64) & 1) r = fmul(r, base);
    base = fmul(base, base);
  }
  return r;
}
U shr(const U &a, int n) {                    // n in 1..63
  U r;
  for (int i = 0; i < 4; i++) r.v[i] = a.v[i] >> n | (i < 3 ? a.v[i + 1] << (64 - n) : 0);
  return r;
}

struct Consts {
  U exp_inv, exp_sqrt, exp_i, d, i;
  Consts() {
    U t;
    sub_raw(P, small(2), &exp_inv);                       // p - 2
    add_raw(P, small(3), &t);
    exp_sqrt = shr(t, 3);                                 // (p + 3) / 8
    sub_raw(P, small(1), &t);
    exp_i = shr(shr(t, 1), 1);                            // (p - 1) / 4
    i = fpow(small(2), exp_i);
    U inv = fpow(small(121666), exp_inv);
    U m = fmul(small(121665), inv);
    d = fsub(small(0), m);                                // -121665 / 121666
  }
};
const Consts &C() {
  static const Consts c;
  return c;
}
U finv(const U &a) { return fpow(a, C().exp_inv); }

// Points in extended coordinates (X, Y, Z, T), as in RFC 8032's reference code.
struct Pt {
  U x, y, z, t;
};

Pt padd(const Pt &a, const Pt &b) {
  U A = fmul(fsub(a.y, a.x), fsub(b.y, b.x)), B = fmul(fadd(a.y, a.x), fadd(b.y, b.x));
  U Cc = fmul(fmul(fmul(small(2), a.t), b.t), C().d), D = fmul(fmul(small(2), a.z), b.z);
  U E = fsub(B, A), F = fsub(D, Cc), G = fadd(D, Cc), H = fadd(B, A);
  return Pt{fmul(E, F), fmul(G, H), fmul(F, G), fmul(E, H)};
}
Pt pmul(const U &s, Pt p) {
  Pt r{small(0), small(1), small(1), small(0)};
  for (int i = 0; i < 256; i++) {
    if (s.v[i / 64] >> (i % 64) & 1) r = padd(r, p);
    p = padd(p, p);
  }
  return r;
}
bool peq(const Pt &a, const Pt &b) {
  return is_zero(fsub(fmul(a.x, b.z), fmul(b.x, a.z))) && is_zero(fsub(fmul(a.y, b.z), fmul(b.y, a.z)));
}
bool recover_x(const U &y, int sign, U *x) {
  if (geq(y, P)) return false;
  U yy = fmul(y, y);
  U x2 = fmul(fsub(yy, small(1)), finv(fadd(fmul(C().d, yy), small(1))));
  if (is_zero(x2)) {
    if (sign) return false;
    *x = small(0);
    return true;
  }
  U r = fpow(x2, C().exp_sqrt);
  if (!eq(fmul(r, r), x2)) r = fmul(r, C().i);
  if (!eq(fmul(r, r), x2)) return false;
  if ((int)(r.v[0] & 1) != sign) r = fsub(small(0), r);
  *x = r;
  return true;
}
bool decode(const uint8_t s[32], Pt *out) {
  U y;
  for (int i = 0; i < 4; i++) {
    y.v[i] = 0;
    for (int j = 7; j >= 0; j--) y.v[i] = y.v[i] << 8 | s[8 * i + j];
  }
  int sign = (int)(y.v[3] >> 63);
  y.v[3] &= 0x7fffffffffffffffULL;
  U x;
  if (!recover_x(y, sign, &x)) return false;
  *out = Pt{x, y, small(1), fmul(x, y)};
  return true;
}

U base_y() { return fmul(small(4), finv(small(5))); }

// 512-bit little-endian hash mod q, bit by bit.
U mod_q(const uint8_t h[64]) {
  U r = small(0);
  for (int bit = 511; bit >= 0; bit--) {
    uint64_t carry = r.v[3] >> 63;
    for (int i = 3; i > 0; i--) r.v[i] = r.v[i] << 1 | r.v[i - 1] >> 63;
    r.v[0] = r.v[0] << 1 | (uint64_t)(h[bit / 8] >> (bit % 8) & 1);
    if (carry || geq(r, Q)) sub_raw(r, Q, &r);
  }
  return r;
}


void encode_pt(const Pt &p, uint8_t out[32]) {
  U zi = finv(p.z), x = fmul(p.x, zi), y = fmul(p.y, zi);
  for (int i = 0; i < 4; i++) for (int j = 0; j < 8; j++) out[8 * i + j] = (uint8_t)(y.v[i] >> (8 * j));
  out[31] = (uint8_t)((out[31] & 0x7f) | ((x.v[0] & 1) << 7));
}
Pt base_point() {
  U gy = base_y(), gx;
  recover_x(gy, 0, &gx);
  return Pt{gx, gy, small(1), fmul(gx, gy)};
}
U add_q(const U &a, const U &b) {   // a, b < q
  U r;
  uint64_t c = add_raw(a, b, &r);
  if (c || geq(r, Q)) sub_raw(r, Q, &r);
  return r;
}
U mul_q(const U &a, const U &b) {   // a * b mod q, double and add
  U r = small(0), t = b;
  for (int i = 0; i < 256; i++) {
    if (a.v[i / 64] >> (i % 64) & 1) r = add_q(r, t);
    t = add_q(t, t);
  }
  return r;
}
U from_le(const uint8_t *s) {
  U y;
  for (int i = 0; i < 4; i++) { y.v[i] = 0; for (int j = 7; j >= 0; j--) y.v[i] = y.v[i] << 8 | s[8 * i + j]; }
  return y;
}
void to_le(const U &x, uint8_t *out) { for (int i = 0; i < 4; i++) for (int j = 0; j < 8; j++) out[8 * i + j] = (uint8_t)(x.v[i] >> (8 * j)); }

}  // namespace

bool ed25519_verify(const uint8_t pub[32], const uint8_t *msg, size_t len, const uint8_t sig[64]) {
  Pt A, R, G;
  if (!decode(pub, &A) || !decode(sig, &R)) return false;
  U s;
  for (int i = 0; i < 4; i++) {
    s.v[i] = 0;
    for (int j = 7; j >= 0; j--) s.v[i] = s.v[i] << 8 | sig[32 + 8 * i + j];
  }
  if (geq(s, Q)) return false;
  U gy = base_y(), gx;
  if (!recover_x(gy, 0, &gx)) return false;
  G = Pt{gx, gy, small(1), fmul(gx, gy)};
  Bytes buf(sig, sig + 32);
  buf.insert(buf.end(), pub, pub + 32);
  buf.insert(buf.end(), msg, msg + len);
  auto digest = sha512(buf.data(), buf.size());
  U h = mod_q(digest.data());
  return peq(pmul(s, G), padd(R, pmul(h, A)));
}

void ed25519_sign(const uint8_t seed[32], const uint8_t *msg, size_t len, uint8_t pub[32], uint8_t sig[64]) {
  auto h = sha512(seed, 32);
  uint8_t ab[32];
  memcpy(ab, h.data(), 32);
  ab[0] &= 248; ab[31] &= 127; ab[31] |= 64;                    // the clamped scalar (a < 2^255, reduced mod q below)
  uint8_t wide[64] = {0};
  memcpy(wide, ab, 32);
  U a = mod_q(wide);
  Pt G = base_point();
  uint8_t A[32], Rb[32];
  encode_pt(pmul(from_le(ab), G), A);                           // the public point uses the unreduced scalar: the same point, the group order divides q * cofactor
  Bytes rin(h.begin() + 32, h.end());
  rin.insert(rin.end(), msg, msg + len);
  auto rh = sha512(rin.data(), rin.size());
  U r = mod_q(rh.data());
  encode_pt(pmul(r, G), Rb);
  Bytes kin(Rb, Rb + 32);
  kin.insert(kin.end(), A, A + 32);
  kin.insert(kin.end(), msg, msg + len);
  auto kh = sha512(kin.data(), kin.size());
  U k = mod_q(kh.data());
  U s = add_q(r, mul_q(k, a));
  memcpy(pub, A, 32);
  memcpy(sig, Rb, 32);
  to_le(s, sig + 32);
}

}  // namespace dnix
