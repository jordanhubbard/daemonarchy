#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-2-Clause
"""Distribute a source tree to farm workers as content-addressed shards (docs/roadmap/farm-source-distribution.md).

    srcsync.py publish --commit REF [--store s3|DIR] [...]    dispatcher: cut the commit into shards, upload the ones the store lacks, write the manifest
    srcsync.py fetch   --dest TREE --cache DIR [--base TREE] [--mesh URL ...]
                                                              worker: read a manifest (with URLs) on stdin, take the shards it lacks, assemble TREE
    srcsync.py gc      --farm-dir DIR --cache DIR             worker: drop old trees and the shards only they used

Peers are found through the farm mesh: farmd (mesh.src_dir = the shard cache) announces the shards a node holds and serves them at /v1/src/<sha256>;
`fetch --mesh URL` asks that farmd's /v1/mesh/src which live members hold the shards it lacks (docs/roadmap/farm-mesh.md).

A shard is a deterministic `git archive` of one directory (one per package, one per other top-level directory, one for loose files), gzipped with
`gzip -n`, named by its SHA-256.  The manifest lists {path, sha256, size}.  A worker verifies every digest, so a peer or a store can be slow or
wrong without being able to corrupt a tree.  Standard library only (the worker side needs python3 and nothing else).
"""
import argparse
import concurrent.futures
import datetime
import gzip
import hashlib
import hmac
import json
import os
import random
import shutil
import subprocess
import sys
import tempfile
import threading
import time
import urllib.parse
import urllib.request

MTIME = "2000-01-01T00:00:00Z"   # fixed, so the same tree is the same archive


# ---- shards -------------------------------------------------------------------------------------------------------------------------------
def shard_of(path):
    """The shard a file of the tree belongs to: pkgs/<category>/<name>, else its top-level directory, else the loose-files shard."""
    parts = path.split("/")
    if parts[0] == "pkgs" and len(parts) >= 4:
        return "/".join(parts[:3])
    if parts[0] == "pkgs":
        return "pkgs/."
    if len(parts) == 1:
        return "."
    return parts[0]


def list_shards(repo, commit):
    """{shard path: [file paths]} for the whole tree of commit (loose-file shards carry explicit lists, directory shards are archived by prefix)."""
    r = subprocess.run(["git", "-C", repo, "ls-tree", "-r", "-z", "--name-only", commit], capture_output=True, check=True)
    shards = {}
    for p in r.stdout.decode("utf-8", "surrogateescape").split("\0"):
        if p:
            shards.setdefault(shard_of(p), []).append(p)
    return shards


def make_shard(repo, commit, shard, files):
    """The bytes of the shard: a deterministic gzipped tar.  It is cut from tree objects, not from the commit: an archive of a commit carries the
    commit id in a header, which would make every shard differ between commits."""
    if shard in (".", "pkgs/."):
        cmd = ["git", "-C", repo, "archive", "--format=tar", "--mtime=" + MTIME, commit + "^{tree}", "--"] + files
    else:
        cmd = ["git", "-C", repo, "archive", "--format=tar", "--mtime=" + MTIME, "--prefix=%s/" % shard, "%s:%s" % (commit, shard)]
    tar = subprocess.run(cmd, capture_output=True, check=True).stdout
    return gzip.compress(tar, compresslevel=6, mtime=0)


# ---- S3 (SigV4, no dependencies) ----------------------------------------------------------------------------------------------------------
def _hmac(k, m):
    return hmac.new(k, m.encode(), hashlib.sha256).digest()


