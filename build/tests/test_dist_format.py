#!/usr/bin/env python3
"""Tests for build/dist/dist.py: NAR writer, FastCDC chunker, manifests, chunk store, reassembly (DIST-001).

Run: python3 build/tests/test_dist_format.py   (also registered as //build/tests:dist_format_test)."""
import functools
import hashlib
import http.server
import importlib.util
import os
import pathlib
import random
import shutil
import struct
import subprocess
import tempfile
import threading
import unittest

ROOT = pathlib.Path(__file__).absolute().parents[2]     # not resolve(): under Bazel the runfiles tree holds the files
spec = importlib.util.spec_from_file_location("dist", ROOT / "build" / "dist" / "dist.py")
dist = importlib.util.module_from_spec(spec)
spec.loader.exec_module(dist)

SMALL = {"min": 1024, "avg": 4096, "max": 16384}
STORE = {"min": 8192, "avg": 32768, "max": 131072}     # fewer chunks: the zstd command costs a process each
HASHES = ["0" * 32, "1" * 32, "2" * 32]      # valid nix32 hash parts for fake store names


def rand_bytes(n, seed):
    return random.Random(seed).randbytes(n)


def make_tree(root, big=300_000, seed=1):
    os.makedirs(root / "bin")
    os.makedirs(root / "lib" / "empty")
    (root / "bin" / "tool").write_bytes(b"#!/bin/sh\necho hi\n")
    os.chmod(root / "bin" / "tool", 0o755)
    (root / "lib" / "data.bin").write_bytes(rand_bytes(big, seed))
    (root / "lib" / "zero").write_bytes(b"")
    (root / "README").write_text("héllo\n")
    os.symlink("bin/tool", root / "tool-link")
    os.symlink("/nonexistent/abs", root / "dangling")
    return root


def snapshot(root):
    """{relpath: (kind, mode class, content)} the way Nix canonicalises: exec bit and content only."""
    out = {}
    for dirpath, dirs, files in os.walk(root):
        for name in dirs + files:
            p = os.path.join(dirpath, name)
            rel = os.path.relpath(p, root)
            if os.path.islink(p):
                out[rel] = ("l", os.readlink(p))
            elif os.path.isdir(p):
                out[rel] = ("d",)
            else:
                out[rel] = ("f", bool(os.stat(p).st_mode & 0o100), open(p, "rb").read())
    return out


class Base(unittest.TestCase):
    def setUp(self):
        self.tmp = pathlib.Path(tempfile.mkdtemp(prefix="disttest-"))
        self.addCleanup(self.cleanup)

    def cleanup(self):
        for path in self.tmp.iterdir():
            dist.force_remove(path) if path.is_dir() else None
        shutil.rmtree(self.tmp, ignore_errors=True)

    def pack(self, trees, out=None, name="demo", params=STORE, **kw):
        out = out or self.tmp / "cache"
        store = dist.ChunkStore(out, dist.Zstd())
        return dist.pack(store, [str(t) for t in trees], name, "1.0", params=params, **kw), out


