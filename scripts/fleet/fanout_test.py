#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-2-Clause
"""fanout places chunks by each worker's own room, retries elsewhere on refusal and loss, and only reports success when every chunk built."""
import importlib.util
import os
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
spec = importlib.util.spec_from_file_location("fanout", os.path.join(HERE, "fanout.py"))
fo = importlib.util.module_from_spec(spec)
spec.loader.exec_module(fo)


class FakeFarm:
    @staticmethod
    def profile():
        return {"bazel": {"config": "freebsd", "jobs": 4}}

    @staticmethod
    def bazel_jobs(w, prof):
        return 4


class Fake:
    trees = None   # worker name -> True/False; None: every worker has the tree

    """A scripted farm: per worker, how much room it reports, whether it answers, and what a task's log says when it ends."""

    def __init__(self, room, away=(), logs=None):
        self.roomv, self.away, self.logs = dict(room), set(away), logs or {}
        self.submitted, self.tasks, self.n = [], {}, 0

    def has_tree(self, w, c12):
        return True if self.trees is None else self.trees.get(w["name"], True)

    def room(self, w):
        if w["name"] in self.away:
            return None
        v = self.roomv[w["name"]]
        return v() if callable(v) else v

    def submit(self, w, key, wall, script):
        if w["name"] in self.away:
            return None
        self.n += 1
        tid = "t%d" % self.n
        self.tasks[tid] = (w["name"], script, key)
        self.submitted.append((w["name"], key))
        return tid

    def state(self, w, tid):
        if w["name"] in self.away:
            return None, ""
        text = self.log(w, tid)   # a task whose bazel failed or died is a failed task (its exit status is bazel's)
        return ("failed", "exit status 1") if ("ERROR" in text or "Server terminated" in text) else ("succeeded", "")

    def log(self, w, tid):
        name, script, key = self.tasks[tid]
        return self.logs.get((name, key.rsplit("-a", 1)[0]), "INFO: Build completed successfully, 5 total actions")


def cfg(*names):
    return {"workers": [{"name": n, "abi": a, "farmd": "http://x/" + n} for n, a in names], "cache_url": "http://c"}