class S3Store:
    """An S3-compatible store addressed as http(s)://host:port/bucket/key.  Keys are read from files, never from the command line or a config."""

    def __init__(self, endpoint, bucket, access_key_file, secret_key_file, region="us-east-1"):
        self.endpoint = endpoint.rstrip("/")
        self.host = urllib.parse.urlparse(self.endpoint).netloc
        self.bucket, self.region = bucket, region
        with open(os.path.expanduser(access_key_file)) as f:
            self.ak = f.read().strip()
        with open(os.path.expanduser(secret_key_file)) as f:
            self.sk = f.read().strip()

    def with_endpoint(self, endpoint):
        """The same store as seen from elsewhere (a VM reaches it through its host as http://10.0.2.2:9100): the signature covers the host, so the
        URLs handed to that worker are signed for the address it will use."""
        c = object.__new__(S3Store)
        c.__dict__.update(self.__dict__)
        c.endpoint = endpoint.rstrip("/")
        c.host = urllib.parse.urlparse(c.endpoint).netloc
        return c

    def _key(self, date):
        k = ("AWS4" + self.sk).encode()
        for m in (date, self.region, "s3", "aws4_request"):
            k = _hmac(k, m)
        return k

    def _request(self, method, key, body=b""):
        now = datetime.datetime.now(datetime.timezone.utc)
        amz, ds = now.strftime("%Y%m%dT%H%M%SZ"), now.strftime("%Y%m%d")
        ph = hashlib.sha256(body).hexdigest()
        uri = "/%s/%s" % (self.bucket, urllib.parse.quote(key))
        canon = "\n".join([method, uri, "", "host:%s\nx-amz-content-sha256:%s\nx-amz-date:%s\n" % (self.host, ph, amz), "host;x-amz-content-sha256;x-amz-date", ph])
        scope = "%s/%s/s3/aws4_request" % (ds, self.region)
        sts = "\n".join(["AWS4-HMAC-SHA256", amz, scope, hashlib.sha256(canon.encode()).hexdigest()])
        sig = hmac.new(self._key(ds), sts.encode(), hashlib.sha256).hexdigest()
        auth = "AWS4-HMAC-SHA256 Credential=%s/%s, SignedHeaders=host;x-amz-content-sha256;x-amz-date, Signature=%s" % (self.ak, scope, sig)
        req = urllib.request.Request(self.endpoint + uri, data=body if method == "PUT" else None, method=method,
                                     headers={"x-amz-date": amz, "x-amz-content-sha256": ph, "Authorization": auth})
        try:
            with urllib.request.urlopen(req, timeout=120) as r:
                return r.status, r.read()
        except urllib.error.HTTPError as e:
            return e.code, b""

    def exists(self, key):
        return self._request("HEAD", key)[0] == 200

    def put(self, key, body):
        st, _ = self._request("PUT", key, body)
        if st != 200:
            raise RuntimeError("put %s: HTTP %d" % (key, st))

    def get(self, key):
        st, body = self._request("GET", key)
        if st != 200:
            raise RuntimeError("get %s: HTTP %d" % (key, st))
        return body

    def url(self, key, ttl=21600):
        """A presigned GET URL, valid ttl seconds: a worker needs no credential."""
        now = datetime.datetime.now(datetime.timezone.utc)
        amz, ds = now.strftime("%Y%m%dT%H%M%SZ"), now.strftime("%Y%m%d")
        scope = "%s/%s/s3/aws4_request" % (ds, self.region)
        q = {"X-Amz-Algorithm": "AWS4-HMAC-SHA256", "X-Amz-Credential": "%s/%s" % (self.ak, scope), "X-Amz-Date": amz, "X-Amz-Expires": str(ttl),
             "X-Amz-SignedHeaders": "host"}
        qs = "&".join("%s=%s" % (urllib.parse.quote(k, safe=""), urllib.parse.quote(v, safe="")) for k, v in sorted(q.items()))
        uri = "/%s/%s" % (self.bucket, urllib.parse.quote(key))
        canon = "\n".join(["GET", uri, qs, "host:%s\n" % self.host, "host", "UNSIGNED-PAYLOAD"])
        sts = "\n".join(["AWS4-HMAC-SHA256", amz, scope, hashlib.sha256(canon.encode()).hexdigest()])
        sig = hmac.new(self._key(ds), sts.encode(), hashlib.sha256).hexdigest()
        return "%s%s?%s&X-Amz-Signature=%s" % (self.endpoint, uri, qs, sig)


class DirStore:
    """A directory standing in for a store (tests, and a shared filesystem if one exists)."""

    def __init__(self, path):
        self.path = path
        os.makedirs(path, exist_ok=True)

    def _p(self, key):
        p = os.path.join(self.path, key)
        os.makedirs(os.path.dirname(p), exist_ok=True)
        return p

    def exists(self, key):
        return os.path.exists(self._p(key))

    def put(self, key, body):
        with open(self._p(key), "wb") as f:
            f.write(body)

    def get(self, key):
        return open(self._p(key), "rb").read()

    def url(self, key, ttl=0):
        return "file://" + self._p(key)


