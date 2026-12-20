#!/usr/bin/env python3
"""Linux ABI gap analyzer and Linux ELF binary auditor for Daemonarchy 1.7 (DOCKER-001, MONO-001).

Subcommands:
  check-matrix   Validate kernel/linuxabi/abi-matrix.json schema and coverage invariants.
  diff-syscalls  Diff FreeBSD Linuxulator syscalls.master + linux_dummy*.c against Linux 6.12 tables.
  audit-binary   Statically inspect a Linux ELF64 binary (symbols, GLIBC versions, /proc & /sys strings)
                 and report exact P0/P1/P2/DEFERRED compatibility gaps against abi-matrix.json.
"""

from __future__ import annotations

import argparse
import json
from pathlib import Path
import re
import struct
import sys

ELF_MAGIC = b"\x7fELF"
ELFCLASS64 = 2
ELFDATA2LSB = 1
ELFDATA2MSB = 2
SHT_DYNSYM = 11
SHT_STRTAB = 3
PT_INTERP = 3

VALID_PRIORITIES = {"P0", "P1", "P2", "DEFERRED"}
VALID_STATES = {"implemented", "partial", "stub", "dummy", "unimpl", "missing"}

# Well-known Linux libc / runtime wrapper symbol names that map directly to matrix syscalls.
SYMBOL_TO_SYSCALL = {
    "unshare": "unshare",
    "setns": "setns",
    "pivot_root": "pivot_root",
    "openat2": "openat2",
    "clone3": "clone3",
    "seccomp": "seccomp",
    "capget": "capget",
    "capset": "capset",
    "pidfd_open": "pidfd_open",
    "pidfd_send_signal": "pidfd_send_signal",
    "pidfd_getfd": "pidfd_getfd",
    "fsopen": "fsopen",
    "fsconfig": "fsconfig",
    "fsmount": "fsmount",
    "open_tree": "open_tree",
    "move_mount": "move_mount",
    "mount_setattr": "mount_setattr",
    "signalfd": "signalfd4",
    "signalfd4": "signalfd4",
    "preadv2": "preadv2",
    "pwritev2": "pwritev2",
    "execveat": "execveat",
    "futex_waitv": "futex_waitv",
    "fchmodat2": "fchmodat2",
    "process_vm_readv": "process_vm_readv",
    "process_vm_writev": "process_vm_writev",
    "io_uring_setup": "io_uring_setup",
    "io_uring_enter": "io_uring_enter",
    "io_uring_register": "io_uring_register",
    "landlock_create_ruleset": "landlock_create_ruleset",
    "landlock_add_rule": "landlock_add_rule",
    "landlock_restrict_self": "landlock_restrict_self",
    "bpf": "bpf",
    "userfaultfd": "userfaultfd",
    "umount2": "umount2",
    "mseal": "mseal",
    "statmount": "statmount",
    "listmount": "listmount",
}


def parse_linux_x86_tbl(text: str) -> dict[int, str]:
    out: dict[int, str] = {}
    for raw in text.splitlines():
        line = raw.strip()
        if not line or line.startswith("#"):
            continue
        parts = line.split()
        if len(parts) >= 3 and parts[1] in ("common", "64"):
            out[int(parts[0])] = parts[2]
    return out


def parse_linux_arm64_unistd(text: str) -> dict[int, str]:
    out: dict[int, str] = {}
    # Stack entries: None = neutral guard, True = skip block, False = keep block
    skip_stack: list[bool | None] = []
    for raw in text.splitlines():
        line = raw.strip()
        if line.startswith("#if"):
            if "__BITS_PER_LONG == 32" in line:
                skip_stack.append(True)
            elif "__BITS_PER_LONG == 64" in line:
                skip_stack.append(False)
            else:
                skip_stack.append(None)
            continue
        if line.startswith("#else") and skip_stack:
            if skip_stack[-1] is not None:
                skip_stack[-1] = not skip_stack[-1]
            continue
        if line.startswith("#endif") and skip_stack:
            skip_stack.pop()
            continue
        if any(s is True for s in skip_stack):
            continue
        m = re.match(r"^#define\s+__NR(?:3264)?_(\w+)\s+(\d+)", line)
        if not m:
            continue
        name, num = m.group(1), int(m.group(2))
        if name in ("syscalls", "arch_specific_syscall") or name.endswith("_time64"):
            continue
        out[num] = name
    return out


