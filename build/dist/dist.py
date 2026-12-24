#!/usr/bin/env python3
"""Daemonarchy 1.7 distribution format (DIST-001): chunker, manifest writer, chunk store, reader and verifier.

A distribution is a set manifest over per-store-path manifests. A store path is serialised as a Nix NAR,
cut by content-defined chunking (FastCDC with a 64-bit gear hash, normalized chunking) and each chunk is
stored zstd-compressed under the SHA-256 of its UNCOMPRESSED bytes. Design: docs/roadmap/distribution-format.md.

Store layout (identical on a directory, S3, an HTTP server or a peer)::

    chunks/<aa>/<sha256>.zst      one chunk; <aa> is the first two hex digits of the digest
    paths/<sha256>.json           path manifest; the digest covers the canonical body without "signatures"
    sets/<sha256>.json            set manifest; its digest is the distribution's identity

Verbs (``python3 dist.py VERB --help`` for the options)::

    pack    PATH...  --out DIR --name N --version V   NAR + chunk each store path, write manifests, print the set digest
    unpack  DIGEST   --from SRC... --target DIR        rebuild every path of the set that is not in DIR yet
    verify  DIGEST   --from SRC...                     fetch and check everything, write nothing
    stat    DIGEST   --from SRC...                     sizes and chunk counts of a set;  stat --tree PATH  chunks a tree

A SRC is a directory or an http(s) base URL; several are tried in order, per object, and every object is
checked (chunk SHA-256, path narHash/narSize, manifest digest) whichever source delivered it.

This module signs nothing and reads no key. Signatures are carried as a list of Nix-style strings
("keyname:base64") added at the remote-signing step (SIGN-001); verification is an optional caller hook.
Standard library only; zstd comes from ``compression.zstd`` (Python 3.14), ``zstandard`` or the ``zstd`` command;
numpy, when present, only speeds up the chunker and produces identical cut points.
"""
import argparse
import hashlib
import json
import os
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import threading
import time
import urllib.error
import urllib.request

FORMAT = "daemonarchy-dist/1"
DEFAULT_PARAMS = {"min": 256 << 10, "avg": 1 << 20, "max": 4 << 20}
WINDOW = 64
BLOCK = 1 << 20
NIX32 = "0123456789abcdfghijklmnpqrsvwxyz"
STORE_NAME = re.compile(r"[%s]{32}-[A-Za-z0-9+._?=-]+\Z" % NIX32)
HASH_RE = re.compile(rb"[%s]{32}" % NIX32.encode())
DIGEST = re.compile(r"[0-9a-f]{64}\Z")


class DistError(Exception):
    """Anything that makes a distribution object unusable: corrupt, mismatched, missing or malformed."""


# ---------------------------------------------------------------- hashes and fingerprints

def sha256_hex(data):
    return hashlib.sha256(data).hexdigest()


