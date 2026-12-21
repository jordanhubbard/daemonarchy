#!/usr/bin/env python3
"""Unit tests for tools/linuxabi/audit.py and pkgs/kernel/linuxabi/abi-matrix.json."""

from __future__ import annotations

import importlib.util
import json
from pathlib import Path
import struct
import sys
import tempfile
import unittest

AUDIT_PY = Path(sys.argv[1])
MATRIX_JSON = Path(sys.argv[2])
sys.argv = [sys.argv[0]]

spec = importlib.util.spec_from_file_location("linuxabi_audit", AUDIT_PY)
audit = importlib.util.module_from_spec(spec)
assert spec and spec.loader
spec.loader.exec_module(audit)


def build_synthetic_linux_elf64(
    *,
    e_machine: int = 62,
    interp: str = "/lib64/ld-linux-x86-64.so.2",
    symbols: list[str] = (),
    strings: list[str] = (),
) -> bytes:
    """Construct a minimal valid ELF64 file with PT_INTERP, SHT_DYNSYM, SHT_STRTAB, and payload strings."""
    # Sections: [0]=NULL, [1]=.dynstr (SHT_STRTAB), [2]=.dynsym (SHT_DYNSYM)
    dynstr = bytearray(b"\x00")
    sym_offsets = [0]
    for s in symbols:
        sym_offsets.append(len(dynstr))
        dynstr.extend(s.encode("utf-8") + b"\x00")

    dynsym = bytearray()
    for off in sym_offsets:
        dynsym.extend(struct.pack("<IBBHQQ", off, 0, 0, 0, 0, 0))

    interp_bytes = interp.encode("utf-8") + b"\x00"
    payload = b"\x00".join(s.encode("ascii") for s in strings) + b"\x00"

    ehdr_sz = 64
    phdr_sz = 56
    interp_off = ehdr_sz + phdr_sz
    dynstr_off = interp_off + len(interp_bytes)
    dynsym_off = dynstr_off + len(dynstr)
    payload_off = dynsym_off + len(dynsym)
    shdr_off = payload_off + len(payload)

    ident = bytes([0x7F, ord("E"), ord("L"), ord("F"), 2, 1, 1, 3]) + b"\x00" * 8
    ehdr = ident + struct.pack(
        "<HHIQQQIHHHHHH",
        3,
        e_machine,
        1,
        0,
        ehdr_sz,
        shdr_off,
        0,
        ehdr_sz,
        phdr_sz,
        1,
        64,
        3,
        0,
    )
    phdr = struct.pack("<IIQQQQQQ", audit.PT_INTERP, 4, interp_off, 0, 0, len(interp_bytes), len(interp_bytes), 1)
    sh_null = struct.pack("<IIQQQQIIQQ", 0, 0, 0, 0, 0, 0, 0, 0, 0, 0)
    sh_str = struct.pack("<IIQQQQIIQQ", 0, audit.SHT_STRTAB, 0, 0, dynstr_off, len(dynstr), 0, 0, 1, 0)
    sh_sym = struct.pack("<IIQQQQIIQQ", 0, audit.SHT_DYNSYM, 0, 0, dynsym_off, len(dynsym), 1, 0, 8, 24)
    return ehdr + phdr + interp_bytes + bytes(dynstr) + bytes(dynsym) + payload + sh_null + sh_str + sh_sym


