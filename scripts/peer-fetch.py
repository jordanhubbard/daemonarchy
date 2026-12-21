#!/usr/bin/env python3
"""Fetch content by digest from LAN peers, then the origin; return only verified bytes (CACHE-001, phase 1).

Trust rests on the digest, not on the peer. The caller gets the digest from a catalogue it has already
verified against the pinned key. A peer is only a transport: whatever it returns is hashed and compared, and
a peer that is slow, unreachable or wrong is skipped for the rest of the run. The origin is the last resort
and is checked the same way. No peer can change what is returned, only how long it takes, and the time
spent on peers is bounded, so a bad neighbour never makes a fetch much slower than going straight to the origin.

This module does no discovery: peers arrive as base URLs (``http://host:port``) from the caller.
Design: docs/roadmap/package-cache-design.md.
"""
import hashlib
import re
import time
import urllib.error
import urllib.request

FAMILY = re.compile(r"[A-Za-z0-9][A-Za-z0-9._-]{0,127}\Z")
DIGEST = re.compile(r"[0-9a-f]{64}\Z")
CHUNK = 1 << 16


class FetchError(Exception):
    """Neither a peer nor the origin returned bytes matching the digest."""

    def __init__(self, message, dropped):
        super().__init__(message)
        self.dropped = dropped


class Result:
    def __init__(self, data, source, dropped):
        self.data, self.source, self.dropped = data, source, dropped   # dropped: [(base, reason)]


def read_url(url, timeout, limit, deadline):
    """Read one URL to the end, never past ``limit`` bytes or the wall-clock ``deadline``; return (bytes, reason).

    Nothing is checked about the content: the caller verifies it (``_get`` against a SHA-256, the DIST-001 reader against
    its manifests and the digest of what a chunk decompresses to)."""
    try:
        with urllib.request.urlopen(url, timeout=timeout) as response:
            if response.status != 200:
                return None, f"HTTP {response.status}"
            out = bytearray()
            while True:
                if time.monotonic() > deadline:
                    return None, "too slow"
                block = response.read1(CHUNK)
                if not block:
                    break
                out += block
                if len(out) > limit:
                    return None, f"more than {limit} bytes"
    except urllib.error.HTTPError as error:
        return None, f"HTTP {error.code}"
    except (OSError, ValueError) as error:       # refused, unreachable, timed out, reset, bad URL
        return None, type(error).__name__
    return bytes(out), None


def _get(base, family, digest, timeout, limit, deadline, verify=None):
    """``read_url`` of ``base/family/digest``; the bytes must hash to ``digest`` unless ``verify`` is given.

    ``verify(bytes)`` returns true or raises; it is for objects named by the digest of what they decompress to."""
    data, reason = read_url(f"{base.rstrip('/')}/{family}/{digest}", timeout, limit, deadline)
    if data is None:
        return None, reason
    try:
        good = verify(data) if verify is not None else hashlib.sha256(data).hexdigest() == digest
    except Exception:                                # a damaged or hostile body: any failure is a mismatch
        good = False
    return (data, None) if good else (None, "digest mismatch")


def fetch(family, digest, peers, origin, *, timeout=3.0, peer_budget=6.0, origin_timeout=60.0,
          limit=1 << 31, skip=None, verify=None):
    """Return a Result with bytes whose SHA-256 is ``digest``; raise FetchError when nothing matches.

    ``timeout`` is the socket timeout per peer request; ``peer_budget`` bounds all peer attempts together.
    ``skip`` is a set of peers already dropped in this run; it is updated, so callers can share it across fetches.
    ``verify`` replaces the SHA-256 check of the received bytes (see ``_get``); the digest is still validated.
    """
    if not FAMILY.match(family or ""):
        raise ValueError(f"bad family {family!r}")
    if not DIGEST.match(digest or ""):
        raise ValueError("the digest must be 64 lowercase hex characters (SHA-256)")
    skip = skip if skip is not None else set()
    dropped, started = [], time.monotonic()
    for peer in peers:
        if peer in skip:
            continue
        left = peer_budget - (time.monotonic() - started)
        if left <= 0:
            dropped.append((peer, "peer time budget used up"))
            break
        data, reason = _get(peer, family, digest, min(timeout, left), limit, started + peer_budget, verify)
        if data is not None:
            return Result(data, peer, dropped)
        skip.add(peer)
        dropped.append((peer, reason))
    data, reason = _get(origin, family, digest, origin_timeout, limit, time.monotonic() + origin_timeout, verify)
    if data is None:
        dropped.append((origin, reason))
        raise FetchError(f"no source returned {family}/{digest}", dropped)
    return Result(data, origin, dropped)
