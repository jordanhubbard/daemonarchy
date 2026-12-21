"""Signature policy of the installer: what counts as a signed set and a signed store path. Public keys only.

Keys and signatures use Nix's textual form: a key is ``name:base64(32-byte Ed25519 public key)``, a signature is
``name:base64(64 bytes)``.

* A **store path** is signed as in Nix: the signature covers the path-info fingerprint
  ``1;<store path>;<narHash>;<narSize>;<references>`` (``dist.fingerprint``), so a stock Nix accepts the same signature.
* A **set manifest** is signed over ``daemonarchy-dist-set/1 <set digest>`` (ASCII). PROVISIONAL: SIGN-001 has not fixed
  the set-signature message; this is the installer's proposal and changes only this module and the signer.

A signature counts only if its key name is one of the trusted keys *and* verifies under that key's bytes. An unknown key
name, a malformed signature or a wrong key never counts. The installer never holds or reads a private key.
"""
import base64
import binascii

from . import ed25519

SET_MESSAGE = "daemonarchy-dist-set/1 %s"


class KeyError_(ValueError):
    pass


def parse_key(text):
    name, sep, b64 = text.partition(":")
    if not sep or not name:
        raise KeyError_("a key is name:base64")
    try:
        raw = base64.b64decode(b64, validate=True)
    except (binascii.Error, ValueError):
        raise KeyError_("%s: not base64" % name)
    if len(raw) != 32:
        raise KeyError_("%s: an Ed25519 public key is 32 bytes, this is %d" % (name, len(raw)))
    return name, raw


def trusted_keys(texts):
    """``{name: public bytes}`` from the configuration's trusted_keys."""
    out = {}
    for t in texts:
        name, raw = parse_key(t)
        out[name] = raw
    return out


def _signature_ok(keys, signature, message):
    name, sep, b64 = signature.partition(":")
    pub = keys.get(name)
    if not sep or pub is None:
        return False
    try:
        raw = base64.b64decode(b64, validate=True)
    except (binascii.Error, ValueError):
        return False
    return ed25519.verify(pub, message, raw)


def any_valid(keys, signatures, message):
    return any(_signature_ok(keys, s, message) for s in signatures if isinstance(s, str))


def path_signature_hook(texts):
    """A ``signature_hook`` for ``dist.unpack``: accepts a path whose fingerprint carries a valid trusted signature."""
    keys = trusted_keys(texts)
    return lambda fingerprint, signatures: any_valid(keys, signatures, fingerprint.encode())


def set_signature_status(set_manifest, digest, texts, allow_unsigned_dev=False):
    """``"verified"``, ``"unsigned-dev"`` (no valid signature, development allowed) or ``"unverified"``."""
    keys = trusted_keys(texts)
    if any_valid(keys, set_manifest.get("signatures", []), (SET_MESSAGE % digest).encode()):
        return "verified"
    return "unsigned-dev" if allow_unsigned_dev else "unverified"
