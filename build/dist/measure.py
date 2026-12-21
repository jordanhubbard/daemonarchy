#!/usr/bin/env python3
"""Measurements for the distribution format (DIST-001): chunk statistics, compression vs xz/zstd of the whole NAR,
chunker throughput, and dedupe between two versions of a path. Read-only on the paths it is given.

    measure.py single [--params MIN,AVG,MAX ...] [--xz-threads N] PATH...
    measure.py pair   [--params MIN,AVG,MAX ...] OLD NEW
    measure.py versions [--params MIN,AVG,MAX ...] [--xz-threads N] [--label TEXT] OLD NEW

``versions`` is for a real old/new pair (two versions of one thing, not two builds of the same version): for each
parameter set it prints the chunk count and mean size of NEW, the zstd size of NEW alone as chunks, the bytes of that
which must be downloaded when OLD is already present (chunks not in OLD's set), and the store size when both are kept
(every distinct chunk of both once), next to whole-NAR zstd and xz of NEW alone and of OLD plus NEW. OLD and NEW are
trees of real files (dereference symlinks first: a NAR stores a symlink as a link).

``single`` prints one line per path and parameter set; ``pair`` prints how many bytes of NEW are already held as chunks
of OLD (shared) and what NEW costs to ship as chunks (zstd of the unshared chunks) against shipping the whole NEW NAR."""
import argparse
import hashlib
import importlib.util
import os
import subprocess
import sys
import time

here = os.path.dirname(os.path.abspath(__file__))
spec = importlib.util.spec_from_file_location("dist", os.path.join(here, "dist.py"))
dist = importlib.util.module_from_spec(spec)
spec.loader.exec_module(dist)


def pipe_size(cmd, blocks):
    """Bytes a compressor command writes for the given blocks, and the seconds it took."""
    t = time.perf_counter()
    p = subprocess.Popen(cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE)
    total = [0]

    def drain():
        while True:
            b = p.stdout.read(1 << 20)
            if not b:
                return
            total[0] += len(b)

    import threading
    th = threading.Thread(target=drain)
    th.start()
    for b in blocks:
        p.stdin.write(b)
    p.stdin.close()
    th.join()
    p.wait()
    return total[0], time.perf_counter() - t


def parse_params(text):
    lo, avg, hi = (int(x) for x in text.split(","))
    return {"min": lo, "avg": avg, "max": hi}


def chunks_of(path, params, fast=None):
    out = []
    for raw in dist.chunk_stream(dist.nar_stream(path), params, fast):
        out.append((hashlib.sha256(raw).hexdigest(), raw))
    return out


def single(args):
    codec = dist.Zstd(args.level)
    for path in args.paths:
        t = time.perf_counter()
        h, nar_size, blocks = hashlib.sha256(), 0, []
        keep = True
        for b in dist.nar_stream(path):
            h.update(b)
            nar_size += len(b)
            if keep:
                blocks.append(b)
                if nar_size > args.ram_mb << 20:
                    keep, blocks = False, []
        t_nar = time.perf_counter() - t
        base = os.path.basename(os.path.normpath(path))
        xz, t_xz = pipe_size(["xz", "-6", "-T%d" % args.xz_threads, "-c"], dist.nar_stream(path))
        zs, t_zs = pipe_size(["zstd", "-%d" % args.level, "-q", "-c"], dist.nar_stream(path))
        print("%s NAR %d bytes (nar+sha256 %.1f MB/s)  xz-6/T%d %d (%.1f%%)  zstd-%d %d (%.1f%%)" % (
            base, nar_size, nar_size / 1e6 / t_nar, args.xz_threads, xz, 100.0 * xz / nar_size, args.level, zs, 100.0 * zs / nar_size))
        for params in args.params:
            sizes, comp, seen = [], 0, set()
            res = {}
            for label, fast in (("pure", False), ("numpy", True)):
                if fast and dist._np is None:
                    continue
                source = blocks if keep else dist.nar_stream(path)
                data_mb = nar_size
                if label == "pure" and nar_size > args.pure_mb << 20:
                    # time the reference on a prefix only
                    prefix, got = [], 0
                    for b in (blocks if keep else dist.nar_stream(path)):
                        prefix.append(b)
                        got += len(b)
                        if got > args.pure_mb << 20:
                            break
                    source, data_mb = prefix, got
                t = time.perf_counter()
                for _raw in dist.chunk_stream(source, params, fast):
                    pass
                res[label] = data_mb / 1e6 / (time.perf_counter() - t)
            t = time.perf_counter()
            for raw in dist.chunk_stream(blocks if keep else dist.nar_stream(path), params):
                d = hashlib.sha256(raw).digest()
                sizes.append(len(raw))
                if d not in seen:
                    seen.add(d)
                    comp += len(codec.compress(raw))
            print("  params %d/%d/%d: %d chunks, avg %d min %d max %d, chunked+zstd-%d %d bytes (%.1f%% of NAR), "
                  "chunker MB/s %s" % (params["min"], params["avg"], params["max"], len(sizes), sum(sizes) // max(1, len(sizes)),
                                       min(sizes, default=0), max(sizes, default=0), codec.level, comp, 100.0 * comp / nar_size,
                                       ", ".join("%s %.1f" % kv for kv in res.items())))


