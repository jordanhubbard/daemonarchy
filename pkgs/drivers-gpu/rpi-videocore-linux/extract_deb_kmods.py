#!/usr/bin/env python3
"""Extract and SHA-256-verify unmodified 4K-page Linux 6.12 VideoCore .ko modules
from the pinned Raspberry Pi OS linux-image-6.12.96+rpt-rpi-v8_arm64.deb archive.

Standard library only (ar + lzma + tarfile): requires no dpkg-deb or binutils on
either macOS or FreeBSD build workers.
"""

from __future__ import annotations

import hashlib
import io
import lzma
from pathlib import Path
import sys
import tarfile

EXPECTED_MODULES: dict[str, tuple[str, str]] = {
    "drm_shmem_helper.ko": (
        "./lib/modules/6.12.96+rpt-rpi-v8/kernel/drivers/gpu/drm/drm_shmem_helper.ko.xz",
        "26640ecda4c65af04e3bc7ea7ede308dab4afba24de6b96c83cddf5428653ef3",
    ),
    "drm_dma_helper.ko": (
        "./lib/modules/6.12.96+rpt-rpi-v8/kernel/drivers/gpu/drm/drm_dma_helper.ko.xz",
        "2ededf16c051103b945a0ec93c49995ee135f3c55b942a72f2619a26cb275573",
    ),
    "v3d.ko": (
        "./lib/modules/6.12.96+rpt-rpi-v8/kernel/drivers/gpu/drm/v3d/v3d.ko.xz",
        "011c107b9531fd666dd1d1ce87137432a67674c27b56e486d395d791125f91c3",
    ),
    "vc4.ko": (
        "./lib/modules/6.12.96+rpt-rpi-v8/kernel/drivers/gpu/drm/vc4/vc4.ko.xz",
        "fa055f493471d4f3e050a8b72f955d126edecfe9ee905d29ab840858adef3435",
    ),
}


def find_deb_data_tar_xz(deb_bytes: bytes) -> bytes:
    if not deb_bytes.startswith(b"!<arch>\n"):
        raise SystemExit("not a valid Debian ar archive")
    off = 8
    n = len(deb_bytes)
    while off + 60 <= n:
        hdr = deb_bytes[off : off + 60]
        if hdr[58:60] != b"`\n":
            raise SystemExit(f"corrupt ar member header at offset {off}")
        name = hdr[0:16].decode("ascii", errors="replace").strip().rstrip("/")
        size = int(hdr[48:58].decode("ascii").strip())
        body_start = off + 60
        body_end = body_start + size
        if body_end > n:
            raise SystemExit(f"truncated ar member {name}")
        if name == "data.tar.xz":
            return deb_bytes[body_start:body_end]
        off = body_end + (size & 1)
    raise SystemExit("data.tar.xz member not found in .deb archive")


def main() -> int:
    if len(sys.argv) < 3:
        raise SystemExit("usage: extract_deb_kmods.py <deb-or-dir> <out1.ko> [out2.ko ...]")

    deb_arg = Path(sys.argv[1])
    if deb_arg.is_dir():
        cands = list(deb_arg.rglob("*.deb"))
        if len(cands) != 1:
            raise SystemExit(f"expected exactly 1 .deb in {deb_arg}, found {len(cands)}")
        deb_path = cands[0]
    else:
        deb_path = deb_arg

    data_xz = find_deb_data_tar_xz(deb_path.read_bytes())
    wanted_by_member: dict[str, tuple[Path, str]] = {}
    for raw_out in sys.argv[2:]:
        out_path = Path(raw_out)
        if out_path.name not in EXPECTED_MODULES:
            raise SystemExit(f"unknown output module {out_path.name}")
        tar_member, expected_sha = EXPECTED_MODULES[out_path.name]
        wanted_by_member[tar_member] = (out_path, expected_sha)
        wanted_by_member[tar_member.lstrip("./")] = (out_path, expected_sha)

    extracted: set[Path] = set()
    with lzma.open(io.BytesIO(data_xz)) as raw_tar:
        with tarfile.open(fileobj=raw_tar, mode="r|") as tf:
            for member in tf:
                hit = wanted_by_member.get(member.name)
                if hit is None:
                    continue
                out_path, expected_sha = hit
                fobj = tf.extractfile(member)
                if fobj is None:
                    raise SystemExit(f"unable to read {member.name}")
                ko_bytes = lzma.decompress(fobj.read())
                got_sha = hashlib.sha256(ko_bytes).hexdigest()
                if got_sha != expected_sha:
                    raise SystemExit(
                        f"{out_path.name} sha256 mismatch: expected {expected_sha}, got {got_sha}"
                    )
                out_path.parent.mkdir(parents=True, exist_ok=True)
                out_path.write_bytes(ko_bytes)
                extracted.add(out_path)
                if len(extracted) == len(sys.argv) - 2:
                    break

    if len(extracted) != len(sys.argv) - 2:
        missing = [p for p in sys.argv[2:] if Path(p) not in extracted]
        raise SystemExit(f"missing modules in .deb archive: {missing}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
