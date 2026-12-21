"""Make a package set from an installed FreeBSD tree: for tests and hardware bring-up, before the Bazel build emits real sets.

``make_packages(src, packages, out)`` writes, for each package spec, a store path under ``out`` with the files as they are
in ``src`` (store modes) and an ``install-manifest`` that restores the real modes, links and directories. Names are
``<32 nix32 chars>-<name>-<version>`` where the hash part is derived from the content (not a real Nix hash). It reads ``src`` and
writes only under ``out``; it needs no root, so a file the user cannot read is an error.

A package spec is ``{"name", "version", "include": [relative paths], "exclude": [glob patterns on relative paths],
"overrides": {relative path: bytes}, "dirs": [(relative path, mode)]}``.
"""
import fnmatch
import hashlib
import os
import stat

from . import distlib


class MkSetError(Exception):
    pass


def _excluded(rel, patterns):
    return any(fnmatch.fnmatchcase(rel, p) or fnmatch.fnmatchcase(rel + "/", p) for p in patterns)


def _walk(src, include, exclude):
    for inc in include:
        top = os.path.join(src, inc)
        if not os.path.lexists(top):
            continue
        yield inc, os.lstat(top)
        if stat.S_ISDIR(os.lstat(top).st_mode):
            for root, dirs, files in os.walk(top):
                dirs.sort()
                keep = []
                for d in dirs:
                    rel = os.path.relpath(os.path.join(root, d), src)
                    if _excluded(rel, exclude):
                        continue
                    keep.append(d)
                    yield rel, os.lstat(os.path.join(root, d))
                dirs[:] = keep
                for f in sorted(files):
                    rel = os.path.relpath(os.path.join(root, f), src)
                    if not _excluded(rel, exclude):
                        yield rel, os.lstat(os.path.join(root, f))


def make_package(src, spec, out):
    """Build one package; returns its store path (a directory under ``out``)."""
    dist = distlib.load()
    tmp = os.path.join(out, ".mkset-%s-%d" % (spec["name"], os.getpid()))
    os.makedirs(os.path.join(tmp, "nix-support"))
    manifest, h, seen = [], hashlib.sha256(), {}
    overrides = spec.get("overrides", {})
    for rel, st in _walk(src, spec["include"], spec.get("exclude", [])):
        full = os.path.join(src, rel)
        mode = stat.S_IMODE(st.st_mode)
        if rel in overrides:
            continue
        if stat.S_ISDIR(st.st_mode):
            manifest.append("d %04o %s" % (mode, rel))
        elif stat.S_ISLNK(st.st_mode):
            manifest.append("s %s %s" % (rel, os.readlink(full)))
        elif stat.S_ISREG(st.st_mode):
            if st.st_nlink > 1 and (st.st_dev, st.st_ino) in seen:
                manifest.append("h %s %s" % (rel, seen[(st.st_dev, st.st_ino)]))
                continue
            seen[(st.st_dev, st.st_ino)] = rel
            dst = os.path.join(tmp, rel)
            os.makedirs(os.path.dirname(dst), exist_ok=True)
            digest = hashlib.sha256()
            try:
                with open(full, "rb") as fin, open(dst, "wb") as fout:
                    for block in iter(lambda: fin.read(1 << 20), b""):
                        fout.write(block)
                        digest.update(block)
            except OSError as e:
                raise MkSetError("cannot read %s: %s" % (rel, e))
            store_mode = 0o555 if mode & 0o111 else 0o444
            os.chmod(dst, store_mode)
            manifest.append("f %04o %04o %s" % (store_mode, mode, rel))
            h.update(digest.digest())
        # sockets, devices and fifos are not part of a package
    for rel, data in sorted(overrides.items()):
        dst = os.path.join(tmp, rel)
        os.makedirs(os.path.dirname(dst), exist_ok=True)
        with open(dst, "wb") as f:
            f.write(data)
        os.chmod(dst, 0o444)
        manifest.append("f 0444 %04o %s" % (spec.get("override_modes", {}).get(rel, 0o644), rel))
        h.update(hashlib.sha256(data).digest())
    for rel, mode in spec.get("dirs", []):
        manifest.append("d %04o %s" % (mode, rel))
    text = "\n".join(sorted(manifest, key=lambda l: (l.split()[0] != "d", l))) + "\n"
    h.update(text.encode())
    with open(os.path.join(tmp, "nix-support", "install-manifest"), "w") as f:
        f.write(text)
    base = "%s-%s-%s" % (dist.nix32(h.digest()[:20]), spec["name"], spec.get("version", "1"))
    final = os.path.join(out, base)
    if os.path.exists(final):
        raise MkSetError("%s exists" % final)
    for root, dirs, _files in os.walk(tmp):
        for d in dirs:
            os.chmod(os.path.join(root, d), 0o755)
    os.rename(tmp, final)
    return final


def make_packages(src, specs, out):
    os.makedirs(out, exist_ok=True)
    return [make_package(src, s, out) for s in specs]