def nix32(raw):
    """Nix's base32 encoding of a hash (its own alphabet, least significant bits first)."""
    out = []
    for i in range((len(raw) * 8 - 1) // 5, -1, -1):
        bit = i * 5
        byte, shift = divmod(bit, 8)
        value = raw[byte] >> shift
        if byte + 1 < len(raw):
            value |= raw[byte + 1] << (8 - shift)
        out.append(NIX32[value & 0x1F])
    return "".join(out)


def nar_hash_string(hexdigest):
    return "sha256:" + nix32(bytes.fromhex(hexdigest))


def fingerprint(store_path, nar_hash, nar_size, references):
    """The Nix path-info fingerprint that a signature covers: 1;path;narHash;narSize;ref,ref,..."""
    return "1;%s;%s;%d;%s" % (store_path, nar_hash, nar_size, ",".join(sorted(references)))


# ---------------------------------------------------------------- NAR writer

def _s(data):
    return struct.pack("<Q", len(data)) + data + b"\0" * (-len(data) % 8)


def nar_stream(path, block=BLOCK):
    """Yield the bytes of the Nix archive of ``path`` (a file, symlink or directory tree), deterministic and streamed."""
    yield _s(b"nix-archive-1")
    yield from _nar_node(os.fsencode(path), block)


def _nar_node(path, block):
    st = os.lstat(path)
    yield _s(b"(")
    yield _s(b"type")
    if os.path.islink(path):
        yield _s(b"symlink") + _s(b"target") + _s(os.readlink(path))
    elif os.path.isfile(path):
        yield _s(b"regular")
        if st.st_mode & 0o100:
            yield _s(b"executable") + _s(b"")
        yield _s(b"contents")
        yield struct.pack("<Q", st.st_size)
        left = st.st_size
        with open(path, "rb") as handle:
            while left:
                data = handle.read(min(block, left))
                if not data:
                    raise DistError("%r shrank while archiving" % path)
                left -= len(data)
                yield data
        yield b"\0" * (-st.st_size % 8)
    elif os.path.isdir(path):
        yield _s(b"directory")
        for name in sorted(os.listdir(path)):
            yield _s(b"entry") + _s(b"(") + _s(b"name") + _s(name) + _s(b"node")
            yield from _nar_node(os.path.join(path, name), block)
            yield _s(b")")
    else:
        raise DistError("%r is not a regular file, directory or symlink" % path)
    yield _s(b")")


# ---------------------------------------------------------------- NAR reader (restore)

class _Stream:
    """Pull-style reader over an iterator of byte blocks."""

    def __init__(self, blocks):
        self.blocks, self.buf, self.pos = iter(blocks), b"", 0

    def _fill(self):
        try:
            self.buf, self.pos = next(self.blocks), 0
        except StopIteration:
            raise DistError("truncated NAR") from None
        return bool(self.buf) or self._fill()

    def take(self, n):
        out = []
        while n:
            if self.pos >= len(self.buf):
                self._fill()
            part = self.buf[self.pos:self.pos + n]
            self.pos += len(part)
            n -= len(part)
            out.append(part)
        return b"".join(out)

    def spool(self, n, out):
        while n:
            if self.pos >= len(self.buf):
                self._fill()
            part = self.buf[self.pos:self.pos + n]
            self.pos += len(part)
            n -= len(part)
            out.write(part)

    def at_end(self):
        while self.pos >= len(self.buf):
            try:
                self.buf, self.pos = next(self.blocks), 0
            except StopIteration:
                return True
        return False

    def u64(self):
        return struct.unpack("<Q", self.take(8))[0]

    def string(self, limit=1 << 16):
        n = self.u64()
        if n > limit:
            raise DistError("NAR string of %d bytes" % n)
        data = self.take(n)
        self.padding(n)
        return data

    def padding(self, n):
        if self.take(-n % 8).strip(b"\0"):
            raise DistError("NAR padding is not zero")

    def expect(self, word):
        got = self.string()
        if got != word:
            raise DistError("NAR: expected %r, got %r" % (word, got[:40]))


def restore_nar(blocks, dest):
    """Parse a NAR from ``blocks``; with ``dest`` (a path that must not exist) also write it there, else only validate.

    Modes follow Nix: files 0444 or 0555, directories 0555 (set last), no other metadata."""
    stream = _Stream(blocks)
    stream.expect(b"nix-archive-1")
    dirs = []
    _restore_node(stream, dest, dirs)
    if not stream.at_end():
        raise DistError("data after the end of the NAR")
    for d in reversed(dirs):
        os.chmod(d, 0o555)


def _restore_node(stream, dest, dirs):
    stream.expect(b"(")
    stream.expect(b"type")
    kind = stream.string()
    if kind == b"symlink":
        stream.expect(b"target")
        target = stream.string(4096)
        if dest:
            os.symlink(target, dest)
    elif kind == b"regular":
        word = stream.string()
        executable = False
        if word == b"executable":
            stream.expect(b"")
            executable, word = True, stream.string()
        if word != b"contents":
            raise DistError("NAR: expected contents")
        size = stream.u64()
        if dest:
            with open(dest, "xb") as out:
                stream.spool(size, out)
            os.chmod(dest, 0o555 if executable else 0o444)
        else:
            stream.spool(size, _Null)
        stream.padding(size)
    elif kind == b"directory":
        if dest:
            os.mkdir(dest, 0o755)
            dirs.append(dest)
        previous = None
        while True:
            word = stream.string()
            if word == b")":
                return
            if word != b"entry":
                raise DistError("NAR: expected entry")
            stream.expect(b"(")
            stream.expect(b"name")
            name = stream.string(255)
            if not name or name in (b".", b"..") or b"/" in name or b"\0" in name:
                raise DistError("NAR: unsafe name %r" % name)
            if previous is not None and name <= previous:
                raise DistError("NAR: entries not strictly sorted")
            previous = name
            stream.expect(b"node")
            _restore_node(stream, os.path.join(dest, os.fsdecode(name)) if dest else None, dirs)
            stream.expect(b")")
    else:
        raise DistError("NAR: unknown node type %r" % kind)
    stream.expect(b")")


class _Null:
    @staticmethod
    def write(_data):
        pass


def force_remove(path):
    """Delete a tree whose directories are 0555, as unpack leaves them."""
    for root, dirs, _files in os.walk(path):
        os.chmod(root, 0o755)
        for d in dirs:
            if not os.path.islink(os.path.join(root, d)):
                os.chmod(os.path.join(root, d), 0o755)
    shutil.rmtree(path)


# ---------------------------------------------------------------- chunker (FastCDC, gear hash)

M64 = (1 << 64) - 1


def _gear_table():
    return [int.from_bytes(hashlib.sha256(b"daemonarchy-dist/1 gear " + bytes([i])).digest()[:8], "big") for i in range(256)]


GEAR = _gear_table()
_np = None
try:
    if not os.environ.get("DIST_NO_NUMPY"):
        import numpy as _np
        _GEAR_NP = _np.array(GEAR, dtype=_np.uint64)
except ImportError:
    _np = None


def check_params(p):
    lo, avg, hi = p["min"], p["avg"], p["max"]
    if not (WINDOW < lo < avg < hi) or avg & (avg - 1):
        raise ValueError("need %d < min < avg < max and a power-of-two avg, got %r" % (WINDOW, p))


def _masks(avg):
    bits = avg.bit_length() - 1                      # log2(avg); normalization level 2 as in FastCDC
    top = lambda n: ((1 << n) - 1) << (64 - n)       # high bits: they depend on the whole 64-byte window
    return top(bits + 2), top(bits - 2)


def find_cut_py(data, n, p, eof, masks=None):
    """Reference chunker: length of the next chunk of ``data[:n]`` (``n`` >= max, or the data ends: ``eof``).

    The hash at byte i is the sum over the 64 preceding bytes b of GEAR[b] << age, so a cut depends only on the
    64 bytes before it (and the position within the chunk); nothing is hashed before ``min``. Bytes before the
    average size use the stricter mask, later ones the looser (normalized chunking); ``max`` forces a cut."""
    lo, avg, hi = p["min"], p["avg"], p["max"]
    if n <= lo:
        return n
    limit = min(n, hi)
    ms, ml = masks or _masks(avg)
    h = 0
    g = GEAR
    for b in data[lo - WINDOW:lo]:
        h = ((h << 1) + g[b]) & M64
    i = lo
    for stop, mask in ((min(avg, limit), ms), (limit, ml)):
        while i < stop:
            h = ((h << 1) + g[data[i]]) & M64
            i += 1
            if not h & mask:
                return i
    return limit


def find_cut_np(data, n, p, eof, masks=None):
    """Same cuts as ``find_cut_py``, hashing 512 KiB segments with numpy (doubling gives all 64-byte windows at once)."""
    lo, avg, hi = p["min"], p["avg"], p["max"]
    if n <= lo:
        return n
    limit = min(n, hi)
    ms, ml = masks or _masks(avg)
    arr = _np.frombuffer(data, dtype=_np.uint8, count=n)
    start = lo
    while start < limit:
        stop = min(start + (512 << 10), limit)
        mask = ms
        if start >= avg:
            mask = ml
        elif stop > avg:
            stop = avg
        window = _GEAR_NP[arr[start - WINDOW + 1:stop]]
        step = 1
        while step < WINDOW:
            shifted = _np.zeros_like(window)
            shifted[step:] = window[:-step]
            window = window + (shifted << _np.uint64(step))
            step *= 2
        hits = _np.flatnonzero((window[WINDOW - 1:] & _np.uint64(mask)) == 0)
        if hits.size:
            return start + int(hits[0]) + 1
        start = stop
    return limit


def chunk_stream(blocks, params=None, fast=None):
    """Yield the content-defined chunks (bytes) of the concatenation of ``blocks``."""
    p = dict(params or DEFAULT_PARAMS)
    check_params(p)
    use_np = (_np is not None) if fast is None else (fast and _np is not None)
    find = find_cut_np if use_np else find_cut_py
    masks = _masks(p["avg"])
    buf = bytearray()
    for block in blocks:
        buf += block
        while len(buf) >= p["max"]:
            cut = find(buf, len(buf), p, False, masks)
            yield bytes(buf[:cut])
            del buf[:cut]
    while buf:
        cut = find(buf, len(buf), p, True, masks)
        yield bytes(buf[:cut])
        del buf[:cut]


# ---------------------------------------------------------------- zstd codec

class Zstd:
    """zstd frames through the best available implementation. The frame format is the same for all of them."""

    def __init__(self, level=3, prefer=None):
        self.level = level
        self.impl = None
        order = [prefer] if prefer else ["compression.zstd", "zstandard", "zstd-ctypes", "zstd-cli"]
        for name in order:
            try:
                getattr(self, "_init_" + name.replace(".", "_").replace("-", "_"))()
                self.impl = name
                return
            except (ImportError, OSError):
                continue
        raise DistError("no zstd available: need Python 3.14 compression.zstd, zstandard, libzstd/libprivatezstd or the zstd command")

    def _init_compression_zstd(self):
        from compression import zstd
        self._m = zstd
        self.compress = lambda raw: zstd.compress(raw, level=self.level)
        self.decompress = lambda blob, limit: zstd.ZstdDecompressor().decompress(blob, max_length=limit + 1)

    def _init_zstandard(self):
        import zstandard
        c, d = zstandard.ZstdCompressor(level=self.level), zstandard.ZstdDecompressor()
        self.compress = c.compress
        self.decompress = lambda blob, limit: d.decompress(blob, max_output_size=limit + 1)

    def _init_zstd_ctypes(self):
        import ctypes
        import ctypes.util
        lib = None
        candidates = [
            "/usr/lib/libprivatezstd.so.5",   # FreeBSD 16 base system
            "/usr/lib/libprivatezstd.so",
            "/usr/local/lib/libzstd.so",
            "libzstd.so.1",
            ctypes.util.find_library("zstd"),
            "/opt/homebrew/lib/libzstd.dylib",
            "/usr/local/lib/libzstd.dylib",
        ]
        for cand in candidates:
            if not cand:
                continue
            try:
                lib = ctypes.CDLL(cand)
                break
            except OSError:
                continue
        if lib is None:
            raise OSError("libzstd not found")
        lib.ZSTD_compressBound.argtypes = [ctypes.c_size_t]
        lib.ZSTD_compressBound.restype = ctypes.c_size_t
        lib.ZSTD_compress.argtypes = [ctypes.c_void_p, ctypes.c_size_t, ctypes.c_char_p, ctypes.c_size_t, ctypes.c_int]
        lib.ZSTD_compress.restype = ctypes.c_size_t
        lib.ZSTD_decompress.argtypes = [ctypes.c_void_p, ctypes.c_size_t, ctypes.c_char_p, ctypes.c_size_t]
        lib.ZSTD_decompress.restype = ctypes.c_size_t
        lib.ZSTD_isError.argtypes = [ctypes.c_size_t]
        lib.ZSTD_isError.restype = ctypes.c_uint

        def _compress(raw):
            raw_b = bytes(raw)
            cap = lib.ZSTD_compressBound(len(raw_b))
            out = ctypes.create_string_buffer(cap)
            n = lib.ZSTD_compress(out, cap, raw_b, len(raw_b), self.level)
            if lib.ZSTD_isError(n):
                raise DistError("zstd compress failed")
            return out.raw[:n]

        def _decompress(blob, limit):
            blob_b = bytes(blob)
            cap = limit + 1
            out = ctypes.create_string_buffer(cap)
            n = lib.ZSTD_decompress(out, cap, blob_b, len(blob_b))
            if lib.ZSTD_isError(n):
                raise DistError("zstd: damaged frame or exceeds limit")
            return out.raw[:n]

        # Smoke-check round-trip before committing to this backend.
        if _decompress(_compress(b"dnix"), 16) != b"dnix":
            raise OSError("libzstd self-check failed")
        self._lib = lib
        self.compress = _compress
        self.decompress = _decompress

    def _init_zstd_cli(self):
        subprocess.run(["zstd", "-V"], check=True, capture_output=True)
        self.compress = lambda raw: subprocess.run(["zstd", "-q", "-c", "-%d" % self.level], input=raw,
                                                   check=True, capture_output=True).stdout
        self.decompress = self._cli_decompress

    @staticmethod
    def _cli_decompress(blob, limit):
        """Decompress with the command, reading at most ``limit + 1`` bytes: a bomb from a peer is cut off, not buffered."""
        proc = subprocess.Popen(["zstd", "-q", "-d", "-c"], stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                                stderr=subprocess.DEVNULL)

        def feed():
            try:
                proc.stdin.write(blob)
                proc.stdin.close()
            except OSError:
                pass                                 # the reader stopped early

        writer = threading.Thread(target=feed)
        writer.start()
        out = proc.stdout.read(limit + 1)
        if len(out) > limit:
            proc.kill()
        proc.stdout.close()
        writer.join()
        if proc.wait() != 0 and len(out) <= limit:
            raise DistError("zstd: damaged frame")
        return out


# ---------------------------------------------------------------- canonical manifests

def canonical(obj):
    """Canonical JSON: sorted keys, no whitespace, UTF-8, integers only. Equal objects give equal bytes."""
    return json.dumps(obj, sort_keys=True, separators=(",", ":"), ensure_ascii=False, allow_nan=False).encode()


def manifest_digest(manifest):
    """The identity of a manifest: SHA-256 of its canonical body WITHOUT the signature list, so that signing
    a manifest later does not change its digest (a signature covers the digest-addressed body)."""
    return sha256_hex(canonical({k: v for k, v in manifest.items() if k != "signatures"}))


def parse_manifest(data, digest, kind):
    try:
        manifest = json.loads(data)
    except ValueError as error:
        raise DistError("%s manifest %s: not JSON" % (kind, digest)) from error
    if not isinstance(manifest, dict) or manifest.get("format") != FORMAT or manifest.get("kind") != kind:
        raise DistError("%s manifest %s: wrong format or kind" % (kind, digest))
    if manifest_digest(manifest) != digest:
        raise DistError("%s manifest %s: digest mismatch" % (kind, digest))
    if canonical(manifest) != data:
        raise DistError("%s manifest %s: not canonical" % (kind, digest))
    return manifest


# ---------------------------------------------------------------- stores and sources

def chunk_rel(digest):
    return "chunks/%s/%s.zst" % (digest[:2], digest)


class ChunkStore:
    """A directory store: idempotent writes by digest, atomic rename, so a crash leaves no partial object."""

    def __init__(self, root, codec=None):
        self.root, self.codec = os.fspath(root), codec

    def _put(self, rel, data):
        path = os.path.join(self.root, rel)
        if os.path.exists(path):
            return False
        os.makedirs(os.path.dirname(path), exist_ok=True)
        fd, tmp = tempfile.mkstemp(dir=os.path.dirname(path), prefix=".tmp-")
        try:
            with os.fdopen(fd, "wb") as out:
                out.write(data)
            os.chmod(tmp, 0o644)
            os.replace(tmp, path)
        except BaseException:
            if os.path.exists(tmp):
                os.unlink(tmp)
            raise
        return True

    def put_chunk(self, digest, raw):
        """Store ``raw`` (named by ``digest``) unless present. Returns the compressed size written, or None if deduped."""
        rel = chunk_rel(digest)
        if os.path.exists(os.path.join(self.root, rel)):
            return None
        blob = self.codec.compress(raw)
        return len(blob) if self._put(rel, blob) else None

    def put_manifest(self, kind, manifest):
        digest = manifest_digest(manifest)
        self._put("%s/%s.json" % (kind, digest), canonical(manifest))
        return digest


class DirSource:
    def __init__(self, root):
        self.root = os.fspath(root)

    def __str__(self):
        return "dir:" + self.root

    def get(self, rel, limit):
        path = os.path.join(self.root, rel)
        with open(path, "rb") as handle:
            data = handle.read(limit + 1)
        if len(data) > limit:
            raise DistError("object larger than %d bytes" % limit)
        return data


def _peer_fetch():
    """scripts/peer-fetch.py of this repository, the one bounded and verified HTTP reader; None when dist.py is used alone."""
    import importlib.util
    path = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "scripts", "peer-fetch.py")
    if not os.path.isfile(path):
        return None
    spec = importlib.util.spec_from_file_location("peer_fetch", path)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


