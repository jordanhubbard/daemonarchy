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

    def test_a_lost_workers_share_goes_to_a_healthy_worker_of_the_same_abi_at_once(self):
        calls = []

        def fake_run_one(cfg, worker, commit, run_id, targets, mode, poll):
            calls.append((worker["name"], run_id))
            if run_id == "r1" and worker["name"] in ("b", "c"):
                raise farm.WorkerLost("lost: %s" % worker["name"])
            return {"name": worker["name"], "passed": True}
        orig, farm.run_one = farm.run_one, fake_run_one
        try:
            shares = {"a": ["//a:t"], "b": ["//b:t"], "c": ["//c:t"]}
            fo = farm.Failover({}, WORKERS, "abc", "r1", shares, "topup", 1)
            res, err = farm.parallel(WORKERS, fo.run)
        finally:
            farm.run_one = orig
        self.assertEqual(fo.moved, {"b": "a"})  # c is the only aarch64 worker: nobody can take its share
        self.assertIn(("a", "r1-b"), calls)
        self.assertEqual(list(err), ["c"])
        self.assertEqual(res["b"]["name"], "a (for b)")

    def test_run_one_raises_worker_lost_after_the_grace_period(self):
        class R:
            def __init__(self, rc):
                self.returncode, self.stdout = rc, ""
        orig_rsh, orig_sub, orig_sleep = farm.rsh, farm.submit_farmd, farm.time.sleep
        farm.rsh = lambda w, script, check=True, stdin=None, timeout=None: R(255 if "test -f" in script else 0)
        farm.submit_farmd = lambda *a: True
        farm.time.sleep = lambda s: None
        orig_run, farm.subprocess.run = farm.subprocess.run, lambda *a, **k: R(0)
        ticks = iter(range(0, 10000, 200))
        orig_time, farm.time.time = farm.time.time, lambda: next(ticks)
        try:
            with self.assertRaises(farm.WorkerLost):
                farm.run_one({"lost_after": 300, "cache_url": "http://c", "jobs": 1}, dict(WORKERS[0], ssh=["ssh", "x"]), "c" * 40, "r", ["//x:t"], "topup", 1)
        finally:
            farm.subprocess.run = orig_run
            farm.rsh, farm.submit_farmd, farm.time.sleep, farm.time.time = orig_rsh, orig_sub, orig_sleep, orig_time

    def test_a_share_killed_by_farmd_is_reported_not_waited_for(self):
        class R:
            def __init__(self, rc, out=""):
                self.returncode, self.stdout = rc, out
        orig = (farm.rsh, farm.submit_farmd, farm.farmd_task_state, farm.time.sleep, farm.subprocess.run)
        farm.rsh = lambda w, script, check=True, stdin=None, timeout=None: R(1 if "test -f" in script else 0)   # "done" never appears
        farm.submit_farmd = lambda *a: "task-1"
        farm.farmd_task_state = lambda cfg, w, t: ("failed", "wall time limit exceeded")
        farm.time.sleep = lambda s: None
        farm.subprocess.run = lambda *a, **k: R(0)
        try:
            r = farm.run_one({"cache_url": "http://c", "jobs": 1}, dict(WORKERS[0], farmd="http://127.0.0.1:1"), "c" * 40, "r", ["//x:t"], "topup", 1)
        finally:
            farm.rsh, farm.submit_farmd, farm.farmd_task_state, farm.time.sleep, farm.subprocess.run = orig
        self.assertFalse(r["passed"])
        self.assertIn("wall time limit exceeded", r["killed"])

    def test_each_worker_builds_for_its_own_cpu_so_the_shared_cache_keeps_them_apart(self):
        cfg = {"cache_url": "http://c"}
        for w, want in ((WORKERS[0], "--config=freebsd-amd64"), (WORKERS[2], "--config=freebsd-aarch64")):
            _, script = farm.run_script(cfg, w, "c" * 40, "r", ["//x:t"], "topup")
            self.assertIn(want, script)

    def test_incremental_sync_picks_the_closest_tree_the_worker_has(self):
        known = {"aaaaaaaaaaaa": "a" * 40, "bbbbbbbbbbbb": "b" * 40, "cccccccccccc": "c" * 40}
        sizes = {("a" * 40, "n" * 40): 900, ("b" * 40, "n" * 40): 3, ("c" * 40, "n" * 40): 50}
        orig = farm.local_commit, farm.changed_files
        farm.local_commit = lambda ref: known.get(ref, "")
        farm.changed_files = lambda a, b: sizes[(a, b)]
        try:
            self.assertEqual(farm.pick_base(["aaaaaaaaaaaa", "bbbbbbbbbbbb", "cccccccccccc", "dddddddddddd"], "n" * 40), "b" * 40)
            self.assertEqual(farm.pick_base(["dddddddddddd"], "n" * 40), "")   # a tree this checkout does not know cannot be diffed
            self.assertEqual(farm.pick_base([], "n" * 40), "")
        finally:
            farm.local_commit, farm.changed_files = orig

    def test_bazel_jobs_are_capped_by_memory(self):
        prof = {"bazel": {"jobs": 8}}
        self.assertEqual(farm.bazel_jobs({"jobs": 20, "mem_gib": 31}, prof), 15)    # 20 compile jobs on 31 GiB got the Bazel server killed
        self.assertEqual(farm.bazel_jobs({"jobs": 6, "mem_gib": 11}, prof), 5)
        self.assertEqual(farm.bazel_jobs({"jobs": 6, "mem_gib": 64}, prof), 6)      # plenty of memory: the CPU count rules
        self.assertEqual(farm.bazel_jobs({}, prof), 8)                              # nothing known: the profile default
        self.assertEqual(farm.bazel_jobs({"mem_gib": 1}, prof), 1)

    def test_the_bazel_flags_the_driver_passes_exist_in_bazel_9(self):
        _, script = farm.run_script({"cache_url": "http://c"}, dict(WORKERS[0], mem_gib=31), "c" * 40, "r", ["//x:t"], "topup")
        self.assertIn("--local_resources=memory=HOST_RAM*.7", script)   # --local_ram_resources was removed: Bazel exits 2 before building anything
        self.assertNotIn("local_ram_resources", script)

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