def parse_dummies(texts: list[str]) -> set[str]:
    dummies: set[str] = set()
    for text in texts:
        for m in re.finditer(r"DUMMY\(\s*(\w+)\s*\)", text):
            dummies.add(m.group(1))
    return dummies


def parse_freebsd_master(text: str, dummies: set[str]) -> dict[int, tuple[str, str]]:
    entries = re.findall(
        r"(?m)^(\d+)\s+\S+\s+(STD|NOPROTO|UNIMPL|OBSOL|COMPAT\w*)\s*(?:\{([^}]*)\}|([^\n]*))",
        text,
    )
    out: dict[int, tuple[str, str]] = {}
    for num_s, kind, body, rest in entries:
        num = int(num_s)
        if kind == "UNIMPL":
            out[num] = ("unimpl", (rest or body).strip())
            continue
        m = re.search(r"(\w+)\s*\(", body)
        fn = m.group(1) if m else (rest or "").strip()
        short = fn[6:] if fn.startswith("linux_") else fn
        if short in dummies:
            out[num] = ("dummy", short)
        else:
            out[num] = ("implemented", short)
    return out


def diff_syscalls(linux_tbl: dict[int, str], fbsd_tbl: dict[int, tuple[str, str]]) -> dict:
    buckets: dict[str, list[dict]] = {
        "implemented": [],
        "dummy": [],
        "unimpl": [],
        "missing": [],
    }
    for num, name in sorted(linux_tbl.items()):
        if num not in fbsd_tbl:
            buckets["missing"].append({"nr": num, "name": name})
        else:
            state, fbsd_name = fbsd_tbl[num]
            buckets[state].append({"nr": num, "name": name, "freebsd_name": fbsd_name})
    return {
        "linux_total": len(linux_tbl),
        "counts": {k: len(v) for k, v in buckets.items()},
        "buckets": buckets,
    }


def extract_elf64_symbols_and_strings(path: Path) -> dict:
    """Pure-Python static inspection of a Linux ELF64 executable or shared library."""
    data = path.read_bytes()
    if len(data) < 64 or data[:4] != ELF_MAGIC or data[4] != ELFCLASS64:
        raise ValueError(f"{path}: not an ELF64 file")
    endian = "<" if data[5] == ELFDATA2LSB else ">" if data[5] == ELFDATA2MSB else None
    if endian is None:
        raise ValueError(f"{path}: invalid ELF endianness")

    e_type, e_machine, _, _, e_phoff, e_shoff, _, _, e_phentsize, e_phnum, e_shentsize, e_shnum, _ = (
        struct.unpack_from(endian + "HHIQQQIHHHHHH", data, 16)
    )
    arch = {62: "amd64", 183: "aarch64"}.get(e_machine, f"machine-{e_machine}")

    # Extract PT_INTERP if present.
    interp = ""
    if e_phoff and e_phentsize >= 56:
        for i in range(e_phnum):
            off = e_phoff + i * e_phentsize
            if off + 56 > len(data):
                break
            p_type, _, p_offset, _, _, p_filesz, _, _ = struct.unpack_from(endian + "IIQQQQQQ", data, off)
            if p_type == PT_INTERP and p_offset + p_filesz <= len(data):
                interp = data[p_offset : p_offset + p_filesz].split(b"\x00", 1)[0].decode(
                    "utf-8", errors="replace"
                )

    # Extract undefined/imported dynamic symbols from SHT_DYNSYM if section headers exist.
    dynsyms: set[str] = set()
    if e_shoff and e_shentsize >= 64 and e_shnum > 0:
        sections = []
        for i in range(e_shnum):
            off = e_shoff + i * e_shentsize
            if off + 64 > len(data):
                break
            sh_name, sh_type, _, _, sh_offset, sh_size, sh_link, _, _, sh_entsize = struct.unpack_from(
                endian + "IIQQQQIIQQ", data, off
            )
            sections.append((sh_type, sh_offset, sh_size, sh_link, sh_entsize))
        for sh_type, sh_offset, sh_size, sh_link, sh_entsize in sections:
            if sh_type == SHT_DYNSYM and sh_entsize >= 24 and 0 <= sh_link < len(sections):
                _, str_off, str_sz, _, _ = sections[sh_link]
                strtab = data[str_off : str_off + str_sz]
                pos = sh_offset
                end = min(len(data), sh_offset + sh_size)
                while pos + 24 <= end:
                    st_name = struct.unpack_from(endian + "I", data, pos)[0]
                    pos += sh_entsize
                    if st_name < len(strtab):
                        nul = strtab.find(b"\x00", st_name)
                        sym = strtab[st_name : len(strtab) if nul == -1 else nul].decode(
                            "utf-8", errors="replace"
                        )
                        if sym:
                            dynsyms.add(sym)

    # Extract printable ASCII tokens for GLIBC version tags and /proc or /sys references.
    ascii_tokens = [m.group(0).decode("ascii") for m in re.finditer(rb"[\x20-\x7e]{4,}", data)]
    glibc_versions = sorted(
        {m.group(0) for tok in ascii_tokens for m in re.finditer(r"GLIBC_\d+\.\d+(?:\.\d+)?", tok)}
    )
    proc_refs = sorted(
        {m.group(0) for tok in ascii_tokens for m in re.finditer(r"/proc/[A-Za-z0-9_./\-]+", tok)}
    )
    sys_refs = sorted(
        {m.group(0) for tok in ascii_tokens for m in re.finditer(r"/sys/[A-Za-z0-9_./\-]+", tok)}
    )

    return {
        "path": str(path),
        "arch": arch,
        "elf_type": e_type,
        "interp": interp,
        "dynsyms": sorted(dynsyms),
        "glibc_versions": glibc_versions,
        "proc_refs": proc_refs,
        "sys_refs": sys_refs,
    }