_OBJECT = re.compile(r"(chunks)/[0-9a-f]{2}/([0-9a-f]{64})\.zst\Z|(paths|sets)/([0-9a-f]{64})\.json\Z")


def route_of(rel):
    """The peer route for an object-store name: ``chunks/ab/D.zst`` -> ``chunks/D``, ``paths/D.json`` -> ``paths/D``."""
    m = _OBJECT.match(rel)
    if not m:
        raise DistError("not an object name: %r" % rel)
    return "%s/%s" % ((m.group(1), m.group(2)) if m.group(1) else (m.group(3), m.group(4)))


def _peer_fetch():
    """scripts/peer-fetch.py of this repository, the one bounded HTTP reader; None when dist.py is used on its own."""
    import importlib.util
    path = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "scripts", "peer-fetch.py")
    if not os.path.isfile(path):
        return None
    spec = importlib.util.spec_from_file_location("peer_fetch", path)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


_OBJECT = re.compile(r"chunks/[0-9a-f]{2}/([0-9a-f]{64})\.zst\Z|(paths|sets)/([0-9a-f]{64})\.json\Z")


def route_of(rel):
    """The peer route of an object-store name: ``chunks/ab/D.zst`` -> ``chunks/D``, ``paths/D.json`` -> ``paths/D``."""
    m = _OBJECT.match(rel)
    if not m:
        raise DistError("not an object name: %r" % rel)
    return "chunks/" + m.group(1) if m.group(1) else "%s/%s" % (m.group(2), m.group(3))


