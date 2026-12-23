#!/usr/bin/env python3
"""Validate a SOURCE.json (reference component, monorepo-supersource-architecture.md section 1b) and fetch it.

    source_ref.py check SOURCE.json            exit 1 with the reasons when a required field is missing
    source_ref.py fetch SOURCE.json DEST PKGDIR   fetch, patch and verify result_digest into DEST (no Bazel needed)

Required: kind; git: url + full 40-hex commit; tarball: url + sha256; file: url + sha256 + name; files: files[] of name + urls[] (mirrors) + sha256 + optional arch (only the host architecture's files are fetched; result_digest may then be a map arch -> digest); command: name + sha256 (digest of the command's output tree);
patches (list, may be empty; optional arch_patches {arch: [patch]} for patches of one architecture only); result_digest (digest of the fetched-plus-patched tree, build/fetch/tree_digest.py).
A missing commit or digest is a hard error, never a warning.
"""
import hashlib
import json
import os
import platform
import re
import shutil
import subprocess
import sys
import tarfile
import tempfile
import urllib.request

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from tree_digest import tree_digest  # noqa: E402

HEX40 = re.compile(r"^[0-9a-f]{40}$")
HEX64 = re.compile(r"^[0-9a-f]{64}$")


def host_arch():
    """amd64 or aarch64, from SOURCE_REF_ARCH or the machine this fetch runs on (a build worker builds for its own architecture)."""
    a = os.environ.get("SOURCE_REF_ARCH") or platform.machine()
    return {"x86_64": "amd64", "AMD64": "amd64", "arm64": "aarch64"}.get(a, a)


def digest_for(d):
    """result_digest is one digest, or for a tree that differs per architecture (kind files) a map arch -> digest."""
    r = d.get("result_digest", "")
    return r.get(host_arch(), "") if isinstance(r, dict) else r


def problems(d):
    p = []
    kind = d.get("kind")
    if kind == "git":
        if not d.get("url"):
            p.append("git: url missing")
        if not HEX40.match(d.get("commit", "")):
            p.append("git: full 40-hex commit required")
    elif kind == "tarball":
        if not d.get("url"):
            p.append("tarball: url missing")
        if not HEX64.match(d.get("sha256", "")):
            p.append("tarball: sha256 required")
    elif kind == "file":
        if not d.get("url"):
            p.append("file: url missing")
        if not HEX64.match(d.get("sha256", "")):
            p.append("file: sha256 required")
        if not d.get("name"):
            p.append("file: name (the file name in the tree) required")
    elif kind == "files":
        fl = d.get("files")
        if not isinstance(fl, list) or not fl:
            p.append("files: a non-empty list of {name, urls, sha256} required")
        for f in fl if isinstance(fl, list) else []:
            if not f.get("name") or not f.get("urls") or not HEX64.match(f.get("sha256", "")):
                p.append("files: every entry needs name, urls (mirrors, tried in order) and sha256: %s" % f.get("name"))
    elif kind == "command":
        if not d.get("command"):
            p.append("command: name missing")
        if not HEX64.match(d.get("sha256", "")):
            p.append("command: sha256 of the result tree required")
    else:
        p.append("kind must be git, tarball, file, files or command")
    if not isinstance(d.get("patches", None), list):
        p.append("patches: list required (may be empty)")
    r = d.get("result_digest", "")
    if isinstance(r, dict):
        if not r or not all(HEX64.match(v) for v in r.values()):
            p.append("result_digest map: a sha256 per architecture required")
    elif not HEX64.match(r):
        p.append("result_digest required (tree_digest.py of the fetched and patched tree)")
    return p


