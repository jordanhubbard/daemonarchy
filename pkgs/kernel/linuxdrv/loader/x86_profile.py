#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-2-Clause
"""Produce separately retained, SHA-bound x86 instruction-boundary metadata.

This never changes the ELF or authorizes its execution. The selected LLVM
objdump must decode every executable byte; unsupported FS/GS instructions
fail generation. The kernel independently checks coverage and guard encodings.
"""
import argparse
import hashlib
import json
import re
import struct
import subprocess
from pathlib import Path

PREFIXES = set(range(0x40, 0x50)) | {0xF0, 0xF2, 0xF3, 0x26, 0x2E, 0x36, 0x3E, 0x64, 0x65, 0x66, 0x67}


def sections(data):
    if len(data) < 64 or data[:6] != b"\x7fELF\x02\x01":
        raise ValueError("requires little-endian ELF64")
    kind, machine = struct.unpack_from("<HH", data, 16)
    offset = struct.unpack_from("<Q", data, 40)[0]
    size, count, names = struct.unpack_from("<HHH", data, 58)
    if kind != 1 or machine != 62 or size != 64 or not 0 < count <= 96 or names >= count:
        raise ValueError("requires x86-64 relocatable ELF with ordinary section table")
    if offset > len(data) or count * 64 > len(data) - offset:
        raise ValueError("truncated section table")
    table = [struct.unpack_from("<IIQQQQIIQQ", data, offset + i * 64) for i in range(count)]
    strings = table[names]
    name_bytes = data[strings[4]:strings[4] + strings[5]]
    if len(name_bytes) != strings[5] or not name_bytes or name_bytes[-1]:
        raise ValueError("invalid section names")
    result = {}
    for i, s in enumerate(table):
        if not s[2] & 4 or not s[5]:
            continue
        if not s[2] & 2 or s[1] == 8 or s[4] > len(data) or s[5] > len(data) - s[4]:
            raise ValueError("executable section must have retained allocated bytes")
        if s[0] >= len(name_bytes):
            raise ValueError("invalid section name")
        name = name_bytes[s[0]:].split(b"\0", 1)[0].decode("ascii")
        if name in result:
            raise ValueError("ambiguous executable section name")
        result[name] = {"index": i, "address": s[3], "bytes": data[s[4]:s[4] + s[5]], "instructions": []}
    if not result:
        raise ValueError("no executable sections")
    return result


def check_instruction(code):
    prefixes = []
    for b in code:
        if b not in PREFIXES:
            break
        prefixes.append(b)
    if len(prefixes) == len(code) or 0x64 in prefixes:
        raise ValueError("unsupported prefix-only or FS instruction")
    if 0x65 not in prefixes:
        return 0
    if not (len(code) == 9 and code[0] == 0x65 and code[1] in (0x48, 0x4C)
            and code[2] in (0x8B, 0x2B, 0x33) and code[3] & 0xC7 == 4
            and code[4:] == b"\x25\x28\0\0\0"):
        raise ValueError("unsupported GS access; only measured absolute canary reads are admitted")
    return 1


def profile(path, objdump):
    data = path.read_bytes()
    parsed = sections(data)
    output = subprocess.run([objdump, "-d", "--disassemble-zeroes", str(path)],
                            check=True, text=True, capture_output=True).stdout
    current = None
    for line in output.splitlines():
        heading = re.fullmatch(r"Disassembly of section (.+):", line)
        if heading:
            current = parsed.get(heading[1])
            continue
        if current is None:
            continue
        match = re.match(r"^\s*([0-9a-fA-F]+):\s+((?:[0-9a-fA-F]{2}\s+)+)(.*?)\s*$", line)
        if not match or not match[3]:
            continue
        if any(x in match[3] for x in ("<unknown>", "(bad)", ".byte", ".word", ".long", ".quad")):
            raise ValueError("disassembler did not decode an instruction: " + line.strip())
        offset = int(match[1], 16) - current["address"]
        raw = bytes.fromhex(match[2])
        if offset < 0 or current["bytes"][offset:offset + len(raw)] != raw:
            raise ValueError("disassembler bytes differ from the immutable ELF")
        current["instructions"].append(offset)
    out = []
    for name, s in parsed.items():
        starts = s["instructions"]
        if not starts or starts[0] != 0 or any(a >= b for a, b in zip(starts, starts[1:])):
            raise ValueError("missing/duplicate instruction boundaries in " + name)
        # LLVM can print LOCK/REP as a separate pseudo-instruction. Join
        # prefix-only records to the following opcode before admitting them.
        merged = []
        pending = None
        for start, end in zip(starts, starts[1:] + [len(s["bytes"])]):
            if pending is None:
                pending = start
            if all(b in PREFIXES for b in s["bytes"][pending:end]):
                continue
            merged.append(pending)
            pending = None
        if pending is not None:
            raise ValueError("trailing instruction prefixes in " + name)
        starts = merged
        ends = starts[1:] + [len(s["bytes"])]
        lengths = [end - start for start, end in zip(starts, ends)]
        if any(n < 1 or n > 15 for n in lengths):
            raise ValueError("incomplete instruction coverage in " + name)
        canaries = 0
        for start, end in zip(starts, ends):
            try:
                canaries += check_instruction(s["bytes"][start:end])
            except ValueError as error:
                raise ValueError(f"{name}+{start:#x}: {error}") from error
        out.append({"index": s["index"], "name": name, "lengths": lengths, "canary_accesses": canaries})
    return {"schema": "linuxdrv/x86-execution-profile@1", "sha256": hashlib.sha256(data).hexdigest(),
            "machine": 62, "sections": out, "canary_accesses": sum(s["canary_accesses"] for s in out)}


def c_profile(value, identifier):
    if not re.fullmatch(r"[a-zA-Z_][a-zA-Z0-9_]*", identifier):
        raise ValueError("invalid C identifier")
    lines = [f'/* x86 execution metadata, original SHA-256 {value["sha256"]} */']
    for i, s in enumerate(value["sections"]):
        lines.append(f'static const uint8_t {identifier}_lengths_{i}[]={{' + ",".join(map(str, s["lengths"])) + "};")
    lines.append(f"static const struct linuxdrv_x86_section_profile {identifier}[]={{")
    for i, s in enumerate(value["sections"]):
        lines.append(f'{{{s["index"]},0,sizeof({identifier}_lengths_{i}),{identifier}_lengths_{i}}},')
    lines.append("};")
    lines.append(f'static const char {identifier}_sha256[]="{value["sha256"]}";')
    return "\n".join(lines) + "\n"


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("elf", type=Path)
    parser.add_argument("--objdump", default="llvm-objdump")
    parser.add_argument("--c-id")
    parser.add_argument("--output", type=Path)
    args = parser.parse_args()
    value = profile(args.elf, args.objdump)
    result = c_profile(value, args.c_id) if args.c_id else json.dumps(value, indent=2) + "\n"
    if args.output:
        args.output.write_text(result)
    else:
        print(result, end="")


if __name__ == "__main__":
    main()