def pair(args):
    codec = dist.Zstd(args.level)
    for params in args.params:
        old = {d: len(r) for d, r in chunks_of(args.old, params)}
        new, shared_b, new_comp, total, new_b = [], 0, 0, 0, 0
        seen = set()
        for d, raw in chunks_of(args.new, params):
            total += len(raw)
            if d in old or d in seen:
                shared_b += len(raw)
            else:
                new_b += len(raw)
                new_comp += len(codec.compress(raw))
            seen.add(d)
        whole, _ = pipe_size(["zstd", "-%d" % args.level, "-q", "-c"], dist.nar_stream(args.new))
        print("params %d/%d/%d: NEW %d bytes, %d bytes (%.1f%%) already in OLD; to ship NEW: %d bytes as chunks vs %d as whole zstd NAR (%.1f%%)"
              % (params["min"], params["avg"], params["max"], total, shared_b, 100.0 * shared_b / max(1, total), new_comp, whole,
                 100.0 * new_comp / max(1, whole)))


def versions(args):
    codec = dist.Zstd(args.level)
    whole = {}
    for tag, path in (("old", args.old), ("new", args.new)):
        zs, _ = pipe_size(["zstd", "-%d" % args.level, "-q", "-c"], dist.nar_stream(path))
        xz, _ = pipe_size(["xz", "-6", "-T%d" % args.xz_threads, "-c"], dist.nar_stream(path))
        nar = sum(len(b) for b in dist.nar_stream(path))
        whole[tag] = (nar, zs, xz)
    print("%s whole NAR: old %d bytes (zstd-%d %d, xz-6 %d); new %d bytes (zstd-%d %d, xz-6 %d); old+new kept as whole NARs: "
          "zstd %d, xz %d" % (args.label, whole["old"][0], args.level, whole["old"][1], whole["old"][2], whole["new"][0],
                              args.level, whole["new"][1], whole["new"][2], whole["old"][1] + whole["new"][1],
                              whole["old"][2] + whole["new"][2]))
    for params in args.params:
        csize = {}                                   # digest -> (raw, compressed), each distinct chunk compressed once

        def run(path):
            order = []
            for d, raw in chunks_of(path, params):
                if d not in csize:
                    csize[d] = (len(raw), len(codec.compress(raw)))
                order.append(d)
            return order
        old, new = run(args.old), run(args.new)
        old_set, new_set = set(old), set(new)
        new_alone = sum(csize[d][1] for d in new_set)
        old_alone = sum(csize[d][1] for d in old_set)
        fetch = sum(csize[d][1] for d in new_set - old_set)
        fetch_raw = sum(csize[d][0] for d in new_set - old_set)
        new_raw = sum(csize[d][0] for d in new)
        shared_raw = sum(csize[d][0] for d in new if d in old_set)
        both = sum(csize[d][1] for d in old_set | new_set)
        print("%s params %d/%d/%d: new %d chunks (%d distinct), mean %d; new alone %d bytes (%.1f%% of NAR); "
              "to download with old present %d bytes (%.1f%% of new alone; %.1f%% of new's raw bytes are in old); "
              "both kept: %d bytes (old alone %d, sum of separate %d, dedupe saves %.1f%%)"
              % (args.label, params["min"], params["avg"], params["max"], len(new), len(new_set), new_raw // max(1, len(new)),
                 new_alone, 100.0 * new_alone / whole["new"][0], fetch, 100.0 * fetch / max(1, new_alone),
                 100.0 * shared_raw / max(1, new_raw), both, old_alone, old_alone + new_alone,
                 100.0 * (1 - both / max(1, old_alone + new_alone))))


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest="verb", required=True)
    for name in ("single", "pair", "versions"):
        p = sub.add_parser(name)
        p.add_argument("--params", action="append", type=parse_params, default=None)
        p.add_argument("--level", type=int, default=3, help="zstd level for chunks and for the whole-NAR comparison")
        if name == "single":
            p.add_argument("paths", nargs="+")
            p.add_argument("--xz-threads", type=int, default=1)
            p.add_argument("--ram-mb", type=int, default=600, help="keep the NAR in memory up to this size for timing")
            p.add_argument("--pure-mb", type=int, default=64, help="time the pure chunker on at most this many MB")
        else:
            p.add_argument("old")
            p.add_argument("new")
            if name == "versions":
                p.add_argument("--xz-threads", type=int, default=1)
                p.add_argument("--label", default="")
    args = ap.parse_args()
    args.params = args.params or [dist.DEFAULT_PARAMS]
    {"single": single, "pair": pair, "versions": versions}[args.verb](args)


if __name__ == "__main__":
    main()