class HttpSource:
    """An http(s) base URL, read-only GET, in two layouts: the peer routes (``/chunks/<sha256>``, ``/paths/<sha256>``,
    ``/sets/<sha256>``, served by scripts/peer-serve.py) and the object-store names (``chunks/<aa>/<sha256>.zst``,
    ``paths/<sha256>.json``; what S3 or a static server holds). ``layout`` is "auto" (default: ask the route, fall back to
    the store name on a 404, and remember which one answered), "route" or "store".

    The read is scripts/peer-fetch.py's ``read_url`` when that file is next to this one (bounded size, wall-clock limit);
    otherwise a plain bounded urllib read. Either way the caller (``Sources``) verifies what comes back."""

    def __init__(self, base, timeout=20.0, layout="auto"):
        self.base, self.timeout, self.layout = base.rstrip("/"), timeout, layout
        self.pf = _peer_fetch()

    def __str__(self):
        return self.base

    def _read(self, name, limit):
        url = "%s/%s" % (self.base, name)
        if self.pf is not None:
            data, reason = self.pf.read_url(url, self.timeout, limit, time.monotonic() + self.timeout * 4)
            if data is None:
                raise DistError("%s: %s" % (name, reason))
            return data
        with urllib.request.urlopen(url, timeout=self.timeout) as response:
            data = response.read(limit + 1)
        if len(data) > limit:
            raise DistError("object larger than %d bytes" % limit)
        return data

    def get(self, rel, limit):
        if self.layout == "store":
            return self._read(rel, limit)
        if self.layout == "route":
            return self._read(route_of(rel), limit)
        try:
            data = self._read(route_of(rel), limit)
            self.layout = "route"
            return data
        except DistError as error:
            if "HTTP 404" not in str(error):
                raise
        data = self._read(rel, limit)           # a static server (S3): the route does not exist, the name does
        self.layout = "store"
        return data