def match_virtual_path(ref: str, pattern: str) -> bool:
    regex = "^" + re.escape(pattern).replace(re.escape("<pid>"), r"(?:self|\d+|thread-self)").replace(r"\*", r"[^/]+")
    return bool(re.match(regex, ref))


def audit_binary_against_matrix(binary_info: dict, matrix: dict) -> dict:
    syscalls_by_name = {s["name"]: s for s in matrix["syscalls"]}
    arch = binary_info["arch"]
    state_key = "current_arm64" if arch == "aarch64" else "current_amd64"

    syscall_findings = []
    for sym in binary_info["dynsyms"]:
        base_sym = sym.split("@", 1)[0]
        sc_name = SYMBOL_TO_SYSCALL.get(base_sym)
        if sc_name and sc_name in syscalls_by_name:
            sc = syscalls_by_name[sc_name]
            state = sc[state_key]
            if state != "implemented":
                syscall_findings.append(
                    {
                        "symbol": sym,
                        "syscall": sc_name,
                        "state": state,
                        "priority": sc["priority"],
                        "category": sc["category"],
                    }
                )

    vfs_findings = []
    for ref in binary_info["proc_refs"] + binary_info["sys_refs"]:
        for node in matrix["virtual_fs_nodes"]:
            if not node["present"] and match_virtual_path(ref, node["path"]):
                vfs_findings.append(
                    {
                        "referenced_path": ref,
                        "matrix_node": node["path"],
                        "fs": node["fs"],
                        "priority": node["priority"],
                    }
                )

    all_priorities = [f["priority"] for f in syscall_findings + vfs_findings]
    if "P0" in all_priorities:
        verdict = "BLOCKED_P0"
    elif "P1" in all_priorities:
        verdict = "GAP_P1"
    elif "P2" in all_priorities or "DEFERRED" in all_priorities:
        verdict = "GAP_P2_OR_DEFERRED"
    else:
        verdict = "NO_KNOWN_STATIC_GAPS"

    return {
        "binary": binary_info["path"],
        "arch": arch,
        "interp": binary_info["interp"],
        "glibc_versions": binary_info["glibc_versions"],
        "verdict": verdict,
        "syscall_gaps": syscall_findings,
        "vfs_gaps": vfs_findings,
    }


