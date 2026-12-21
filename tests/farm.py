#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-2-Clause
"""The farm driver partitions deterministically by ABI and CPU weight, parses Bazel logs, and keeps hosts out of the repo."""
import importlib.util, json, unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
spec = importlib.util.spec_from_file_location("farm", ROOT / "scripts/fleet/farm.py")
farm = importlib.util.module_from_spec(spec)
spec.loader.exec_module(farm)

WORKERS = [{"name": "a", "abi": "amd64", "cpus": 24, "ssh": ["ssh", "x"]},
           {"name": "b", "abi": "amd64", "cpus": 8, "ssh": ["ssh", "y"]},
           {"name": "c", "abi": "aarch64", "cpus": 8, "ssh": ["ssh", "z"]}]


class FarmTests(unittest.TestCase):
    def test_partition_is_complete_disjoint_and_deterministic(self):
        targets = ["//pkgs/t%03d:t" % i for i in range(200)]
        amd = [w for w in WORKERS if w["abi"] == "amd64"]
        one = farm.partition(targets, amd)
        two = farm.partition(list(reversed(targets)), list(reversed(amd)))
        self.assertEqual(one, two)
        got = sum(one.values(), [])
        self.assertEqual(sorted(got), sorted(targets))
        self.assertEqual(len(set(got)), len(targets))

    def test_partition_weights_by_cpu(self):
        one = farm.partition(["//x:t%d" % i for i in range(400)], WORKERS[:2])
        self.assertEqual((len(one["a"]), len(one["b"])), (300, 100))

    def test_costly_targets_go_to_the_big_worker_and_stay_deterministic(self):
        targets = ["//big:%d" % i for i in range(2)] + ["//small:%d" % i for i in range(60)]
        costs = {"//big:": 100}
        one = farm.partition(targets, WORKERS[:2], costs)
        self.assertEqual(one, farm.partition(list(reversed(targets)), WORKERS[:2], costs))
        self.assertEqual(sorted(sum(one.values(), [])), sorted(targets))
        self.assertEqual(len([t for t in one["a"] if t.startswith("//big")]), 2)

    def test_abi_grouping(self):
        g = farm.group(WORKERS)
        self.assertEqual({k: [w["name"] for w in v] for k, v in g.items()}, {"amd64": ["a", "b"], "aarch64": ["c"]})

    def test_parse_log(self):
        log = ("INFO: Elapsed time: 12.5s, Critical Path: 3.00s\n"
               "INFO: 40 processes: 30 remote cache hit, 10 local.\n"
               "Executed 2 out of 5 tests: 5 tests pass.\n//tests:x_py   (cached) PASSED in 0.1s\n"
               "//tests:y_sh   FAILED in 0.2s\n")
        r = farm.parse_log(log)
        self.assertEqual((r["actions"], r["remote_cache_hit"], r["local_actions"]), (40, 30, 10))
        self.assertEqual(r["hit_rate"], 0.75)
        self.assertEqual((r["tests_executed"], r["tests_total"], r["tests_pass"]), (2, 5, 5))
        self.assertEqual(r["failed"], ["//tests:y_sh"])

    def test_dirs_expand_home(self):
        tree, out = farm.dirs({}, {"name": "a"}, "0123456789abcdef")
        self.assertEqual((tree, out), ("$HOME/bz/farm/0123456789ab", "$HOME/bz/farm-out"))

    def test_example_config_is_placeholders(self):
        text = (ROOT / "fleet/farm.example.json").read_text()
        cfg = farm.load_config(ROOT / "fleet/farm.example.json")
        self.assertTrue(cfg["workers"])
        for bad in (".local", "10.", "192.168.", "id_ed25519", "BEGIN"):
            self.assertNotIn(bad, text)


if __name__ == "__main__":
    unittest.main()