def make_source(spec):
    if hasattr(spec, "get"):
        return spec
    spec = os.fspath(spec)
    return HttpSource(spec) if re.match(r"https?://", spec) else DirSource(spec)


class Sources:
    """Several sources tried in order for every object; an object is accepted only when ``check`` passes."""

    STRIKES = 3                                  # a source that fails this often (other than "not found") is skipped for the run

    def __init__(self, specs, codec=None):
        self.sources = [make_source(s) for s in specs]
        self.codec, self.failures, self.served, self.strikes = codec or Zstd(), [], {}, {}

    def fetch(self, rel, limit, check):
        reasons = []
        for source in self.sources:
            if self.strikes.get(str(source), 0) >= self.STRIKES:
                continue
            try:
                value = check(source.get(rel, limit))
            except Exception as error:               # any failure of this source: try the next one
                text = type(error).__name__ + (" " + str(error) if str(error) else "")
                reasons.append("%s: %s" % (source, text))
                if not isinstance(error, FileNotFoundError) and "HTTP 404" not in text:
                    self.strikes[str(source)] = self.strikes.get(str(source), 0) + 1   # unreachable, slow, wrong bytes
                continue
            self.served[str(source)] = self.served.get(str(source), 0) + 1
            self.failures.extend(reasons)
            return value
        raise DistError("%s: no source delivered a valid copy (%s)" % (rel, "; ".join(reasons) or "no sources"))

    def manifest(self, kind, digest):
        if not DIGEST.match(digest):
            raise DistError("bad digest %r" % digest)
        return self.fetch("%s/%s.json" % (kind, digest), 64 << 20,
                          lambda data: parse_manifest(data, digest, kind.rstrip("s")))

    def chunk(self, digest, size):
        def check(blob):
            raw = self.codec.decompress(blob, size)
            if len(raw) != size or sha256_hex(raw) != digest:
                raise DistError("chunk digest or size mismatch")
            return raw
        return self.fetch(chunk_rel(digest), size + (size >> 3) + 4096, check)


