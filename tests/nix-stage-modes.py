#!/usr/bin/env python3
"""build/nix/stage.py: --modes puts the real mode and owner of a file in install.list (o rows), the store keeps neither."""
import json, os, stat, subprocess, sys, tempfile, unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
STAGE = ROOT / "build/nix/stage.py"


def run(modes, tmp):
    root = Path(tmp) / "root"
    (root / "usr/bin").mkdir(parents=True)
    f = root / "usr/bin/sudo"
    f.write_bytes(b"x")
    os.chmod(f, 0o755)
    out = Path(tmp) / "out"
    out.mkdir()
    cmd = [sys.executable, str(STAGE), "--pname", "t", "--version", "1", "--origin", "o", "--owner", "x", "--root", str(root),
           "--modes", modes]
    for k in ("tree", "tar", "manifest", "needs", "provides", "rdeps", "meta"):
        cmd += ["--out-" + k, str(out / k)]
    return subprocess.run(cmd, capture_output=True, text=True), out


class StageModes(unittest.TestCase):
    def test_setuid_and_owner(self):
        with tempfile.TemporaryDirectory() as t:
            r, out = run("usr/bin/sudo:4111:root:wheel", t)
            self.assertEqual(r.returncode, 0, r.stderr)
            rows = (out / "manifest").read_text().splitlines()
            self.assertIn("f 0555 4111 usr/bin/sudo", rows)
            self.assertIn("o root wheel usr/bin/sudo", rows)
            self.assertEqual(stat.S_IMODE(os.stat(out / "tree/usr/bin/sudo").st_mode), 0o555)  # the store keeps neither

    def test_sandbox_input_links_are_files(self):
        with tempfile.TemporaryDirectory() as t:
            real = Path(t) / "real/usr/bin"
            real.mkdir(parents=True)
            (real / "tool").write_bytes(b"x")
            os.chmod(real / "tool", 0o755)
            root = Path(t) / "root/usr/bin"
            root.mkdir(parents=True)
            os.symlink(real / "tool", root / "tool")           # what a sandbox makes of a tree artifact's file
            os.symlink("tool", root / "alias")                  # a package's own symlink stays one
            out = Path(t) / "out"
            out.mkdir()
            cmd = [sys.executable, str(STAGE), "--pname", "t", "--version", "1", "--origin", "o", "--owner", "x", "--root", str(Path(t) / "root")]
            for k in ("tree", "tar", "manifest", "needs", "provides", "rdeps", "meta"):
                cmd += ["--out-" + k, str(out / k)]
            r = subprocess.run(cmd, capture_output=True, text=True)
            self.assertEqual(r.returncode, 0, r.stderr)
            rows = (out / "manifest").read_text().splitlines()
            self.assertIn("f 0555 0755 usr/bin/tool", rows)
            self.assertIn("s usr/bin/alias tool", rows)

    def test_refusals(self):
        for bad in ("usr/bin/none:4111", "usr/bin/sudo:9999", "usr/bin/sudo:4111:ro;ot:wheel", "usr/bin/sudo"):
            with tempfile.TemporaryDirectory() as t:
                self.assertNotEqual(run(bad, t)[0].returncode, 0, bad)


if __name__ == "__main__":
    unittest.main()