def validate_matrix(matrix: dict) -> list[str]:
    errors: list[str] = []
    if matrix.get("schema") != "daemonarchy/linux-abi-matrix@1":
        errors.append("unexpected schema")
    if matrix.get("architectures") != ["amd64", "aarch64"]:
        errors.append("architectures must be ['amd64', 'aarch64']")

    seen_sc: set[str] = set()
    for sc in matrix.get("syscalls", []):
        name = sc.get("name", "")
        if not name or name in seen_sc:
            errors.append(f"duplicate or empty syscall {name!r}")
        seen_sc.add(name)
        if sc.get("priority") not in VALID_PRIORITIES:
            errors.append(f"{name}: invalid priority {sc.get('priority')!r}")
        for key in ("current_amd64", "current_arm64"):
            if sc.get(key) not in VALID_STATES:
                errors.append(f"{name}: invalid {key} {sc.get(key)!r}")
        if not sc.get("freebsd_backing"):
            errors.append(f"{name}: missing freebsd_backing")

    seen_cg: set[str] = set()
    for cg in matrix.get("cgroup2_files", []):
        p = cg.get("path", "")
        if not p or p in seen_cg:
            errors.append(f"duplicate or empty cgroup2 file {p!r}")
        seen_cg.add(p)
        if cg.get("priority") not in VALID_PRIORITIES:
            errors.append(f"cgroup2 {p}: invalid priority")

    seen_vfs: set[str] = set()
    for node in matrix.get("virtual_fs_nodes", []):
        p = node.get("path", "")
        if not p or p in seen_vfs:
            errors.append(f"duplicate or empty vfs node {p!r}")
        seen_vfs.add(p)
        if node.get("priority") not in VALID_PRIORITIES:
            errors.append(f"vfs {p}: invalid priority")
    return errors


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    sub = ap.add_subparsers(dest="cmd", required=True)

    p_chk = sub.add_parser("check-matrix")
    p_chk.add_argument("--matrix", required=True)

    p_diff = sub.add_parser("diff-syscalls")
    p_diff.add_argument("--arch", required=True, choices=["amd64", "arm64"])
    p_diff.add_argument("--linux-table", required=True)
    p_diff.add_argument("--freebsd-master", required=True)
    p_diff.add_argument("--dummy-file", action="append", default=[])

    p_bin = sub.add_parser("audit-binary")
    p_bin.add_argument("--matrix", required=True)
    p_bin.add_argument("binary")

    args = ap.parse_args()
    if args.cmd == "check-matrix":
        matrix = json.loads(Path(args.matrix).read_text(encoding="utf-8"))
        errs = validate_matrix(matrix)
        if errs:
            for e in errs:
                print(f"error: {e}", file=sys.stderr)
            return 1
        print(
            json.dumps(
                {
                    "ok": True,
                    "syscalls": len(matrix["syscalls"]),
                    "cgroup2_files": len(matrix["cgroup2_files"]),
                    "virtual_fs_nodes": len(matrix["virtual_fs_nodes"]),
                    "netlink_families": len(matrix["netlink_families"]),
                },
                sort_keys=True,
            )
        )
        return 0

    if args.cmd == "diff-syscalls":
        lt_text = Path(args.linux_table).read_text(encoding="utf-8")
        lt = parse_linux_x86_tbl(lt_text) if args.arch == "amd64" else parse_linux_arm64_unistd(lt_text)
        dummies = parse_dummies([Path(p).read_text(encoding="utf-8") for p in args.dummy_file])
        fb = parse_freebsd_master(Path(args.freebsd_master).read_text(encoding="utf-8"), dummies)
        print(json.dumps(diff_syscalls(lt, fb), indent=2, sort_keys=True))
        return 0

    if args.cmd == "audit-binary":
        matrix = json.loads(Path(args.matrix).read_text(encoding="utf-8"))
        info = extract_elf64_symbols_and_strings(Path(args.binary))
        report = audit_binary_against_matrix(info, matrix)
        print(json.dumps(report, indent=2, sort_keys=True))
        return 0

    return 2


if __name__ == "__main__":
    sys.exit(main())
