#!/usr/bin/env python3
"""Unit and integration tests for the Daemonarchy 1.7 unified monorepo build/Nix pipeline (MONO-001)."""

from __future__ import annotations

import importlib.util
import json
from pathlib import Path
import re
import struct
import subprocess
import sys
import tempfile
import unittest

# Arguments passed from Bazel sh_test when run via `bazel test //build/tests:unified_pipeline_test`.
REPORT_JSON = Path(sys.argv[1])
PACKAGES_NIX = Path(sys.argv[2])
NAMES_TSV = Path(sys.argv[3])
UNRESOLVED_TXT = Path(sys.argv[4])
TOOL_MANIFEST_HINT = sys.argv[5]
ABI_FINGERPRINT = Path(sys.argv[6])
KBI_HINT = sys.argv[7]
STAGE_PY = Path(sys.argv[8])
INDEX_PY = Path(sys.argv[9])
UPSTREAM_MANIFEST = Path(sys.argv[10])

# Strip Bazel args before unittest parses argv.
sys.argv = [sys.argv[0]]


def load_module(name: str, path: Path):
    spec = importlib.util.spec_from_file_location(name, path)
    mod = importlib.util.module_from_spec(spec)
    assert spec and spec.loader
    spec.loader.exec_module(mod)
    return mod


stage_mod = load_module("daemonarchy_stage", STAGE_PY)


def build_synthetic_elf64(
    *,
    little_endian: bool = True,
    needed: list[str] = (),
    soname: str | None = None,
    runpath: str | None = None,
) -> bytes:
    """Build a minimal valid ELF64 binary with PT_LOAD + PT_DYNAMIC for deterministic parser tests."""
    endian = "<" if little_endian else ">"
    ei_data = 1 if little_endian else 2

    # Build DT_STRTAB content starting with NUL byte.
    strtab = bytearray(b"\x00")

    def intern(text: str) -> int:
        off = len(strtab)
        strtab.extend(text.encode("utf-8") + b"\x00")
        return off

    dyn_entries: list[tuple[int, int]] = []
    for n in needed:
        dyn_entries.append((stage_mod.DT_NEEDED, intern(n)))
    if soname:
        dyn_entries.append((stage_mod.DT_SONAME, intern(soname)))
    if runpath:
        dyn_entries.append((stage_mod.DT_RUNPATH, intern(runpath)))

    ehdr_size = 64
    phdr_size = 56
    phnum = 2
    dyn_off = ehdr_size + phdr_size * phnum
    # Reserve space for entries + DT_STRTAB + DT_STRSZ + DT_NULL.
    dyn_count = len(dyn_entries) + 3
    dyn_size = dyn_count * 16
    strtab_off = dyn_off + dyn_size
    strtab_vaddr = 0x400000 + strtab_off
    dyn_entries.append((stage_mod.DT_STRTAB, strtab_vaddr))
    dyn_entries.append((stage_mod.DT_STRSZ, len(strtab)))
    dyn_entries.append((stage_mod.DT_NULL, 0))

    total_size = strtab_off + len(strtab)
    ident = bytes([0x7F, ord("E"), ord("L"), ord("F"), 2, ei_data, 1, 9]) + b"\x00" * 8
    ehdr = ident + struct.pack(
        endian + "HHIQQQIHHHHHH",
        3,  # ET_DYN
        62,  # EM_X86_64
        1,  # EV_CURRENT
        0,  # e_entry
        ehdr_size,  # e_phoff
        0,  # e_shoff
        0,  # e_flags
        ehdr_size,
        phdr_size,
        phnum,
        0,
        0,
        0,
    )
    ph_load = struct.pack(
        endian + "IIQQQQQQ",
        stage_mod.PT_LOAD,
        5,  # PF_R | PF_X
        0,
        0x400000,
        0x400000,
        total_size,
        total_size,
        0x1000,
    )
    ph_dyn = struct.pack(
        endian + "IIQQQQQQ",
        stage_mod.PT_DYNAMIC,
        6,  # PF_R | PF_W
        dyn_off,
        0x400000 + dyn_off,
        0x400000 + dyn_off,
        dyn_size,
        dyn_size,
        8,
    )
    dyn_blob = b"".join(struct.pack(endian + "qQ", t, v) for t, v in dyn_entries)
    return ehdr + ph_load + ph_dyn + dyn_blob + bytes(strtab)