# ---- publish (dispatcher) -----------------------------------------------------------------------------------------------------------------
def publish(repo, commit, store, cache_dir=None, workers=8, log=lambda m: None):
    """Cut commit into shards, upload what the store lacks, store and return the manifest."""
    commit = subprocess.run(["git", "-C", repo, "rev-parse", commit + "^{commit}"], capture_output=True, text=True, check=True).stdout.strip()
    cache_dir = cache_dir or os.path.expanduser("~/.cache/srcsync")
    os.makedirs(os.path.join(cache_dir, "shards"), exist_ok=True)
    os.makedirs(os.path.join(cache_dir, "trees"), exist_ok=True)
    shards = list_shards(repo, commit)

    def tree_id(shard):
        if shard in (".", "pkgs/."):
            return None
        r = subprocess.run(["git", "-C", repo, "rev-parse", "%s:%s" % (commit, shard)], capture_output=True, text=True)
        return r.stdout.strip() if r.returncode == 0 else None

    def one(item):
        shard, files = item
        tid = tree_id(shard)
        idx = os.path.join(cache_dir, "trees", tid) if tid else None
        if idx and os.path.exists(idx):   # the same directory tree was cut before: same shard, no archive to make
            sha, size = open(idx).read().split()
            return {"path": shard, "sha256": sha, "size": int(size)}
        body = make_shard(repo, commit, shard, files)
        sha = hashlib.sha256(body).hexdigest()
        if not store.exists("shards/" + sha):
            store.put("shards/" + sha, body)
            log("uploaded %s (%d bytes)" % (shard, len(body)))
        if idx:
            open(idx, "w").write("%s %d" % (sha, len(body)))
        return {"path": shard, "sha256": sha, "size": len(body)}

    with concurrent.futures.ThreadPoolExecutor(workers) as ex:
        entries = list(ex.map(one, sorted(shards.items())))
    # a shard found through the local index is in the store only if an earlier publish uploaded it: check, and re-cut if it is not
    missing = [e for e in entries if not store.exists("shards/" + e["sha256"])]
    for e in missing:
        body = make_shard(repo, commit, e["path"], shards[e["path"]])
        e["sha256"], e["size"] = hashlib.sha256(body).hexdigest(), len(body)
        store.put("shards/" + e["sha256"], body)
        log("re-uploaded %s" % e["path"])
    manifest = {"version": 1, "commit": commit, "shards": entries}
    store.put("manifests/%s.json" % commit, json.dumps(manifest).encode())
    return manifest


def with_urls(manifest, store, peers=(), ttl=21600, endpoint=None):
    """A copy of the manifest with, per shard, the places to take it from in order: peers, then the store (as seen from `endpoint`, if given)."""
    if endpoint and hasattr(store, "with_endpoint"):
        store = store.with_endpoint(endpoint)
    out = dict(manifest)
    out["shards"] = []
    for e in manifest["shards"]:
        urls = ["%s/%s" % (p.rstrip("/"), e["sha256"]) for p in peers] + [store.url("shards/" + e["sha256"], ttl)]
        out["shards"].append(dict(e, urls=urls))
    return out


# ---- fetch (worker) -----------------------------------------------------------------------------------------------------------------------
def _download(urls, dest_file, sha256, peer_timeout=8):
    last = "no source"
    for i, u in enumerate(urls):
        try:
            with urllib.request.urlopen(u, timeout=peer_timeout if i < len(urls) - 1 else 300) as r:
                data = r.read()
            if hashlib.sha256(data).hexdigest() != sha256:
                last = "digest mismatch from " + u.split("?")[0]
                continue
            tmp = dest_file + ".part%d" % os.getpid()
            with open(tmp, "wb") as f:
                f.write(data)
            os.rename(tmp, dest_file)
            return u.split("?")[0]
        except Exception as e:   # try the next source
            last = "%s: %s" % (u.split("?")[0], e)
    raise RuntimeError("cannot fetch shard %s: %s" % (sha256[:12], last))


def mesh_holders(mesh, shas, timeout=10):
    """{sha256: [farmd endpoint, ...]} from the first farmd in `mesh` that answers: the live members that announced the shard."""
    for ep in mesh:
        try:
            req = urllib.request.Request(ep.rstrip("/") + "/v1/mesh/src", data=json.dumps({"sha": sorted(shas)}).encode(), method="POST",
                                         headers={"Content-Type": "application/json"})
            with urllib.request.urlopen(req, timeout=timeout) as r:
                return json.load(r).get("holders", {})
        except Exception:
            continue
    return {}


