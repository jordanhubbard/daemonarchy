"""Ed25519 signature verification (RFC 8032), pure Python, public keys only.

The installer verifies sets and store paths against public keys and so needs no signing code and holds no secret;
the standard library has no Ed25519. This is the RFC's reference algorithm (``verify``); it takes a few milliseconds
per signature, which is fine for the hundreds of signatures of an install. The point arithmetic is exposed
(``scalar_base``, ``encode_point``, ``H``) so that tests can sign with a throwaway key; nothing here reads a file.
"""
import hashlib

P = 2 ** 255 - 19
Q = 2 ** 252 + 27742317777372353535851937790883648493
D = -121665 * pow(121666, P - 2, P) % P
I = pow(2, (P - 1) // 4, P)


def H(m):
    return hashlib.sha512(m).digest()


def _inv(x):
    return pow(x, P - 2, P)


def _recover_x(y, sign):
    if y >= P:
        return None
    x2 = (y * y - 1) * _inv(D * y * y + 1) % P
    if x2 == 0:
        return None if sign else 0
    x = pow(x2, (P + 3) // 8, P)
    if (x * x - x2) % P:
        x = x * I % P
    if (x * x - x2) % P:
        return None
    if (x & 1) != sign:
        x = P - x
    return x


G_Y = 4 * _inv(5) % P
G_X = _recover_x(G_Y, 0)
G = (G_X, G_Y, 1, G_X * G_Y % P)


def _add(a, b):
    A, B = (a[1] - a[0]) * (b[1] - b[0]) % P, (a[1] + a[0]) * (b[1] + b[0]) % P
    C, Dd = 2 * a[3] * b[3] * D % P, 2 * a[2] * b[2] % P
    E, F, G_, H_ = B - A, Dd - C, Dd + C, B + A
    return (E * F % P, G_ * H_ % P, F * G_ % P, E * H_ % P)


def _mul(s, point):
    r = (0, 1, 1, 0)
    while s:
        if s & 1:
            r = _add(r, point)
        point = _add(point, point)
        s >>= 1
    return r


def _eq(a, b):
    return (a[0] * b[2] - b[0] * a[2]) % P == 0 and (a[1] * b[2] - b[1] * a[2]) % P == 0


def encode_point(pt):
    zi = _inv(pt[2])
    x, y = pt[0] * zi % P, pt[1] * zi % P
    return (y | ((x & 1) << 255)).to_bytes(32, "little")


def decode_point(s):
    if len(s) != 32:
        return None
    y = int.from_bytes(s, "little")
    sign, y = y >> 255, y & ((1 << 255) - 1)
    x = _recover_x(y, sign)
    return None if x is None else (x, y, 1, x * y % P)


def scalar_base(a):
    return _mul(a, G)


def verify(public, message, signature):
    """True if ``signature`` (64 bytes) is a valid Ed25519 signature of ``message`` under ``public`` (32 bytes)."""
    if len(public) != 32 or len(signature) != 64:
        return False
    A, R = decode_point(public), decode_point(signature[:32])
    s = int.from_bytes(signature[32:], "little")
    if A is None or R is None or s >= Q:
        return False
    h = int.from_bytes(H(signature[:32] + public + message), "little") % Q
    return _eq(_mul(s, G), _add(R, _mul(h, A)))