# ---------------------------------------------------------------- pack

def _scan_refs(block_iter, candidates, found):
    """Pass blocks through while collecting the candidate store-path hashes mentioned anywhere in them."""
    tail = b""
    for block in block_iter:
        data = tail + block
        for m in HASH_RE.finditer(data):
            if m.group().decode() in candidates:
                found.add(m.group().decode())
        tail = data[-31:]
        yield block


def pack_path(store, path, store_dir, abi, stratum, candidates, params=None, stats=None, fast=None):
    """Chunk one store path into ``store``; return (path manifest, digest). ``candidates``: {hash part: store path}."""
    name = os.path.basename(os.path.normpath(path))
    if not STORE_NAME.match(name):
        raise DistError("%r is not named like a store path (<32 nix32 chars>-name)" % name)
    store_path = "%s/%s" % (store_dir.rstrip("/"), name)
    params = dict(params or DEFAULT_PARAMS)
    nar, size, found, chunks = hashlib.sha256(), 0, set(), []

    def blocks():
        nonlocal size
        for block in _scan_refs(nar_stream(path), candidates, found):
            nar.update(block)
            size += len(block)
            yield block

    for raw in chunk_stream(blocks(), params, fast):
        digest = sha256_hex(raw)
        written = store.put_chunk(digest, raw)
        chunks.append([digest, len(raw)])
        if stats is not None:
            stats["chunks"] = stats.get("chunks", 0) + 1
            stats["new" if written is not None else "reused"] = stats.get("new" if written is not None else "reused", 0) + 1
            stats["compressed"] = stats.get("compressed", 0) + (written or 0)
    refs = sorted(candidates[h] for h in found)
    manifest = {"format": FORMAT, "kind": "path", "storePath": store_path, "narHash": nar_hash_string(nar.hexdigest()),
                "narSize": size, "references": refs, "chunks": chunks, "chunker": dict(algo="fastcdc-gear64", **params),
                "codec": "zstd", "abi": abi, "stratum": stratum, "signatures": []}
    return manifest, store.put_manifest("paths", manifest)