def fetch(manifest, dest, cache, base=None, jobs=8, log=lambda m: None, mesh=()):
    """Assemble the tree of the manifest at dest, from the shard cache, taking what it lacks from the listed sources.  With a base tree
    (one assembled by this tool) the shards that did not change are carried over by hard link."""
    os.makedirs(cache, exist_ok=True)
    stats = {"cached": 0, "fetched": 0, "peer": 0, "store": 0, "reused": 0}

    def need(e):
        f = os.path.join(cache, e["sha256"])
        if os.path.exists(f) and hashlib.sha256(open(f, "rb").read()).hexdigest() == e["sha256"]:
            stats["cached"] += 1
            return
        src = _download(e["urls"], f, e["sha256"])
        stats["fetched"] += 1
        stats["peer" if src != e["urls"][-1].split("?")[0] else "store"] += 1

    # only what a base tree cannot supply needs to be in the cache at all
    have = {}
    if base and os.path.exists(os.path.join(base, ".shards.json")):
        have = json.load(open(os.path.join(base, ".shards.json")))
    todo = [e for e in manifest["shards"] if have.get(e["path"]) != e["sha256"]]
    if mesh:   # announced holders go first, ahead of the static peers and the store; shuffled so that holders share the load
        holders = mesh_holders(mesh, {e["sha256"] for e in todo if not os.path.exists(os.path.join(cache, e["sha256"]))})
        for e in todo:
            hs = list(holders.get(e["sha256"], []))
            random.shuffle(hs)
            e["urls"] = ["%s/v1/src/%s" % (h.rstrip("/"), e["sha256"]) for h in hs] + e["urls"]
        stats["mesh"] = sum(1 for e in todo if e["sha256"] in holders)
    with concurrent.futures.ThreadPoolExecutor(jobs) as ex:
        list(ex.map(need, todo))

    part = dest + ".partial"
    shutil.rmtree(part, ignore_errors=True)
    if base and have:
        r = subprocess.run(["cp", "-Rl", base, part], capture_output=True)   # hard links: nothing is copied, a replaced shard is removed first
        if r.returncode != 0:
            shutil.rmtree(part, ignore_errors=True)
            have = {}
    os.makedirs(part, exist_ok=True)
    if have:
        try:
            os.unlink(os.path.join(part, ".synced"))
        except OSError:
            pass
    wanted = {e["path"]: e["sha256"] for e in manifest["shards"]}
    for path in list(have):   # shards the new commit no longer has, and shards that changed
        if path not in wanted or have[path] != wanted[path]:
            target = os.path.join(part, path) if path not in (".", "pkgs/.") else None
            if target and os.path.isdir(target):
                shutil.rmtree(target)
    # loose-file shards are replaced file by file: remove the old ones the base carried, by their recorded names
    for loose in (".", "pkgs/."):
        if loose in have and have[loose] != wanted.get(loose):
            names = os.path.join(part, ".loose-%s.txt" % loose.replace("/", "_"))
            if os.path.exists(names):
                for n in open(names).read().split("\n"):
                    if n:
                        try:
                            os.unlink(os.path.join(part, n))
                        except OSError:
                            pass

    def extract(e):
        if have.get(e["path"]) == e["sha256"]:
            stats["reused"] += 1
            return
        f = os.path.join(cache, e["sha256"])
        r = subprocess.run(["tar", "-xzf", f, "-C", part], capture_output=True)
        if r.returncode != 0:
            raise RuntimeError("extracting %s: %s" % (e["path"], r.stderr.decode(errors="replace")[-200:]))
        if e["path"] in (".", "pkgs/."):   # remember which files the loose shard owns
            out = subprocess.run(["tar", "-tzf", f], capture_output=True, text=True).stdout
            open(os.path.join(part, ".loose-%s.txt" % e["path"].replace("/", "_")), "w").write("\n".join(x for x in out.split("\n") if x and not x.endswith("/")))

    with concurrent.futures.ThreadPoolExecutor(jobs) as ex:
        list(ex.map(extract, manifest["shards"]))
    json.dump(wanted, open(os.path.join(part, ".shards.json"), "w"))
    shutil.rmtree(dest, ignore_errors=True)
    os.rename(part, dest)
    open(os.path.join(dest, ".synced"), "w").close()
    log("shards: %(cached)d cached, %(fetched)d fetched (%(peer)d from peers, %(store)d from the store), %(reused)d reused from the base tree" % stats)
    return stats


# ---- gc (worker) --------------------------------------------------------------------------------------------------------------------------
def busy_trees(farm_dir, endpoint="http://127.0.0.1:7391"):
    """Names of the trees under farm_dir that a running or queued task of the local farmd names in its arguments."""
    names = set()
    base = os.path.abspath(farm_dir).rstrip("/") + "/"
    for state in ("running", "queued"):
        try:
            with urllib.request.urlopen("%s/v1/tasks?state=%s&limit=500" % (endpoint, state), timeout=5) as r:
                tasks = json.load(r).get("tasks", [])
        except Exception:
            continue
        for t in tasks:
            for arg in t.get("args", []):
                if isinstance(arg, str) and (arg + "/").startswith(base):   # the workspace argument has no trailing slash
                    names.add(arg[len(base):].split("/", 1)[0])
    return names