class Tests(unittest.TestCase):
    def go(self, c, cluster, targets=("//a:a", "//b:b", "//c:c", "//d:d", "//e:e"), abis=("amd64",), chunk=2, retries=2, rounds=40):
        t = {"now": 0}

        def clock():
            t["now"] += 1
            return t["now"]
        return fo.run(c, FakeFarm, "c" * 40, list(targets), list(abis), chunk, retries, "fo", cluster, poll=0, log=lambda m: None, clock=clock,
                      sleep=lambda s: None, deadline=rounds)

    def test_every_chunk_is_built_once_per_abi_and_placed_on_the_roomiest_worker(self):
        c = cfg(("a1", "amd64"), ("a2", "amd64"), ("r1", "aarch64"))
        cl = Fake({"a1": 3, "a2": 1, "r1": 2})
        chunks, _ = self.go(c, cl, abis=("amd64", "aarch64"))
        s = fo.summarize(chunks, ["amd64", "aarch64"], ["//a:a", "//b:b", "//c:c", "//d:d", "//e:e"])
        self.assertEqual(s["amd64"]["built"], 3)
        self.assertEqual(s["aarch64"]["built"], 3)
        self.assertEqual(sum(1 for w, _ in cl.submitted if w == "r1"), 3)   # the only aarch64 worker takes them all
        self.assertGreater(sum(1 for w, _ in cl.submitted if w == "a1"), sum(1 for w, _ in cl.submitted if w == "a2") - 1)

    def test_a_worker_that_refuses_is_not_given_work_until_it_has_room(self):
        c = cfg(("a1", "amd64"), ("a2", "amd64"))
        calls = {"n": 0}

        def a1_room():
            calls["n"] += 1
            return 0 if calls["n"] < 6 else 2   # saturated at first, then drains
        cl = Fake({"a1": a1_room, "a2": 1})
        chunks, _ = self.go(c, cl)
        self.assertTrue(all(ch.state == "built" for ch in chunks))
        self.assertEqual(cl.submitted[0][0], "a2")   # the first chunk went to the worker that had room

    def test_a_worker_that_goes_away_loses_its_chunks_to_the_others(self):
        c = cfg(("a1", "amd64"), ("a2", "amd64"))
        cl = Fake({"a1": 5, "a2": 5})
        orig = cl.state

        def state(w, tid):
            if w["name"] == "a1" and cl.n >= 2:
                cl.away.add("a1")   # a1 dies after two chunks were placed
            return orig(w, tid)
        cl.state = state
        chunks, away = self.go(c, cl)
        self.assertTrue(all(ch.state == "built" for ch in chunks))
        self.assertIn("a1", away)
        self.assertTrue(any(w == "a2" for w, _ in cl.submitted))

    def test_an_infrastructure_death_is_retried_on_another_worker_and_a_build_error_is_not(self):
        c = cfg(("a1", "amd64"), ("a2", "amd64"))
        cl = Fake({"a1": 5, "a2": 5})
        # chunk 0 dies of the infrastructure on whichever worker has it first, and succeeds on its second attempt
        orig = cl.log

        def log(w, tid):
            name, script, key = cl.tasks[tid]
            if key.endswith("-0-a1"):   # the first attempt at chunk 0
                return "Server terminated abruptly"
            return orig(w, tid)
        cl.log = log
        chunks, _ = self.go(c, cl)
        self.assertTrue(all(ch.state == "built" for ch in chunks))
        c0 = [ch for ch in chunks if ch.idx == 0][0]
        self.assertEqual(c0.attempt, 2)
        # a real build failure: reported, not retried
        cl2 = Fake({"a1": 5, "a2": 5})
        cl2.log = lambda w, tid: "ERROR: Building upstream package libshout (gnu_configure) failed: (Exit 1)"
        chunks2, _ = self.go(c, cl2)
        self.assertTrue(all(ch.state == "failed" for ch in chunks2))
        self.assertEqual(max(ch.attempt for ch in chunks2), 1)
        s = fo.summarize(chunks2, ["amd64"], ["//a:a"])
        self.assertEqual(s["amd64"]["failed"], ["libshout"])

    def test_the_run_is_not_a_success_while_a_chunk_is_unplaced(self):
        c = cfg(("a1", "amd64"),)
        cl = Fake({"a1": 0})   # saturated for the whole run
        chunks, _ = self.go(c, cl, rounds=10)
        s = fo.summarize(chunks, ["amd64"], ["x"])
        self.assertGreater(s["amd64"]["unfinished"], 0)
        self.assertEqual(s["amd64"]["built"], 0)

    def test_success_is_the_exit_status_not_a_line_in_a_long_log(self):
        c = cfg(("a1", "amd64"), ("a2", "amd64"))
        cl = Fake({"a1": 5, "a2": 5})
        cl.log = lambda w, tid: "...a very long warning-filled log, cut off before the final line..."
        chunks, _ = self.go(c, cl)
        self.assertTrue(all(ch.state == "built" for ch in chunks))

    def test_a_worker_without_the_tree_is_not_given_work_and_the_run_says_so(self):
        c = cfg(("a1", "amd64"), ("a2", "amd64"))
        cl = Fake({"a1": 5, "a2": 5})
        cl.trees = {"a1": True, "a2": False}
        chunks, _ = self.go(c, cl)
        self.assertTrue(all(ch.state == "built" for ch in chunks))
        self.assertEqual({w for w, _ in cl.submitted}, {"a1"})
        self.assertIn("a2", fo.run.excluded)

    def test_a_worker_that_loses_its_tree_mid_run_is_dropped_and_its_chunk_goes_elsewhere(self):
        c = cfg(("a1", "amd64"), ("a2", "amd64"))
        cl = Fake({"a1": 5, "a2": 5})
        orig_log, orig_state = cl.log, cl.state

        def state(w, tid):
            name, script, key = cl.tasks[tid]
            return ("failed", "exit status 1") if (name == "a1") else ("succeeded", "")
        cl.state = state
        cl.log = lambda w, tid: "bash: cd: /home/x/bz/farm/cccccccccccc: No such file or directory" if cl.tasks[tid][0] == "a1" else orig_log(w, tid)
        chunks, _ = self.go(c, cl)
        self.assertTrue(all(ch.state == "built" for ch in chunks))
        self.assertIn("a1", fo.run.excluded)

    def test_chunks_are_cut_by_size_so_a_script_stays_under_the_farmd_argument_limit(self):
        targets = ["//pkgs/some/long/category/name%03d:name%03d" % (i, i) for i in range(400)]
        chunks = fo.cut(targets, 100)
        self.assertTrue(all(len(" ".join(c)) <= 2800 for c in chunks))
        self.assertEqual(sum(chunks, []), targets)          # nothing lost or repeated
        self.assertTrue(all(len(c) <= 100 for c in chunks))
        self.assertGreater(len(chunks), 4)                    # the size cap, not the count, decided here
        self.assertEqual(fo.cut(["//a:a"], 100), [["//a:a"]])

    def test_a_request_farmd_calls_bad_fails_the_chunk_loudly_instead_of_waiting_for_ever(self):
        c = cfg(("a1", "amd64"),)
        cl = Fake({"a1": 5})
        cl.last_error = "farmctl: 400 bad_request: args must be a list of strings"
        cl.submit = lambda w, key, wall, script: "error"
        chunks, _ = self.go(c, cl, rounds=10)
        self.assertTrue(all(ch.state == "failed" for ch in chunks))
        self.assertIn("rejected", chunks[0].failed[0])

    def test_a_worker_takes_only_as_many_chunks_at_once_as_its_memory_holds(self):
        w1 = {"name": "small", "abi": "amd64", "farmd": "x", "mem_gib": 8}     # 8 GiB: one Bazel server
        w2 = {"name": "big", "abi": "amd64", "farmd": "x", "mem_gib": 31}      # 31 GiB: five
        self.assertEqual(fo.slots(w1), 1)
        self.assertEqual(fo.slots(w2), 5)
        self.assertEqual(fo.slots({"name": "x", "mem_gib": 2}), 1)
        self.assertEqual(fo.slots({"name": "x", "fanout_slots": 3}), 3)
        self.assertEqual(fo.slots({"name": "unknown"}), 2)
        c = {"workers": [w1], "cache_url": "http://c"}
        cl = Fake({"small": 9})
        peak = {"n": 0}
        orig_submit = cl.submit

        def submit(w, key, wall, script):
            tid = orig_submit(w, key, wall, script)
            peak["n"] = max(peak["n"], sum(1 for t in cl.tasks if t not in cl.done))
            return tid
        cl.submit = submit
        cl.done = set()
        orig_state = cl.state

        def state(w, tid):
            cl.done.add(tid)   # a task finishes the poll after it was placed
            return orig_state(w, tid)
        cl.state = state
        chunks, _ = self.go(c, cl, targets=["//a:a", "//b:b", "//c:c", "//d:d", "//e:e", "//f:f"], chunk=1)
        self.assertTrue(all(ch.state == "built" for ch in chunks))
        self.assertEqual(peak["n"], 1)   # never two at once on an 8 GiB worker, however much room it reports

    def test_the_build_command_carries_the_workers_cpu_memory_and_cache_settings(self):
        w = {"name": "a1", "abi": "aarch64", "cache_url": "http://10.0.2.2:9200"}
        sc = fo.build_script({"cache_url": "http://c"}, FakeFarm, w, "c" * 12, "fo", 3, "aarch64", ["//x:y"])
        self.assertIn("--config=freebsd-aarch64", sc)
        self.assertIn("--remote_cache=http://10.0.2.2:9200", sc)
        self.assertIn("--local_resources=memory=HOST_RAM*0.350", sc)   # two servers share 70% of the RAM
        self.assertIn("shutdown", sc)   # a finished chunk must not leave its Bazel server (a few GiB of JVM) resident
        self.assertIn("exit $rc", sc)   # and the task keeps bazel's exit status
        self.assertIn("--jobs=2", sc)   # the profile's 4 jobs shared by the two servers a worker of unknown memory runs
        self.assertIn("--skip_incompatible_explicit_targets", sc)   # without it --keep_going exits 1 with "not all targets were analyzed"


class InfraText(unittest.TestCase):
    def test_a_registry_or_dns_failure_is_retried_not_reported_as_a_build_failure(self):
        for t in ("Failed to fetch registry file https://bcr.bazel.build/x: Unknown host: bcr.bazel.build",
                  "Error accessing registry https://bcr.bazel.build/", "Temporary failure in name resolution"):
            self.assertTrue(fo.INFRA.search(t), t)
        self.assertFalse(fo.INFRA.search("ERROR: //pkgs/foo:bar failed: compile error"))


if __name__ == "__main__":
    unittest.main()