class LinuxAbiAuditTest(unittest.TestCase):
    def test_matrix_validates_cleanly(self):
        matrix = json.loads(MATRIX_JSON.read_text(encoding="utf-8"))
        self.assertEqual(audit.validate_matrix(matrix), [])
        p0_names = {s["name"] for s in matrix["syscalls"] if s["priority"] == "P0"}
        for required in ("unshare", "setns", "pivot_root", "openat2", "clone3", "mount", "seccomp", "pidfd_open", "umount2"):
            self.assertIn(required, p0_names)

    def test_diff_syscalls_parses_amd64_and_arm64(self):
        lx86 = audit.parse_linux_x86_tbl(
            "0 common read sys_read\n272 common unshare sys_unshare\n462 common mseal sys_mseal\n"
        )
        fb86 = audit.parse_freebsd_master(
            "0 AUE_NULL NOPROTO { int read(int fd); }\n"
            "272 AUE_NULL STD { int linux_unshare(void); }\n",
            audit.parse_dummies(["DUMMY(unshare);"]),
        )
        res = audit.diff_syscalls(lx86, fb86)
        self.assertEqual(res["counts"], {"implemented": 1, "dummy": 1, "unimpl": 0, "missing": 1})

        larm = audit.parse_linux_arm64_unistd(
            "#define __NR_umount2 39\n"
            "#if defined(__SYSCALL_COMPAT) || __BITS_PER_LONG == 32\n"
            "#define __NR_clock_gettime64 403\n"
            "#endif\n"
            "#define __NR_syscalls 463\n"
        )
        self.assertEqual(larm, {39: "umount2"})

    def test_audit_binary_detects_container_p0_gaps_and_arm64_parity(self):
        matrix = json.loads(MATRIX_JSON.read_text(encoding="utf-8"))
        with tempfile.TemporaryDirectory() as tmp:
            t = Path(tmp)
            runc_bin = t / "runc-amd64"
            runc_bin.write_bytes(
                build_synthetic_linux_elf64(
                    e_machine=62,
                    symbols=["unshare", "setns", "openat2", "pidfd_open", "umount2"],
                    strings=["GLIBC_2.38", "/proc/self/cgroup", "/sys/fs/cgroup", "/proc/self/uid_map"],
                )
            )
            rep = audit.audit_binary_against_matrix(audit.extract_elf64_symbols_and_strings(runc_bin), matrix)
            self.assertEqual(rep["arch"], "amd64")
            self.assertEqual(rep["verdict"], "BLOCKED_P0")
            self.assertEqual(rep["glibc_versions"], ["GLIBC_2.38"])
            gap_names = {g["syscall"] for g in rep["syscall_gaps"]}
            self.assertEqual(gap_names, {"unshare", "setns", "openat2", "pidfd_open"})
            # umount2 is implemented on amd64, so it should NOT be flagged there.
            self.assertNotIn("umount2", gap_names)
            vfs_nodes = {g["matrix_node"] for g in rep["vfs_gaps"]}
            self.assertIn("/proc/<pid>/cgroup", vfs_nodes)
            self.assertIn("/sys/fs/cgroup", vfs_nodes)
            self.assertIn("/proc/<pid>/uid_map", vfs_nodes)

            # On aarch64, umount2 IS unimpl today and must be caught!
            arm_bin = t / "runc-arm64"
            arm_bin.write_bytes(
                build_synthetic_linux_elf64(
                    e_machine=183,
                    interp="/lib/ld-linux-aarch64.so.1",
                    symbols=["umount2"],
                )
            )
            arm_rep = audit.audit_binary_against_matrix(audit.extract_elf64_symbols_and_strings(arm_bin), matrix)
            self.assertEqual(arm_rep["arch"], "aarch64")
            self.assertEqual(arm_rep["verdict"], "BLOCKED_P0")
            self.assertEqual([g["syscall"] for g in arm_rep["syscall_gaps"]], ["umount2"])

    def test_inline_static_syscall_scanners_for_amd64_and_aarch64(self):
        # x86_64: mov eax, 430 (fsopen); syscall
        x86_code = b"\xb8" + struct.pack("<I", 430) + b"\x0f\x05"
        self.assertEqual(audit.scan_x86_64_inline_syscalls(x86_code), {430})
        # aarch64: mov w8, #39 (umount2); svc #0
        arm_code = struct.pack("<II", 0x52800008 | (39 << 5), 0xD4000001)
        self.assertEqual(audit.scan_arm64_inline_syscalls(arm_code), {39})


if __name__ == "__main__":
    unittest.main()
