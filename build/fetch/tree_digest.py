#!/usr/bin/env python3
"""Digest of a source tree: SHA-256 over sorted "<x|-> <sha256 or ->target> <path>" lines of every file and symlink.

    tree_digest.py DIR            print the digest
Directories, .git and timestamps are not part of it; the executable bit is (it changes what a build runs).
"""
import hashlib
import os
import sys


def tree_lines(root):
    out = []
    for dp, dn, fn in os.walk(root):
        dn[:] = sorted(d for d in dn if d != ".git")
        for f in sorted(fn):
            p = os.path.join(dp, f)
            rel = os.path.relpath(p, root).replace(os.sep, "/")
            if os.path.islink(p):
                out.append("l %s %s" % (os.readlink(p), rel))
            else:
                h = hashlib.sha256()
                with open(p, "rb") as fh:
                    for chunk in iter(lambda: fh.read(1 << 20), b""):
                        h.update(chunk)
                out.append("%s %s %s" % ("x" if os.access(p, os.X_OK) else "-", h.hexdigest(), rel))
    return sorted(out)


def tree_digest(root):
    return hashlib.sha256(("\n".join(tree_lines(root)) + "\n").encode("utf-8", "surrogateescape")).hexdigest()


if __name__ == "__main__":
    print(tree_digest(sys.argv[1]))