class NarTest(Base):
    def test_known_vectors(self):
        f = self.tmp / "f"
        f.write_bytes(b"hello")
        got = b"".join(dist.nar_stream(f))
        want = (b"".join(struct.pack("<Q", len(s)) + s + b"\0" * (-len(s) % 8)
                         for s in (b"nix-archive-1", b"(", b"type", b"regular", b"contents", b"hello", b")")))
        self.assertEqual(got, want)
        self.assertEqual(len(got) % 8, 0)
        os.chmod(f, 0o755)
        self.assertIn(b"executable", b"".join(dist.nar_stream(f)))
        # empty file and symlink; the hash of the empty string in Nix base32
        self.assertEqual(dist.nix32(hashlib.sha256(b"").digest()), "0mdqa9w1p6cmli6976v4wi0sw9r4p5prkj7lzfd1877wk11c9c73")
        os.symlink("x", self.tmp / "l")
        enc = lambda b: struct.pack("<Q", len(b)) + b + b"\0" * (-len(b) % 8)
        self.assertEqual(b"".join(dist.nar_stream(self.tmp / "l")),
                         b"".join(enc(w) for w in (b"nix-archive-1", b"(", b"type", b"symlink", b"target", b"x", b")")))

    def test_directory_entries_sorted_bytewise(self):
        d = self.tmp / "d"
        d.mkdir()
        for n in ("b", "B", "a", "_"):
            (d / n).write_bytes(n.encode())
        nar = b"".join(dist.nar_stream(d))
        order = [nar.index(struct.pack("<Q", 1) + n + b"\0" * 7 + struct.pack("<Q", 4) + b"node") for n in (b"B", b"_", b"a", b"b")]
        self.assertEqual(order, sorted(order))

    @unittest.skipUnless(shutil.which("nix-store"), "no nix-store here")
    def test_against_nix_dump(self):
        t = make_tree(self.tmp / "t")
        want = subprocess.run(["nix-store", "--dump", str(t)], capture_output=True, check=True).stdout
        self.assertEqual(b"".join(dist.nar_stream(t)), want)

    def test_roundtrip_and_hostile_nars(self):
        t = make_tree(self.tmp / "t")
        dest = self.tmp / "r"
        dist.restore_nar(dist.nar_stream(t), str(dest))
        self.assertEqual(snapshot(t), snapshot(dest))
        self.assertEqual(os.stat(dest).st_mode & 0o777, 0o555)
        self.assertEqual(os.stat(dest / "lib" / "data.bin").st_mode & 0o777, 0o444)
        s = lambda b: struct.pack("<Q", len(b)) + b + b"\0" * (-len(b) % 8)
        evil = b"".join(s(x) for x in (b"nix-archive-1", b"(", b"type", b"directory", b"entry", b"(", b"name", b"..",
                                       b"node", b"(", b"type", b"regular", b"contents", b"x")) + b""
        with self.assertRaises(dist.DistError):
            dist.restore_nar([evil], None)
        with self.assertRaises(dist.DistError):          # truncated
            dist.restore_nar([b"".join(dist.nar_stream(t))[:-9]], None)


class ChunkerTest(unittest.TestCase):
    def chunks(self, data, params=SMALL, fast=False):
        return list(dist.chunk_stream([data[i:i + 3000] for i in range(0, len(data), 3000)], params, fast))

    def test_determinism_and_bounds(self):
        data = rand_bytes(600_000, 7)
        a, b = self.chunks(data), self.chunks(data)
        self.assertEqual(a, b)
        self.assertEqual(b"".join(a), data)
        self.assertEqual(self.chunks(data, fast=None) , a)       # whatever is available gives the same cuts
        sizes = [len(c) for c in a]
        self.assertTrue(all(SMALL["min"] <= s <= SMALL["max"] for s in sizes[:-1]), sizes[:10])
        self.assertLessEqual(sizes[-1], SMALL["max"])
        mean = sum(sizes) / len(sizes)
        self.assertTrue(0.5 * SMALL["avg"] < mean < 2.5 * SMALL["avg"], mean)
        # block size of the input does not matter
        self.assertEqual(list(dist.chunk_stream([data], SMALL, False)), a)

    @unittest.skipIf(dist._np is None, "numpy not available")
    def test_numpy_path_cuts_like_reference(self):
        for seed in (1, 2, 3):
            data = rand_bytes(400_000, seed) + b"\0" * 50_000 + rand_bytes(100_000, seed + 10)
            self.assertEqual(self.chunks(data, fast=True), self.chunks(data, fast=False))

    def test_max_forced_on_constant_data_and_empty(self):
        self.assertEqual([len(c) for c in self.chunks(b"\0" * 40_000)], [16384, 16384, 7232])
        self.assertEqual(self.chunks(b""), [])
        self.assertEqual(self.chunks(b"abc"), [b"abc"])

    def test_boundaries_survive_an_insertion(self):
        data = rand_bytes(800_000, 11)
        cut = 400_000
        edited = data[:cut] + b"INSERTED BYTES" * 7 + data[cut:]
        before, after = self.chunks(data), self.chunks(edited)
        shared = len(set(before) & set(after))
        self.assertGreaterEqual(shared, len(before) - 4, (shared, len(before)))   # only the chunks around the edit change

    def test_bad_params(self):
        with self.assertRaises(ValueError):
            list(dist.chunk_stream([b"x"], {"min": 10, "avg": 100, "max": 1000}))