def pack(store, paths, name, version, store_dir="/nix/store", abi="unspecified", stratum="app", params=None,
         stats=None, fast=None, meta=None):
    """Pack store-path trees into ``store`` and return the set manifest digest.

    ``meta`` adds optional top-level fields to the set manifest (DIST-002 records ``"manifest"``: the name, version and
    digest of the distribution manifest the set was made from); it may not replace a field the format defines."""
    candidates = {}
    for path in paths:
        base = os.path.basename(os.path.normpath(path))
        if STORE_NAME.match(base):
            candidates[base[:32]] = "%s/%s" % (store_dir.rstrip("/"), base)
    digests = []
    for path in paths:
        _manifest, digest = pack_path(store, path, store_dir, abi, stratum, candidates, params, stats, fast)
        digests.append(digest)
    digests = sorted(set(digests))
    body = {"format": FORMAT, "kind": "set", "name": name, "version": version, "paths": digests, "signatures": []}
    for key, value in (meta or {}).items():
        if key in body:
            raise DistError("set manifest field %s is reserved" % key)
        body[key] = value
    return store.put_manifest("sets", body)


# ---------------------------------------------------------------- unpack / verify

def _nar_from_chunks(sources, manifest, progress):
    nar, size = hashlib.sha256(), 0
    for digest, length in manifest["chunks"]:
        raw = sources.chunk(digest, length)
        nar.update(raw)
        size += len(raw)
        progress["chunks"] += 1
        yield raw
    progress["nar"] = (nar, size)


def check_path_manifest(manifest, signature_hook=None):
    for key in ("storePath", "narHash", "narSize", "references", "chunks", "codec"):
        if key not in manifest:
            raise DistError("path manifest lacks %r" % key)
    if manifest["codec"] != "zstd":
        raise DistError("unsupported codec %r" % manifest["codec"])
    if not STORE_NAME.match(os.path.basename(manifest["storePath"])):
        raise DistError("bad store path %r" % manifest["storePath"])
    if sum(size for _d, size in manifest["chunks"]) != manifest["narSize"]:
        raise DistError("%s: chunk sizes do not add up to narSize" % manifest["storePath"])
    if signature_hook is not None:
        fp = fingerprint(manifest["storePath"], manifest["narHash"], manifest["narSize"], manifest["references"])
        if not signature_hook(fp, manifest.get("signatures", [])):
            raise DistError("%s: signature not accepted" % manifest["storePath"])


def unpack(set_digest, sources, target=None, signature_hook=None, log=None):
    """Rebuild every path of a set into ``target`` (None: verify only). Paths already in ``target`` are skipped.

    Each path is rebuilt in a temporary directory, its narHash and narSize are checked, and only then is it renamed
    into place, so ``target`` never holds a half-written or unverified path. Returns a summary dict."""
    if not isinstance(sources, Sources):
        sources = Sources(sources)
    log = log or (lambda *_: None)
    set_manifest = sources.manifest("sets", set_digest)
    result = {"paths": 0, "skipped": 0, "chunks": 0, "bytes": 0, "set": set_manifest["name"]}
    for path_digest in set_manifest["paths"]:
        manifest = sources.manifest("paths", path_digest)
        check_path_manifest(manifest, signature_hook)
        base = os.path.basename(manifest["storePath"])
        final = os.path.join(target, base) if target else None
        if final and os.path.lexists(final):
            result["skipped"] += 1
            log("skip   %s (present)" % base)
            continue
        progress, tmp = {"chunks": 0}, None
        try:
            if target:
                os.makedirs(target, exist_ok=True)
                tmp = os.path.join(target, ".dist-%d-%s" % (os.getpid(), base))
            restore_nar(_nar_from_chunks(sources, manifest, progress), tmp)
            nar, size = progress["nar"]
            if size != manifest["narSize"] or nar_hash_string(nar.hexdigest()) != manifest["narHash"]:
                raise DistError("%s: narHash or narSize mismatch after reassembly" % manifest["storePath"])
            if tmp:
                os.rename(tmp, final)
                tmp = None
        finally:
            if tmp and os.path.lexists(tmp):
                force_remove(tmp)
        result["paths"] += 1
        result["chunks"] += progress["chunks"]
        result["bytes"] += manifest["narSize"]
        log("%s %s (%d chunks)" % ("unpack" if target else "verify", base, progress["chunks"]))
    return result


def stat_set(set_digest, sources):
    if not isinstance(sources, Sources):
        sources = Sources(sources)
    set_manifest = sources.manifest("sets", set_digest)
    unique, total_chunks, nar_bytes, rows = {}, 0, 0, []
    for d in set_manifest["paths"]:
        m = sources.manifest("paths", d)
        total_chunks += len(m["chunks"])
        nar_bytes += m["narSize"]
        unique.update({c: s for c, s in m["chunks"]})
        rows.append((m["storePath"], m["narSize"], len(m["chunks"])))
    return {"name": set_manifest["name"], "version": set_manifest["version"], "paths": len(rows), "narBytes": nar_bytes,
            "chunkRefs": total_chunks, "uniqueChunks": len(unique), "uniqueBytes": sum(unique.values()), "rows": rows}


def stat_tree(path, params=None, fast=None):
    """Chunk a tree without storing it and describe the result (no compression)."""
    sizes, total, t0 = [], hashlib.sha256(), time.perf_counter()
    for raw in chunk_stream(nar_stream(path), params, fast):
        sizes.append(len(raw))
    seconds = time.perf_counter() - t0
    return {"chunks": len(sizes), "bytes": sum(sizes), "avg": sum(sizes) // max(1, len(sizes)),
            "min": min(sizes, default=0), "max": max(sizes, default=0), "seconds": seconds}