def gc(farm_dir, cache, keep=2, min_age=1800, log=lambda m: None):
    """Keep the `keep` newest trees assembled by this tool, remove the older ones, and remove cached shards that no kept tree uses (and that are
    not brand new: a fetch in flight has shards that no tree lists yet).  Disk on a worker is finite and a tree is several gigabytes."""
    trees = []
    if os.path.isdir(farm_dir):
        for d in os.listdir(farm_dir):
            for name in (".shards.json", ".synced"):   # trees from an older sync (an archive or a diff) count too: they take the same disk
                marker = os.path.join(farm_dir, d, name)
                if os.path.exists(marker):
                    trees.append((os.path.getmtime(marker), d))
                    break
    trees.sort(reverse=True)
    busy = busy_trees(farm_dir)
    for _, d in trees[keep:]:
        if d in busy:   # a running or queued task builds in it: removing it would pull the workspace out from under Bazel
            log("kept tree %s: in use by a task" % d)
            continue
        subprocess.run(["rm", "-rf", os.path.join(farm_dir, d)], capture_output=True)   # rm is far faster than walking millions of files in python
        log("removed tree " + d)
    used = set()
    for _, d in [t for t in trees if t[1] in busy] + trees[:keep]:
        try:
            with open(os.path.join(farm_dir, d, ".shards.json")) as f:
                used.update(json.load(f).values())
        except (OSError, ValueError):
            pass
    removed = 0
    if os.path.isdir(cache):
        now = time.time()
        for f in os.listdir(cache):
            fp = os.path.join(cache, f)
            if f not in used and not f.endswith(tuple(".part%d" % i for i in range(1))) and now - os.path.getmtime(fp) > min_age:
                try:
                    os.unlink(fp)
                    removed += 1
                except OSError:
                    pass
    log("gc: %d trees removed, %d unused shards removed" % (max(0, len(trees) - keep), removed))


# ---- command line --------------------------------------------------------------------------------------------------------------------------
def make_store(a):
    if a.store == "s3":
        return S3Store(a.endpoint, a.bucket, a.access_key_file, a.secret_key_file)
    return DirStore(a.store)


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest="cmd", required=True)
    p = sub.add_parser("publish")
    p.add_argument("--repo", default=os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
    p.add_argument("--commit", required=True)
    p.add_argument("--store", default="s3", help="s3, or a directory")
    p.add_argument("--endpoint", default="http://10.11.100.4:9100")
    p.add_argument("--bucket", default="farm-src")
    p.add_argument("--access-key-file", default="~/.config/farmd/farm-src-access-key")
    p.add_argument("--secret-key-file", default="~/.config/farmd/farm-src-secret-key")
    p.add_argument("--cache", default=None)
    f = sub.add_parser("fetch")
    f.add_argument("--dest", required=True)
    f.add_argument("--cache", required=True)
    f.add_argument("--base", default=None)
    f.add_argument("--jobs", type=int, default=8)
    f.add_argument("--mesh", action="append", default=[], help="a farmd endpoint to ask which mesh members hold the shards (repeatable)")
    g = sub.add_parser("gc")
    g.add_argument("--farm-dir", required=True)
    g.add_argument("--cache", required=True)
    g.add_argument("--keep", type=int, default=2)
    g.add_argument("--min-age", type=int, default=1800)
    a = ap.parse_args(argv)
    if a.cmd == "publish":
        t0 = time.time()
        m = publish(a.repo, a.commit, make_store(a), a.cache, log=lambda x: print(x, file=sys.stderr))
        print(json.dumps({"commit": m["commit"], "shards": len(m["shards"]), "bytes": sum(e["size"] for e in m["shards"]), "seconds": round(time.time() - t0, 1)}))
    elif a.cmd == "fetch":
        manifest = json.load(sys.stdin)
        t0 = time.time()
        st = fetch(manifest, a.dest, a.cache, a.base, a.jobs, log=lambda x: print(x, file=sys.stderr), mesh=a.mesh)
        print(json.dumps(dict(st, seconds=round(time.time() - t0, 1))))
    elif a.cmd == "gc":
        gc(os.path.expanduser(a.farm_dir), os.path.expanduser(a.cache), a.keep, a.min_age, log=lambda x: print(x, file=sys.stderr))
    return 0


if __name__ == "__main__":
    sys.exit(main())