class UnifiedMonorepoPipelineTest(unittest.TestCase):
    def test_unified_index_resolves_mixed_provenance_and_kbi(self):
        self.assertEqual(UNRESOLVED_TXT.read_text(encoding="utf-8").strip(), "")
        report = json.loads(REPORT_JSON.read_text(encoding="utf-8"))
        self.assertEqual(report["schema"], "daemonarchy/unified-package-index@1")
        self.assertEqual(report["unresolved_count"], 0)
        self.assertEqual(report["package_count"], 7)

        pkgs = report["packages"]
        # Upstream-built packages depend directly on in-tree core library in the same graph.
        self.assertIn("sample-core-lib", pkgs["sample-upstream"]["deps"])
        self.assertIn("sample-core-lib", pkgs["sample-upstream-legacy"]["deps"])
        self.assertIn("sample-core-lib", pkgs["sample-core-tool"]["deps"])
        # Linux-ABI driver resolves its KBI requirement to sample-kernel.
        self.assertIn("sample-kernel", pkgs["sample-linux-drv"]["deps"])
        self.assertEqual(len(pkgs["sample-linux-drv"]["kbi_requires"]), 1)
        self.assertTrue(pkgs["sample-linux-drv"]["kbi_requires"][0].startswith("linuxdrv:"))
        # Real system-shims package is in the same unified index.
        self.assertIn("system-shims", pkgs)
        self.assertEqual(pkgs["system-shims"]["owner"], "package-engine")
        self.assertEqual(pkgs["system-shims"]["stratum"], "system")

        # Reverse SBOM index & multi-version coexistence audit.
        sbom = report["compiled_deps_index"]
        self.assertEqual(
            sbom["cargo:serde@1.0.215"]["used_by"],
            ["sample-upstream", "sample-upstream-legacy"],
        )
        self.assertEqual(sbom["cargo:syn@2.0.90"]["used_by"], ["sample-upstream"])
        self.assertEqual(sbom["cargo:syn@1.0.109"]["used_by"], ["sample-upstream-legacy"])
        self.assertEqual(sbom["in-tree:linuxdrv-alloc@1.7.0"]["used_by"], ["sample-linux-drv"])
        self.assertEqual(report["multi_version_deps"], {"cargo:syn": ["1.0.109", "2.0.90"]})
        self.assertEqual(report["strata"]["kernel"], ["sample-kernel", "sample-linux-drv"])
        self.assertEqual(report["strata"]["core"], ["sample-core-lib", "sample-core-tool"])
        self.assertEqual(report["strata"]["system"], ["system-shims"])
        self.assertEqual(report["strata"]["app"], ["sample-upstream", "sample-upstream-legacy"])

        # Generated packages.nix references every package in one attribute set.
        nix_text = PACKAGES_NIX.read_text(encoding="utf-8")
        for pname in (
            "sample-core-lib",
            "sample-core-tool",
            "sample-upstream",
            "sample-kernel",
            "sample-linux-drv",
            "system-shims",
        ):
            self.assertIn(f'"{pname}" = import ', nix_text)

        # Unified pkg-names.tsv exposes aliases for both shims and upstream packages.
        names = {
            line.split("\t")[0]: line.split("\t")
            for line in NAMES_TSV.read_text(encoding="utf-8").splitlines()
            if line.strip()
        }
        self.assertEqual(names["make"][2], "system-shims")
        self.assertEqual(names["pkg"][2], "system-shims")
        self.assertEqual(names["up-tool"][2], "sample-upstream")
        self.assertEqual(names["sample-drv"][2], "sample-linux-drv")

    def test_abi_fingerprint_format(self):
        abi = ABI_FINGERPRINT.read_text(encoding="utf-8").strip()
        self.assertRegex(abi, r"^daemonarchy1\.7-(amd64|aarch64)-[0-9a-f]{12}$")

    def test_every_package_owner_is_a_declared_literate_ai_component(self):
        declared = {p.parent.name for p in Path("components").glob("*/component.md")}
        self.assertTrue(declared, "expected Literate AI components under components/")
        report = json.loads(REPORT_JSON.read_text(encoding="utf-8"))
        for pname, meta in report["packages"].items():
            self.assertIn(
                meta["owner"],
                declared,
                f"package {pname!r} declares unknown Literate AI component {meta['owner']!r}",
            )

    def test_setuid_mode_stripped_for_store_and_preserved_in_manifest(self):
        manifest_path = Path(TOOL_MANIFEST_HINT)
        text = manifest_path.read_text(encoding="utf-8")
        self.assertIn("f 0555 4755 usr/bin/sample-tool", text)

    def test_upstream_modes_and_owner_reach_the_manifest(self):
        rows = UPSTREAM_MANIFEST.read_text(encoding="utf-8").splitlines()
        self.assertIn("f 0555 4111 usr/bin/up-tool", rows)
        self.assertIn("o root wheel usr/bin/up-tool", rows)

    def test_kbi_digest_matches_driver_requirement(self):
        expected_digest = Path(KBI_HINT).read_text(encoding="utf-8").strip()
        self.assertRegex(expected_digest, r"^[0-9a-f]{64}$")
        report = json.loads(REPORT_JSON.read_text(encoding="utf-8"))
        self.assertEqual(
            report["packages"]["sample-linux-drv"]["kbi_requires"],
            [f"linuxdrv:{expected_digest}"],
        )
        self.assertEqual(
            report["packages"]["sample-kernel"]["kbi_provides"],
            [f"linuxdrv:{expected_digest}"],
        )

    def test_elf64_parser_both_endianness_and_runpath_guard(self):
        with tempfile.TemporaryDirectory() as tmp:
            t = Path(tmp)
            for le in (True, False):
                elf = t / f"libdemo_{'le' if le else 'be'}.so.1"
                elf.write_bytes(
                    build_synthetic_elf64(
                        little_endian=le,
                        needed=["libutil.so.10", "libc.so.7"],
                        soname="libdemo.so.1",
                        runpath="/usr/lib",
                    )
                )
                needed, sonames, rps = stage_mod.parse_elf64_dynamic(elf)
                self.assertEqual(needed, ["libutil.so.10", "libc.so.7"])
                self.assertEqual(sonames, ["libdemo.so.1"])
                self.assertEqual(rps, ["/usr/lib"])
                stage_mod.check_runpaths("usr/lib/libdemo.so.1", rps)

            bad = t / "bad_runpath"
            bad.write_bytes(
                build_synthetic_elf64(needed=["libc.so.7"], runpath="/work/bazel-out/freebsd/bin")
            )
            _, _, bad_rps = stage_mod.parse_elf64_dynamic(bad)
            with self.assertRaises(ValueError):
                stage_mod.check_runpaths("usr/bin/bad", bad_rps)

    def test_stage_rejects_traversal_and_resolves_elf_sonames_deterministically(self):
        with tempfile.TemporaryDirectory() as tmp:
            t = Path(tmp)
            lib_bin = t / "libfoo.so.1"
            lib_bin.write_bytes(build_synthetic_elf64(soname="libfoo.so.1"))
            app_bin = t / "foo"
            app_bin.write_bytes(build_synthetic_elf64(needed=["libfoo.so.1"]))

            # Traversal must fail closed.
            bad_spec = t / "bad.spec"
            bad_spec.write_text(f"cp\t{app_bin}\t../escape/foo\t0555\n", encoding="utf-8")
            proc = subprocess.run(
                [
                    sys.executable,
                    str(STAGE_PY),
                    "--pname", "bad", "--version", "1", "--origin", "pkgs/bad", "--owner", "package-engine",
                    "--spec", str(bad_spec),
                    "--out-tree", str(t / "bad_tree"),
                    "--out-tar", str(t / "bad.tar"),
                    "--out-manifest", str(t / "bad.list"),
                    "--out-needs", str(t / "bad.needs"),
                    "--out-provides", str(t / "bad.prov"),
                    "--out-rdeps", str(t / "bad.rdeps"),
                    "--out-meta", str(t / "bad.meta.json"),
                ],
                capture_output=True,
                text=True,
            )
            self.assertNotEqual(proc.returncode, 0)

            # Stage libfoo and foo, then verify deterministic tar bytes and full SONAME closure.
            def stage_one(name: str, spec_line: str, suffix: str) -> Path:
                sp = t / f"{name}_{suffix}.spec"
                sp.write_text(spec_line, encoding="utf-8")
                meta = t / f"{name}_{suffix}.meta.json"
                subprocess.run(
                    [
                        sys.executable,
                        str(STAGE_PY),
                        "--pname", name, "--version", "1.0", "--origin", f"pkgs/core/{name}",
                        "--owner", "package-engine",
                        "--spec", str(sp),
                        "--out-tree", str(t / f"{name}_{suffix}_tree"),
                        "--out-tar", str(t / f"{name}_{suffix}.tar"),
                        "--out-manifest", str(t / f"{name}_{suffix}.list"),
                        "--out-needs", str(t / f"{name}_{suffix}.needs"),
                        "--out-provides", str(t / f"{name}_{suffix}.prov"),
                        "--out-rdeps", str(t / f"{name}_{suffix}.rdeps"),
                        "--out-meta", str(meta),
                    ],
                    check=True,
                )
                return meta

            lib_meta_1 = stage_one("libfoo", f"cp\t{lib_bin}\tusr/lib/libfoo.so.1\t0444\n", "1")
            lib_meta_2 = stage_one("libfoo", f"cp\t{lib_bin}\tusr/lib/libfoo.so.1\t0444\n", "2")
            self.assertEqual((t / "libfoo_1.tar").read_bytes(), (t / "libfoo_2.tar").read_bytes())

            app_meta = stage_one("foo", f"cp\t{app_bin}\tusr/bin/foo\t0555\n", "1")
            lst = t / "idx.list"
            lst.write_text(f"libfoo\t{lib_meta_1}\nfoo\t{app_meta}\n", encoding="utf-8")
            subprocess.run(
                [
                    sys.executable,
                    str(INDEX_PY),
                    "--list", str(lst),
                    "--out-nix", str(t / "ok.nix"),
                    "--out-unresolved", str(t / "ok.unres"),
                    "--out-report", str(t / "ok.report.json"),
                    "--out-names", str(t / "ok.names.tsv"),
                ],
                check=True,
            )
            ok_rep = json.loads((t / "ok.report.json").read_text(encoding="utf-8"))
            self.assertEqual(ok_rep["packages"]["foo"]["deps"], ["libfoo"])

            # Fail-closed checks: missing SONAME, duplicate SONAME, KBI mismatch.
            def run_index_expect_fail(metas: list[tuple[str, dict]]) -> str:
                lines = []
                for d, m in metas:
                    mp = t / f"neg_{d}.json"
                    mp.write_text(json.dumps(m), encoding="utf-8")
                    lines.append(f"{d}\t{mp}")
                nl = t / "neg.list"
                nl.write_text("\n".join(lines) + "\n", encoding="utf-8")
                res = subprocess.run(
                    [
                        sys.executable,
                        str(INDEX_PY),
                        "--list", str(nl),
                        "--out-nix", str(t / "neg.nix"),
                        "--out-unresolved", str(t / "neg.unres"),
                        "--out-report", str(t / "neg.report.json"),
                        "--out-names", str(t / "neg.names.tsv"),
                    ],
                    capture_output=True,
                    text=True,
                )
                self.assertNotEqual(res.returncode, 0)
                return (t / "neg.unres").read_text(encoding="utf-8")

            base_meta = lambda p, **kw: {
                "pname": p, "version": "1", "origin": f"pkgs/{p}", "owner": "package-engine",
                "stratum": "system", "aliases": [], "rdeps": [], "compiled_deps": [],
                "needs": [], "provides": [], "kbi_requires": [], "kbi_provides": [], **kw,
            }
            self.assertIn("missing-soname\tapp\tlibmissing.so.9", run_index_expect_fail([
                ("app", base_meta("app", needs=["libmissing.so.9"])),
            ]))
            self.assertIn("duplicate-soname\tlibdup.so.1", run_index_expect_fail([
                ("p1", base_meta("p1", provides=["libdup.so.1"])),
                ("p2", base_meta("p2", provides=["libdup.so.1"])),
            ]))
            self.assertIn("missing-kbi\tdrv\tlinuxdrv:deadbeef", run_index_expect_fail([
                ("kern", base_meta("kern", stratum="kernel", kbi_provides=["linuxdrv:cafebabe"])),
                ("drv", base_meta("drv", stratum="kernel", kbi_requires=["linuxdrv:deadbeef"])),
            ]))
            self.assertIn("stratum-violation\tcore-lib(core)\tuser-app(app)", run_index_expect_fail([
                ("core-lib", base_meta("core-lib", stratum="core", rdeps=["user-app"])),
                ("user-app", base_meta("user-app", stratum="app")),
            ]))
            self.assertIn("ecosystem-violation\tkern-drv(kernel)\tcargo:tokio@1.42.0", run_index_expect_fail([
                ("kern-drv", base_meta("kern-drv", stratum="kernel", compiled_deps=["cargo:tokio@1.42.0:MIT"])),
            ]))
            self.assertIn("ecosystem-violation\tlibc(core)\tpypi:requests@2.32.0", run_index_expect_fail([
                ("libc", base_meta("libc", stratum="core", compiled_deps=["pypi:requests@2.32.0:Apache-2.0"])),
            ]))


if __name__ == "__main__":
    unittest.main()
