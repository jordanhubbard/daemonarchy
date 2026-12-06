#!/usr/bin/env python3
"""Bind a prepared stock kernel to its selected source without changing it."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import stat


# Exact frozen amd64 kernel output of the recorded native source build.
# See verification/stock-kernel-current6cbe-revisioned-binding-20261206.json.
# The selected snapshot now embeds its verified revision. Keep requiring its
# exact bytes rather than accepting a self-claimed display stamp.
FROZEN_STOCK_KERNELS = {
    "6cbe1e6a71567c05f7ec119775a60a51a9968f18":
        "e5e28949bcc61c32b677d8261d627b268d39ee8cf7de4baf9e15736e148726b5",
}
MAX_KERNEL = 256 * 1024 * 1024
CHUNK = 1024 * 1024


def identity(info):
    return (info.st_dev, info.st_ino, info.st_size, info.st_mtime_ns, info.st_ctime_ns)


def verify(kernel, source, frozen=FROZEN_STOCK_KERNELS):
    if not re.fullmatch(r"[0-9a-f]{40}", source):
        raise ValueError("Use an exact source revision")
    kernel = Path(kernel)
    before = kernel.lstat()
    if not stat.S_ISREG(before.st_mode) or not 0 < before.st_size <= MAX_KERNEL:
        raise ValueError("Stock kernel must be a bounded regular file")
    marker = source[:12].encode("ascii")
    seen = False
    digest = hashlib.sha256()
    with os.fdopen(os.open(kernel, os.O_RDONLY | os.O_NOFOLLOW | os.O_NONBLOCK), "rb") as stream:
        if identity(os.fstat(stream.fileno())) != identity(before):
            raise ValueError("Stock kernel changed before inspection")
        tail = b""
        for block in iter(lambda: stream.read(CHUNK), b""):
            digest.update(block)
            seen = seen or marker in tail + block
            tail = block[-(len(marker) - 1):]
        if identity(os.fstat(stream.fileno())) != identity(before):
            raise ValueError("Stock kernel changed during inspection")
    if identity(kernel.lstat()) != identity(before):
        raise ValueError("Stock kernel path changed during inspection")
    value = digest.hexdigest()
    expected = frozen.get(source)
    if expected is not None:
        if not re.fullmatch(r"[0-9a-f]{64}", expected) or value != expected:
            raise ValueError("Stock kernel does not match the frozen native source artifact")
        method = "frozen-native-kernel-sha256"
    else:
        if not seen:
            raise ValueError("Stock kernel does not match the qualified source snapshot")
        method = "embedded-source-abbreviation"
    return dict(source_revision=source, kernel_sha256=value, kernel_bytes=before.st_size,
                source_stamp_present=seen, verification_method=method)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("kernel", type=Path)
    parser.add_argument("source")
    args = parser.parse_args()
    try:
        print(json.dumps(verify(args.kernel, args.source), sort_keys=True))
    except (OSError, ValueError) as error:
        parser.exit(1, str(error) + "\n")
