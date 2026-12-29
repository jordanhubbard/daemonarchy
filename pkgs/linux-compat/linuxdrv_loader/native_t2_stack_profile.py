#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-2-Clause
"""Generate the manual T2 harness capsule without modifying its external ELF.

Uses the existing independent decoder/boundary checker. The native harness
pins the ELF and capsule hashes separately; generation grants no execution.
"""
import argparse
import hashlib
import importlib.util
from pathlib import Path
import struct
import sys


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("elf", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--objdump", default="llvm-objdump")
    args = parser.parse_args()
    sys.dont_write_bytecode = True
    source = Path(__file__).resolve().parents[3] / "pkgs/kernel/linuxdrv/loader/x86_profile.py"
    spec = importlib.util.spec_from_file_location("linuxdrv_x86_profile", source)
    decoder = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(decoder)
    value = decoder.profile(args.elf, args.objdump)
    sections = value["sections"]
    capsule = bytearray(b"LDRVXP1\0")
    capsule += struct.pack("<HHI", 62, len(sections), 0)
    capsule += bytes.fromhex(value["sha256"])
    for section in sections:
        lengths = bytes(section["lengths"])
        capsule += struct.pack("<HHI", section["index"], 0, len(lengths)) + lengths
    args.output.write_bytes(capsule)
    print(f"elf={value['sha256']} capsule={hashlib.sha256(capsule).hexdigest()}")


if __name__ == "__main__":
    main()