# ---------------------------------------------------------------- CLI

def _params(args):
    return {"min": args.min, "avg": args.avg, "max": args.max}


def discover_peers(family):
    """Base URLs of local-link caches that list ``family`` (scripts/peer-discover.py; none when it is absent or finds none)."""
    import importlib.util
    path = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "scripts", "peer-discover.py")
    if not os.path.isfile(path):
        return []
    spec = importlib.util.spec_from_file_location("peer_discover", path)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return list(module.discover(family))


def main(argv=None):
    ap = argparse.ArgumentParser(prog="dist.py", description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter,
                                 )
    sub = ap.add_subparsers(dest="verb", required=True)

    def chunk_opts(p):
        p.add_argument("--min", type=int, default=DEFAULT_PARAMS["min"])
        p.add_argument("--avg", type=int, default=DEFAULT_PARAMS["avg"], help="a power of two")
        p.add_argument("--max", type=int, default=DEFAULT_PARAMS["max"])
        p.add_argument("--no-numpy", action="store_true", help="use the pure Python chunker (same cuts)")

    def from_opt(p):
        p.add_argument("--from", dest="sources", action="append", default=[], metavar="SRC",
                       help="directory or http(s) base URL; repeat to add fallbacks, tried in order")
        p.add_argument("--discover", metavar="FAMILY",
                       help="try the peers found on the local link for FAMILY (scripts/peer-discover.py) before the --from sources")

    p = sub.add_parser("pack", help="chunk store paths into a store and print the set digest")
    p.add_argument("paths", nargs="+")
    p.add_argument("--out", required=True, help="chunk store directory (created, may already hold objects)")
    p.add_argument("--name", required=True)
    p.add_argument("--version", required=True)
    p.add_argument("--store-dir", default="/nix/store", help="the logical store directory recorded in manifests")
    p.add_argument("--abi", default="unspecified")
    p.add_argument("--stratum", default="app")
    p.add_argument("--level", type=int, default=3, help="zstd level")
    chunk_opts(p)
    p = sub.add_parser("unpack", help="rebuild the paths of a set into a store-like directory")
    p.add_argument("digest")
    p.add_argument("--target", required=True)
    from_opt(p)
    p = sub.add_parser("verify", help="fetch and check every object of a set, write nothing")
    p.add_argument("digest")
    from_opt(p)
    p = sub.add_parser("stat", help="describe a set, or chunk a tree with --tree")
    p.add_argument("digest", nargs="?")
    p.add_argument("--tree")
    p.add_argument("--from", dest="sources", action="append", metavar="SRC")
    chunk_opts(p)
    args = ap.parse_args(argv)
    try:
        if args.verb == "pack":
            store = ChunkStore(args.out, Zstd(args.level))
            stats = {}
            digest = pack(store, args.paths, args.name, args.version, args.store_dir, args.abi, args.stratum,
                          _params(args), stats, False if args.no_numpy else None)
            print(digest)
            print("chunks %(chunks)d new %(new)d reused %(reused)d compressed %(compressed)d" % {
                k: stats.get(k, 0) for k in ("chunks", "new", "reused", "compressed")}, file=sys.stderr)
        elif args.verb in ("unpack", "verify"):
            peers = discover_peers(args.discover) if args.discover else []
            if not peers and not args.sources:
                ap.error("no source: give --from SRC, or --discover FAMILY that finds a peer")
            sources = Sources(peers + args.sources)
            res = unpack(args.digest, sources, args.target if args.verb == "unpack" else None,
                         log=lambda m: print(m, file=sys.stderr))
            print("%s: %d paths, %d skipped, %d chunks, %d bytes" % (res["set"], res["paths"], res["skipped"], res["chunks"], res["bytes"]))
            print("objects served by: " + ", ".join("%s %d" % kv for kv in sources.served.items()), file=sys.stderr)
        elif args.tree:
            r = stat_tree(args.tree, _params(args), False if args.no_numpy else None)
            print("chunks %(chunks)d bytes %(bytes)d avg %(avg)d min %(min)d max %(max)d seconds %(seconds).2f" % r)
        elif args.digest and args.sources:
            r = stat_set(args.digest, args.sources)
            print("%(name)s %(version)s: %(paths)d paths, NAR %(narBytes)d bytes, %(chunkRefs)d chunk refs, "
                  "%(uniqueChunks)d unique chunks, %(uniqueBytes)d unique bytes" % r)
            for row in r["rows"]:
                print("  %s %d bytes %d chunks" % row)
        else:
            ap.error("stat needs DIGEST --from SRC, or --tree PATH")
    except (DistError, OSError) as error:
        print("dist: %s" % error, file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