class ManifestTest(Base):
    def test_canonical_and_digest_rules(self):
        a = {"b": 1, "a": [1, 2], "kind": "x", "signatures": []}
        b = {"signatures": ["k:abc"], "kind": "x", "a": [1, 2], "b": 1}
        self.assertEqual(dist.canonical({"b": 1, "a": 2}), b'{"a":2,"b":1}')
        self.assertEqual(dist.manifest_digest(a), dist.manifest_digest(b))     # signing keeps the identity
        self.assertNotEqual(dist.manifest_digest(a), dist.manifest_digest({**a, "b": 2}))
        self.assertEqual(dist.fingerprint("/nix/store/p", "sha256:h", 5, ["/nix/store/z", "/nix/store/a"]),
                         "1;/nix/store/p;sha256:h;5;/nix/store/a,/nix/store/z")

    def test_noncanonical_or_wrong_digest_refused(self):
        tree = make_tree(self.tmp / (HASHES[0] + "-demo"))
        set_digest, out = self.pack([tree])
        src = dist.Sources([out])
        sm = src.manifest("sets", set_digest)
        path_digest = sm["paths"][0]
        pretty = (out / "paths" / (path_digest + ".json"))
        import json
        pretty.write_bytes(json.dumps(json.loads(pretty.read_bytes()), indent=2).encode())
        with self.assertRaises(dist.DistError):
            src.manifest("paths", path_digest)
        with self.assertRaises(dist.DistError):
            src.manifest("paths", "0" * 64)

    def test_pack_manifest_contents_and_unsigned(self):
        a = make_tree(self.tmp / (HASHES[0] + "-a"))
        b = make_tree(self.tmp / (HASHES[1] + "-b"), seed=2)
        (b / "ref").write_text("/nix/store/%s-a/bin/tool\n" % HASHES[0])
        digest, out = self.pack([a, b], abi="amd64-1.7", stratum="core")
        src = dist.Sources([out])
        sm = src.manifest("sets", digest)
        self.assertEqual((sm["name"], sm["version"], sm["signatures"]), ("demo", "1.0", []))
        ms = {m["storePath"]: m for m in (src.manifest("paths", d) for d in sm["paths"])}
        mb = ms["/nix/store/%s-b" % HASHES[1]]
        self.assertEqual(mb["references"], ["/nix/store/%s-a" % HASHES[0]])
        self.assertEqual((mb["abi"], mb["stratum"], mb["codec"], mb["signatures"]), ("amd64-1.7", "core", "zstd", []))
        self.assertEqual(sum(s for _d, s in mb["chunks"]), mb["narSize"])
        want = hashlib.sha256(b"".join(dist.nar_stream(b))).hexdigest()
        self.assertEqual(mb["narHash"], dist.nar_hash_string(want))


