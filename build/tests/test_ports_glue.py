#!/usr/bin/env python3
"""The Nix glue of the imported ports (build/nix/ports) only names origins the monorepo carries (MONO-001)."""
import glob
import json
import os
import re
import unittest

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))


def read(p):
    with open(os.path.join(ROOT, p), encoding="utf-8") as f:
        return f.read()


class PortsGlueTest(unittest.TestCase):
    def test_rows_are_carried_or_excluded(self):
        pkg = set(re.findall(r'^    "([^"]+)": "//', read("build/ports/origins.bzl"), re.M))
        pm = json.loads(read("build/fetch/freebsd-path-map.json"))
        excluded = {e["prefix"] for e in pm["exclude"] if e["from_repo"] == "daemonarchy-ports"}
        rows = set()
        for f in glob.glob(os.path.join(ROOT, "build/nix/ports/tables/*.bzl")):
            rows |= set(re.findall(r'^\s*"([a-z0-9_-]+/[^|"]+)\|', open(f, encoding="utf-8").read(), re.M))
        self.assertGreater(len(rows), 1000)
        missing = sorted(o for o in rows - pkg if o.split("/")[0] != "ports-mgmt" and not any(o == e or o.startswith(e + "/") for e in excluded))
        # a row neither carried nor excluded would make nix_ports fail to resolve a package: list them
        # two table rows name ports that are not in ports.list (no BUILD file); nix_ports skips them like the excluded ones
        self.assertEqual(missing, ["sysutils/bhyve-firmware", "x11-fonts/noto-basic"])

    def test_excluded_origins_are_not_in_origin_table(self):
        pkg = set(re.findall(r'^    "([^"]+)": "//', read("build/ports/origins.bzl"), re.M))
        pm = json.loads(read("build/fetch/freebsd-path-map.json"))
        for e in pm["exclude"]:
            if e["from_repo"] == "daemonarchy-ports":
                self.assertNotIn(e["prefix"], pkg, e["prefix"])

    def test_nix_ports_guards_missing_origins(self):
        s = read("build/nix/ports/nix_port.bzl")
        self.assertIn("if origin not in ORIGIN_PKG:", s)
        self.assertIn("if r.split(\"|\")[0] in ORIGIN_PKG", s)


if __name__ == "__main__":
    unittest.main()