def lzip_decompress(data):
    """Decode an lzip (.lz) file: members of 'LZIP', version 1, a dictionary-size byte, an LZMA1 stream (lc=3 lp=0 pb=2) and a
    20-byte trailer (CRC32, data size, member size). Standard library only: no lzip tool is needed on the builder."""
    import lzma
    import struct
    import zlib

    out = []
    while data:
        if data[:4] != b"LZIP" or data[4] != 1:
            raise SystemExit("not an lzip member")
        ds = 1 << (data[5] & 0x1F)
        ds -= (ds // 16) * (data[5] >> 5)
        dec = lzma.LZMADecompressor(lzma.FORMAT_RAW, filters=[{"id": lzma.FILTER_LZMA1, "dict_size": max(ds, 4096), "lc": 3, "lp": 0, "pb": 2}])
        chunk = dec.decompress(data[6:])
        if not dec.eof:
            raise SystemExit("truncated lzip member")
        rest = dec.unused_data
        if len(rest) < 20:
            raise SystemExit("lzip trailer missing")
        crc, size, msize = struct.unpack("<IQQ", rest[:20])
        if crc != zlib.crc32(chunk) or size != len(chunk):
            raise SystemExit("lzip member CRC or size mismatch")
        out.append(chunk)
        data = rest[20:]
    return b"".join(out)


def open_tar(path):
    """tarfile.open, with .lz (lzip) archives decoded by lzip_decompress."""
    if path.endswith(".lz") or open(path, "rb").read(4) == b"LZIP":
        import io

        return tarfile.open(fileobj=io.BytesIO(lzip_decompress(open(path, "rb").read())))
    return tarfile.open(path)


def fetch(d, dest, pkgdir, command_dir=None):
    bad = problems(d)
    if bad:
        raise SystemExit("SOURCE.json: " + "; ".join(bad))
    os.makedirs(dest, exist_ok=True)
    kind = d["kind"]
    if kind == "tarball":
        with tempfile.NamedTemporaryFile(delete=False) as t:
            with urllib.request.urlopen(d["url"]) as r:
                shutil.copyfileobj(r, t)
        got = hashlib.sha256(open(t.name, "rb").read()).hexdigest()
        if got != d["sha256"]:
            raise SystemExit("tarball sha256 %s != %s" % (got, d["sha256"]))
        with open_tar(t.name) as tf:
            tf.extractall(dest, filter="data")
        os.unlink(t.name)
        strip = d.get("strip_prefix", "")
        if strip:
            src = os.path.join(dest, strip)
            for n in os.listdir(src):
                shutil.move(os.path.join(src, n), os.path.join(dest, n))
            os.rmdir(src)
    elif kind == "file":
        # a single file pinned by sha256 and kept as it is (a vendor's self-extracting archive), as tree/<name>
        with tempfile.NamedTemporaryFile(delete=False) as t:
            with urllib.request.urlopen(d["url"]) as r:
                shutil.copyfileobj(r, t)
        got = hashlib.sha256(open(t.name, "rb").read()).hexdigest()
        if got != d["sha256"]:
            raise SystemExit("file sha256 %s != %s" % (got, d["sha256"]))
        os.chmod(t.name, 0o644)
        shutil.move(t.name, os.path.join(dest, d["name"]))
    elif kind == "files":
        # many files, each pinned by sha256 with mirrors tried in order (the Rocky Linux RPM set), kept as they are under tree/<name>
        for f in d["files"]:
            if f.get("arch") and f["arch"] != host_arch():  # an RPM of the other architecture is not part of this tree
                continue
            last = None
            for u in f["urls"]:
                for attempt in range(3):  # a dropped connection is retried before the next mirror
                    try:
                        with tempfile.NamedTemporaryFile(delete=False) as t:
                            with urllib.request.urlopen(u) as r:
                                shutil.copyfileobj(r, t)
                        break
                    except OSError as e:
                        last = e
                        os.unlink(t.name)
                else:
                    continue
                if hashlib.sha256(open(t.name, "rb").read()).hexdigest() != f["sha256"]:
                    last = "sha256 mismatch from " + u
                    os.unlink(t.name)
                    continue
                os.chmod(t.name, 0o644)
                os.makedirs(os.path.dirname(os.path.join(dest, f["name"])), exist_ok=True)
                shutil.move(t.name, os.path.join(dest, f["name"]))
                break
            else:
                raise SystemExit("files: %s could not be fetched: %s" % (f["name"], last))
    elif kind == "git":
        subprocess.run(["git", "init", "-q", dest], check=True)
        subprocess.run(["git", "-C", dest, "fetch", "-q", "--depth", "1", d["url"], d["commit"]], check=True)
        subprocess.run(["git", "-C", dest, "checkout", "-q", "FETCH_HEAD"], check=True)
        head = subprocess.run(["git", "-C", dest, "rev-parse", "HEAD"], capture_output=True, text=True, check=True).stdout.strip()
        if head != d["commit"]:
            raise SystemExit("git HEAD %s != %s" % (head, d["commit"]))
        shutil.rmtree(os.path.join(dest, ".git"))
    else:
        cmd = os.path.join(command_dir or os.path.join(os.path.dirname(os.path.abspath(__file__)), "commands"), d["command"])
        subprocess.run([cmd] + list(d.get("args", [])) + [dest], check=True)
        if tree_digest(dest) != d["sha256"]:
            raise SystemExit("command result digest mismatch")
    before = {os.path.join(dp, f) for dp, _, fs in os.walk(dest) for f in fs if f.endswith(".orig")}
    for pf in list(d["patches"]) + list(d.get("arch_patches", {}).get(host_arch(), [])):  # arch_patches: patches only one architecture takes (result_digest is then a map)
        subprocess.run(["patch", "-s", "-p%d" % d.get("patch_strip", 1), "-i", os.path.join(pkgdir, pf)], cwd=dest, check=True)
    for rel in d.get("delete", []):  # files removed after patching (e.g. test data whose non-ASCII name Bazel cannot read under a C locale)
        os.unlink(os.path.join(dest, rel))
    for dp, _, fs in os.walk(dest):  # backups patch(1) made are not part of the tree
        for f in fs:
            if f.endswith(".orig") and os.path.join(dp, f) not in before:
                os.unlink(os.path.join(dp, f))
    got = tree_digest(dest)
    if got != digest_for(d):
        raise SystemExit("result_digest %s != %s" % (got, digest_for(d)))


def main(argv):
    if len(argv) >= 3 and argv[1] == "check":
        d = json.load(open(argv[2]))
        bad = problems(d)
        for b in bad:
            print(argv[2] + ": " + b)
        return 1 if bad else 0
    if len(argv) == 5 and argv[1] == "fetch":
        fetch(json.load(open(argv[2])), argv[3], argv[4])
        return 0
    print(__doc__)
    return 2


if __name__ == "__main__":
    sys.exit(main(sys.argv))
