#!/usr/bin/env python3
"""Host-runnable contract test tying tests/linuxabi/linuxabi_conformance.c to pkgs/kernel/linuxabi/abi-matrix.json."""

from __future__ import annotations

import json
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
CONFORMANCE_C = ROOT / "tests/linuxabi/linuxabi_conformance.c"
MATRIX_JSON = ROOT / "pkgs/kernel/linuxabi/abi-matrix.json"


class LinuxAbiConformanceContractTest(unittest.TestCase):
    def test_every_probe_maps_to_abi_matrix_and_matches_syscall_numbers(self):
        c_src = CONFORMANCE_C.read_text(encoding="utf-8")
        matrix = json.loads(MATRIX_JSON.read_text(encoding="utf-8"))

        known_refs = (
            {s["name"] for s in matrix["syscalls"]}
            | {c["path"] for c in matrix["cgroup2_files"]}
            | {v["path"] for v in matrix["virtual_fs_nodes"]}
        )

        # Verify every probe_* call references a canonical abi-matrix.json entry.
        refs = re.findall(
            r'probe_(?:file_readable|dir_exists|syscall_not_enosys)\(\s*"([^"]+)",\s*"([^"]+)",\s*"(P[012])"',
            c_src,
        )
        self.assertGreaterEqual(len(refs), 18, "expected at least 18 conformance probes")
        seen_ids = set()
        for probe_id, matrix_ref, priority in refs:
            self.assertNotIn(probe_id, seen_ids, f"duplicate probe id {probe_id}")
            seen_ids.add(probe_id)
            self.assertIn(matrix_ref, known_refs, f"{probe_id}: unknown matrix_ref {matrix_ref!r}")
            self.assertIn(priority, ("P0", "P1", "P2"))

        # Verify every #define NR_* matches abi-matrix.json for both amd64 and aarch64.
        amd64_block = re.search(r"#if defined\(__x86_64__\)(.*?)#elif defined\(__aarch64__\)", c_src, re.S)
        arm64_block = re.search(r"#elif defined\(__aarch64__\)(.*?)#else", c_src, re.S)
        self.assertIsNotNone(amd64_block)
        self.assertIsNotNone(arm64_block)

        by_name = {s["name"].upper(): s for s in matrix["syscalls"]}
        for arch_key, block in (("amd64_nr", amd64_block.group(1)), ("arm64_nr", arm64_block.group(1))):
            defines = re.findall(r"#define\s+NR_([A-Z0-9_]+)\s+(\d+)", block)
            self.assertGreaterEqual(len(defines), 12)
            for sc_upper, nr_str in defines:
                self.assertIn(sc_upper, by_name, f"NR_{sc_upper} missing from abi-matrix.json")
                self.assertEqual(
                    int(nr_str),
                    by_name[sc_upper][arch_key],
                    f"NR_{sc_upper} mismatch for {arch_key}",
                )


if __name__ == "__main__":
    unittest.main()
