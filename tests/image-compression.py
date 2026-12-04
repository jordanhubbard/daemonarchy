#!/usr/bin/env python3
"""Image compression invocation controls; native byte/roundtrip proof is separate."""
import os
from pathlib import Path
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
PROGRAM = Path(os.environ.get("IMAGE_COMPRESSION_SCRIPT", ROOT / "scripts/compress-image.sh"))
GIB = 1024**3


class Compression(unittest.TestCase):
    def setUp(self):
        self.temporary = tempfile.TemporaryDirectory()
        self.addCleanup(self.temporary.cleanup)
        self.root = Path(self.temporary.name)
        self.bin = self.root / "bin"
        self.bin.mkdir()
        self.image = self.root / "image with spaces.iso"
        self.image.write_bytes(b"retained image fixture\n")
        self.log = self.root / "arguments"
        for name, body in {
            "sysctl": """#!/bin/sh
[ "$PROBE_EXIT" -eq 0 ] || exit "$PROBE_EXIT"
case "$2" in
    hw.ncpu) printf '%s\\n' "$FAKE_CPUS" ;;
    hw.physmem) printf '%s\\n' "$FAKE_MEMORY" ;;
    *) exit 1 ;;
esac
""",
            "xz": """#!/bin/sh
printf '%s\\0' "$@" > "$COMPRESSION_ARGUMENTS"
exit "$COMPRESSION_EXIT"
""",
        }.items():
            path = self.bin / name
            path.write_text(body)
            path.chmod(0o755)
        self.env = dict(os.environ, PATH=str(self.bin) + os.pathsep + os.environ["PATH"],
                        FAKE_CPUS="8", FAKE_MEMORY=str(32 * GIB - 30 * 1024**2),
                        PROBE_EXIT="0", COMPRESSION_EXIT="0",
                        COMPRESSION_ARGUMENTS=str(self.log))

    def invoke(self, *arguments):
        return subprocess.run(["sh", str(PROGRAM), *map(str, arguments)],
                              env=self.env, capture_output=True, timeout=10)

    def arguments(self):
        return self.log.read_bytes().rstrip(b"\0").decode().split("\0")

    def test_qualified_builder_gets_bounded_parallel_compression(self):
        self.assertEqual(self.invoke(self.image).returncode, 0)
        arguments = self.arguments()
        self.assertIn("-T7", arguments)
        self.assertIn("--memlimit-compress=40%", arguments)
        self.assertIn("--no-adjust", arguments)
        self.assertIn("-9", arguments)
        self.assertIn("-k", arguments)
        self.assertEqual(arguments[-1], str(self.image))

    def test_cpu_allocation_caps_the_memory_budget(self):
        self.env.update(FAKE_CPUS="2", FAKE_MEMORY=str(128 * GIB))
        self.assertEqual(self.invoke(self.image).returncode, 0)
        self.assertIn("-T2", self.arguments())

    def test_small_or_single_cpu_hosts_keep_automatic_threading(self):
        for cpus, memory in [(8, 8 * GIB - 30 * 1024**2), (8, 2 * GIB), (1, 32 * GIB)]:
            with self.subTest(cpus=cpus, memory=memory):
                self.env.update(FAKE_CPUS=str(cpus), FAKE_MEMORY=str(memory))
                self.assertEqual(self.invoke(self.image).returncode, 0)
                self.assertIn("-T0", self.arguments())
                self.assertNotIn("--memlimit-compress=40%", self.arguments())

    def test_unknown_hardware_keeps_automatic_threading(self):
        self.env["PROBE_EXIT"] = "1"
        self.assertEqual(self.invoke(self.image).returncode, 0)
        self.assertIn("-T0", self.arguments())

    def test_invalid_hardware_keeps_automatic_threading(self):
        for cpus, memory in [("invalid", str(32 * GIB)), ("0", str(32 * GIB)),
                             ("8", ""), ("8", "-1")]:
            with self.subTest(cpus=cpus, memory=memory):
                self.env.update(FAKE_CPUS=cpus, FAKE_MEMORY=memory)
                self.assertEqual(self.invoke(self.image).returncode, 0)
                self.assertIn("-T0", self.arguments())

    def test_compressor_failure_propagates_and_retains_input(self):
        self.env["COMPRESSION_EXIT"] = "37"
        self.assertEqual(self.invoke(self.image).returncode, 37)
        self.assertEqual(self.image.read_bytes(), b"retained image fixture\n")

    def test_nonregular_or_symlink_input_is_refused_before_compression(self):
        link = self.root / "image-link.iso"
        link.symlink_to(self.image)
        for path in [self.root, link, self.root / "missing"]:
            with self.subTest(path=path):
                self.assertEqual(self.invoke(path).returncode, 64)
                self.assertFalse(self.log.exists())

    def test_requires_exactly_one_input(self):
        for arguments in [(), (self.image, self.image)]:
            with self.subTest(arguments=arguments):
                self.assertEqual(self.invoke(*arguments).returncode, 64)
                self.assertFalse(self.log.exists())


if __name__ == "__main__":
    unittest.main()