class StoreTest(Base):
    def setUp(self):
        super().setUp()
        self.tree = make_tree(self.tmp / (HASHES[0] + "-demo"))
        self.digest, self.cache = self.pack([self.tree])

    def chunk_files(self, cache=None):
        return sorted((cache or self.cache).glob("chunks/*/*.zst"))

    def test_reassembly_equals_original_and_skips_present(self):
        target = self.tmp / "store"
        res = dist.unpack(self.digest, [str(self.cache)], str(target))
        self.assertEqual((res["paths"], res["skipped"]), (1, 0))
        self.assertEqual(snapshot(self.tree), snapshot(target / self.tree.name))
        self.assertEqual(os.stat(target / self.tree.name).st_mode & 0o777, 0o555)
        res = dist.unpack(self.digest, [str(self.cache)], str(target))
        self.assertEqual((res["paths"], res["skipped"], res["chunks"]), (0, 1, 0))
        self.assertEqual([p.name for p in target.iterdir()], [self.tree.name])     # no temp leftovers

    def test_pack_is_idempotent_and_dedupes(self):
        before = {p: p.stat().st_mtime_ns for p in self.chunk_files()}
        again, _ = self.pack([self.tree])
        self.assertEqual(again, self.digest)
        self.assertEqual({p: p.stat().st_mtime_ns for p in self.chunk_files()}, before)
        self.assertFalse(list(self.cache.rglob(".tmp-*")))
        # a second path holding the same big file adds only the small differing chunks
        other = make_tree(self.tmp / (HASHES[1] + "-other"))
        stats = {}
        self.pack([other], stats=stats)
        self.assertGreater(stats["reused"], stats.get("new", 0))

    def test_corrupted_chunk_refused_and_nothing_installed(self):
        victim = max(self.chunk_files(), key=lambda p: p.stat().st_size)
        victim.write_bytes(victim.read_bytes()[:-5] + b"XXXXX")
        target = self.tmp / "store"
        with self.assertRaises(dist.DistError):
            dist.unpack(self.digest, [str(self.cache)], str(target))
        self.assertEqual(list(target.iterdir()) if target.exists() else [], [])
        with self.assertRaises(dist.DistError):
            dist.unpack(self.digest, [str(self.cache)])           # verify only

    def test_valid_chunk_under_wrong_name_refused(self):
        files = self.chunk_files()
        a, b = files[0], files[1]
        a.write_bytes(b.read_bytes())                              # well-formed zstd, wrong content
        with self.assertRaises(dist.DistError):
            dist.unpack(self.digest, [str(self.cache)], str(self.tmp / "store"))

    def test_missing_or_corrupt_chunk_comes_from_second_source(self):
        broken = self.tmp / "broken"
        shutil.copytree(self.cache, broken)
        files = self.chunk_files(broken)
        files[0].unlink()
        files[1].write_bytes(b"\x28\xb5\x2f\xfdgarbage")
        shutil.rmtree(broken / "paths")                                   # manifests missing too
        sources = dist.Sources([str(broken), str(self.cache)])
        target = self.tmp / "store"
        dist.unpack(self.digest, sources, str(target))
        self.assertEqual(snapshot(self.tree), snapshot(target / self.tree.name))
        self.assertTrue(sources.failures)
        self.assertEqual(set(sources.served), {"dir:" + str(broken), "dir:" + str(self.cache)})
        with self.assertRaises(dist.DistError):                           # without the second source it fails
            dist.unpack(self.digest, [str(broken)], None)

    def test_wrong_nar_hash_refused_even_with_valid_chunks(self):
        import json
        pd = [p for p in (self.cache / "paths").iterdir()][0]
        m = json.loads(pd.read_bytes())
        m["narHash"] = dist.nar_hash_string("00" * 32)
        forged = dist.ChunkStore(self.cache).put_manifest("paths", m)
        sm = json.loads(next((self.cache / "sets").iterdir()).read_bytes())
        sm["paths"] = [forged]
        sd = dist.ChunkStore(self.cache).put_manifest("sets", sm)
        target = self.tmp / "store"
        with self.assertRaisesRegex(dist.DistError, "narHash"):
            dist.unpack(sd, [str(self.cache)], str(target))
        self.assertEqual(list(target.iterdir()), [])

    def test_signature_hook(self):
        seen = []
        hook = lambda fp, sigs: seen.append(fp) or False
        with self.assertRaisesRegex(dist.DistError, "signature"):
            dist.unpack(self.digest, [str(self.cache)], None, signature_hook=hook)
        self.assertTrue(seen[0].startswith("1;/nix/store/" + self.tree.name + ";sha256:"))
        dist.unpack(self.digest, [str(self.cache)], None, signature_hook=lambda *_: True)

    def test_http_source_with_bad_first_source(self):
        handler = functools.partial(http.server.SimpleHTTPRequestHandler, directory=str(self.cache))
        handler.log_message = lambda *a: None
        server = http.server.ThreadingHTTPServer(("127.0.0.1", 0), handler)
        threading.Thread(target=server.serve_forever, daemon=True).start()
        self.addCleanup(server.shutdown)
        base = "http://127.0.0.1:%d" % server.server_address[1]
        target = self.tmp / "store"
        sources = dist.Sources([str(self.tmp / "nothing-here"), base])
        dist.unpack(self.digest, sources, str(target))
        self.assertEqual(snapshot(self.tree), snapshot(target / self.tree.name))
        self.assertEqual(sources.served, {base: sources.served[base]})

    def test_cli(self):
        import io, contextlib
        out2 = self.tmp / "cli"
        buf = io.StringIO()
        with contextlib.redirect_stdout(buf), contextlib.redirect_stderr(io.StringIO()):
            self.assertEqual(dist.main(["pack", str(self.tree), "--out", str(out2), "--name", "demo", "--version", "1.0",
                                        "--min", "8192", "--avg", "32768", "--max", "131072"]), 0)
            digest = buf.getvalue().split()[0]
            self.assertEqual(digest, self.digest)
            self.assertEqual(dist.main(["verify", digest, "--from", str(out2)]), 0)
            self.assertEqual(dist.main(["stat", digest, "--from", str(out2)]), 0)
            self.assertEqual(dist.main(["unpack", digest, "--from", str(out2), "--target", str(self.tmp / "t2")]), 0)
            self.assertEqual(dist.main(["stat", "--tree", str(self.tree), "--min", "1024", "--avg", "4096", "--max", "16384"]), 0)
            self.assertEqual(dist.main(["verify", "f" * 64, "--from", str(out2)]), 1)


if __name__ == "__main__":
    unittest.main()
