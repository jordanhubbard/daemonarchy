#!/usr/bin/env python3
"""The set-making half of the installer end-to-end harness (INSTALL-001), run by `installer-e2e mkset|sign` (tools/installer-e2e).

    e2e_sets.py mkset --src / --out DIR [--extra-store DIR]... [--monorepo DIR]
    e2e_sets.py sign  --dist DIR --out DIR [--store DIR] [--manifest base] [--arch A]

Builder-side tool, kept as Python only because it drives build/dist/dist.py (pack, chunk store, canonical JSON) and
build/closure/mkdist.py, which are Python builder tools; it goes when those are converted. The signing key is a throwaway
generated for the run; only the public half is written. Standard library only."""
import argparse
import base64
import json
import os
import re
import shutil
import signal
import stat
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "..", "..", "..", ".."))
sys.path.insert(0, os.path.dirname(HERE))

from daemonarchy_install import distlib, ed25519 as ed, mkset, verify  # noqa: E402

ABI_TAG = "e2e"
MASTER = "etc/master.passwd"        # the account database file of the build host


def sign(seed, msg):
    h = ed.H(seed)
    a = int.from_bytes(h[:32], "little") & ((1 << 254) - 8) | (1 << 254)
    pk = ed.encode_point(ed.scalar_base(a))
    r = int.from_bytes(ed.H(h[32:] + msg), "little") % ed.Q
    big_r = ed.encode_point(ed.scalar_base(r))
    k = int.from_bytes(ed.H(big_r + pk + msg), "little") % ed.Q
    return pk, big_r + ((r + k * a) % ed.Q).to_bytes(32, "little")


def _filter_lines(text, keep):
    return "".join(l for l in text.splitlines(True) if keep(l.split(":")))


def _master_from_passwd(passwd, keep):
    """The system accounts of the build host as an ``etc/master.passwd`` with locked passwords, made from the world-readable ``etc/passwd``:
    the build host's password database is never read, so no password hash of it goes into a test set."""
    out = []
    for line in passwd.splitlines():
        f = line.split(":")
        if len(f) == 7 and keep(f):
            out.append(":".join([f[0], "*", f[2], f[3], "", "0", "0", f[4], f[5], f[6]]) + "\n")
    return "".join(out)


def specs(src):
    def read(rel):
        with open(os.path.join(src, rel), "r") as f:
            return f.read()
    etc_excl = ["etc/ssh/ssh_host_*", "etc/rc.conf", "etc/rc.conf.local", "etc/fstab", "etc/hostid", "etc/machine-id", "etc/localtime",
                "etc/resolv.conf", "etc/passwd", "etc/pwd.db", "etc/spwd.db", "etc/master.passwd", "etc/group", "etc/nix*",
                "etc/ssl/private*", "etc/hosts.equiv"]
    users = lambda f: len(f) > 2 and (f[2].isdigit() and int(f[2]) < 1000 or f[2] == "65534")
    groups = lambda f: len(f) > 2 and (f[2].isdigit() and int(f[2]) < 1000 or f[2] == "65534")
    skeleton = [("dev", 0o755), ("tmp", 0o1777), ("mnt", 0o755), ("proc", 0o755), ("home", 0o755), ("media", 0o755), ("nix", 0o755),
                ("var", 0o755), ("var/db", 0o755), ("var/empty", 0o555), ("var/log", 0o755), ("var/run", 0o755), ("var/tmp", 0o1777),
                ("var/mail", 0o755), ("var/spool", 0o755), ("var/cron", 0o755), ("var/cron/tabs", 0o700), ("var/at", 0o755),
                ("var/crash", 0o755), ("var/cache", 0o755), ("var/audit", 0o700), ("var/heimdal", 0o700)]
    return [
        {"name": "kernel", "version": "1", "include": ["boot/kernel"], "exclude": ["boot/kernel/*.symbols", "boot/kernel/*.debug"]},
        {"name": "boot-files", "version": "1", "include": ["boot"],
         "exclude": ["boot/kernel*", "boot/modules*", "boot/efi*", "boot/zfs*", "boot/*.old", "boot/loader.conf.local", "boot/entropy"]},
        {"name": "base", "version": "1", "include": ["bin", "sbin", "lib", "libexec", "rescue", "root", "etc", "usr/bin", "usr/sbin",
                                                       "usr/lib", "usr/libexec", "usr/share"],
         "exclude": etc_excl + ["usr/share/man*", "usr/share/doc*", "usr/share/examples*", "usr/share/info*", "usr/share/i18n*",
                                "usr/lib/debug*", "usr/lib/*.a", "root/.ssh*", "root/.history", "root/.cache*", "root/*"],
         "overrides": {MASTER: _master_from_passwd(read("etc/passwd"), users).encode(),
                       "etc/group": _filter_lines(read("etc/group"), groups).encode()},
         "override_modes": {MASTER: 0o600},
         "dirs": skeleton},
    ]


def extra_packages(dirs):
    """The store directories of dist_set outputs (``//build/nix/world:cxx_set`` ``store/``): Bazel-built 1.7 packages laid over the host-made base."""
    out = []
    for d in dirs or []:
        for name in sorted(os.listdir(d)):
            p = os.path.join(d, name)
            if os.path.isfile(os.path.join(p, "nix-support", "install-manifest")):
                out.append(os.path.abspath(p))
    return out


def expected_files(extra):
    """[(dest, real mode)] of the regular files the extra packages install, from their install manifests."""
    rows = []
    for p in extra:
        with open(os.path.join(p, "nix-support", "install-manifest")) as f:
            for line in f:
                t = line.split()
                if len(t) == 4 and t[0] == "f":
                    rows.append((t[3], int(t[2], 8)))
    return sorted(rows)


def _load_mkdist():
    import importlib.util
    spec = importlib.util.spec_from_file_location("mkdist", os.path.join(ROOT, "build", "closure", "mkdist.py"))
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


def _sign_set(dist, dist_dir, digest, seed, keyname):
    """Sign every path of the set and the set itself with the throwaway key (what a release step would do with a real one)."""
    sm_path = os.path.join(dist_dir, "sets", digest + ".json")
    with open(sm_path) as f:
        sm = json.load(f)
    for d in sm["paths"]:
        mp = os.path.join(dist_dir, "paths", d + ".json")
        with open(mp) as f:
            m = json.load(f)
        fp = dist.fingerprint(m["storePath"], m["narHash"], m["narSize"], m["references"])
        m["signatures"] = ["%s:%s" % (keyname, base64.b64encode(sign(seed, fp.encode())[1]).decode())]
        with open(mp, "wb") as f:
            f.write(dist.canonical(m))
    sm["signatures"] = ["%s:%s" % (keyname, base64.b64encode(sign(seed, (verify.SET_MESSAGE % digest).encode())[1]).decode())]
    with open(sm_path, "wb") as f:
        f.write(dist.canonical(sm))


def cmd_mkset(a):
    """Build the set of ``profiles/base.manifest.json`` with the manifest-to-set tool (build/closure/mkdist.py).

    Only ``world:members`` can be filled here: three packages made from this machine (kernel, boot files, base) stand for the
    world's members. Every other root of the manifest (Nix, the installer, ports) is not built, so the set is made with
    ``--partial``: mkdist names it ``base-partial`` and reports what is missing. The installer calls it out as PARTIAL."""
    dist = distlib.load()
    mk = _load_mkdist()
    out = os.path.abspath(a.out)
    store_dir = os.path.join(out, "store")
    dist_dir = os.path.join(out, "dist")
    shutil.rmtree(out, ignore_errors=True)
    os.makedirs(out)
    t0 = time.time()
    paths = mkset.make_packages(a.src, specs(a.src), store_dir)
    extra = extra_packages(a.extra_store)
    print("packages: %s (%.0fs)" % (", ".join(os.path.basename(p) for p in paths), time.time() - t0), file=sys.stderr)
    arch = {"x86_64": "amd64", "amd64": "amd64", "aarch64": "aarch64", "arm64": "aarch64"}[os.uname().machine]
    abi = "freebsd-%s-%s" % (os.uname().release.split("-")[0], ABI_TAG)
    refs = {p: "bazel://e2e/%s" % os.path.basename(p).split("-", 1)[1] for p in paths}
    refs.update({p: "bazel://extra/%s" % os.path.basename(p).split("-", 1)[1] for p in extra})     # packages built by Bazel (dist_set's store)
    index = {"format": mk.INDEX_FORMAT, "world": sorted(refs.values()),
             "packages": {ref: {"store": p, "requires": []} for p, ref in refs.items()}}
    finder = mk.mf.Finder([os.path.join(ROOT, "profiles")])
    res = mk.make_set(finder, "base", arch, index, dist_dir, abi, partial=True)
    digest = res["set"]
    print("mkdist: set %s manifest %s packages %d missing %d" % (digest, res["manifest"], res["packages"], len(res["missing"])), file=sys.stderr)
    seed = os.urandom(32)                      # throwaway; never written
    pk, _ = sign(seed, b"")
    keyname = "e2e-throwaway-1"
    _sign_set(dist, dist_dir, digest, seed, keyname)
    # a small monorepo as its own signed set: the real taxonomy map (the installer generates the compatibility links from it) and a README
    tree = os.path.join(out, "monotree")
    if a.monorepo:      # the real repository (checkout and .git) as the source set: a real-size set instead of the two small files
        shutil.copytree(a.monorepo, os.path.join(tree, "usr", "src"), symlinks=True)
    else:
        for rel in ("build/fetch/taxonomy-map.tsv",):
            os.makedirs(os.path.dirname(os.path.join(tree, "usr", "src", rel)), exist_ok=True)
            shutil.copy(os.path.join(ROOT, rel), os.path.join(tree, "usr", "src", rel))
        with open(os.path.join(tree, "usr", "src", "README"), "w") as f:
            f.write("end-to-end test monorepo\n")
    # the set carries a real .git with README and the map committed, so the installed tree is a checkout and `git status` can be checked
    gitenv = dict(os.environ, GIT_AUTHOR_NAME="e2e", GIT_AUTHOR_EMAIL="e2e@example.invalid", GIT_COMMITTER_NAME="e2e", GIT_COMMITTER_EMAIL="e2e@example.invalid",
                  GIT_CONFIG_GLOBAL="/dev/null", GIT_CONFIG_SYSTEM="/dev/null")
    srcdir = os.path.join(tree, "usr", "src")
    for argv in (() if a.monorepo else (["init", "-q"], ["add", "-A"], ["commit", "-q", "-m", "e2e monorepo"])):
        subprocess.run(["git", "-C", srcdir] + argv, env=gitenv, check=True)
    mono = mkset.make_package(tree, {"name": "monorepo-src", "version": "1", "include": ["usr"], "dirs": []}, store_dir)
    sdigest = dist.pack(dist.ChunkStore(dist_dir, dist.Zstd()), [mono], "monorepo-src", "1.7.0-test", abi=abi, stratum="source")
    _sign_set(dist, dist_dir, sdigest, seed, keyname)
    # the choice list, written by mkdist as the spec says; the manifest itself is already at dist/manifests/<digest>.json.
    # Nothing signs the manifest: the signed set that names its digest is what makes it trusted.
    with open(os.path.join(dist_dir, "catalog.json"), "w") as f:
        json.dump(mk.catalog(["base:%s:%s:%s" % (arch, digest, res["manifest"])], finder), f, indent=2, sort_keys=True)
    with open(os.path.join(out, "public-key"), "w") as f:
        f.write("%s:%s\n" % (keyname, base64.b64encode(pk).decode()))
    shutil.rmtree(store_dir)
    st = dist.stat_set(digest, [dist_dir])
    print("set %s: %d paths, %d bytes, %d chunks" % (digest, st["paths"], st["narBytes"], st["uniqueChunks"]))
    with open(os.path.join(out, "extra-files.json"), "w") as f:       # what the Bazel-built packages must put on the target (checked by install --check)
        json.dump(expected_files(extra), f)
    for name, value in (("set-digest", digest), ("manifest-digest", res["manifest"]), ("source-set-digest", sdigest)):
        with open(os.path.join(out, name), "w") as f:
            f.write(value + "\n")


def cmd_sign(a):
    """Make e2e media from a set that Bazel built (``//build/nix/world:base_set`` or ``desktop_set``: ``dist/`` and ``store/``): copy the
    dist, sign the set and its paths with a throwaway key (the real release step signs with the real key and never here), write the choice
    list and the files install --check looks for. The result has the layout install wants: OUT/dist, OUT/public-key, OUT/manifest-digest,
    OUT/extra-files.json. The set carries no source set: install it without --source."""
    dist = distlib.load()
    mk = _load_mkdist()
    out = os.path.abspath(a.out)
    dist_dir = os.path.join(out, "dist")
    shutil.rmtree(out, ignore_errors=True)
    os.makedirs(out)
    shutil.copytree(a.dist, dist_dir, symlinks=True)
    os.chmod(dist_dir, 0o755)
    for root, dirs, files in os.walk(dist_dir):     # Bazel outputs are read-only
        for n in dirs + files:
            os.chmod(os.path.join(root, n), 0o755 if n in dirs else 0o644)
    sets = []
    for n in os.listdir(os.path.join(dist_dir, "sets")):
        with open(os.path.join(dist_dir, "sets", n)) as f:
            sm = json.load(f)
        if sm.get("manifest", {}).get("name") == a.manifest:
            sets.append((n[:-5], sm))
    if len(sets) != 1:
        sys.exit("expected one set made from the %s manifest in %s, found %d" % (a.manifest, a.dist, len(sets)))
    digest, sm = sets[0]
    mdigest = sm["manifest"]["digest"]
    seed = os.urandom(32)
    pk, _ = sign(seed, b"")
    keyname = "e2e-throwaway-1"
    _sign_set(dist, dist_dir, digest, seed, keyname)
    arch = {"x86_64": "amd64", "amd64": "amd64", "aarch64": "aarch64", "arm64": "aarch64"}.get(a.arch, a.arch)
    finder = mk.mf.Finder([os.path.join(ROOT, "profiles")])
    with open(os.path.join(dist_dir, "catalog.json"), "w") as f:
        json.dump(mk.catalog(["%s:%s:%s:%s" % (a.manifest, arch, digest, mdigest)], finder), f, indent=2, sort_keys=True)
    with open(os.path.join(out, "public-key"), "w") as f:
        f.write("%s:%s\n" % (keyname, base64.b64encode(pk).decode()))
    rows = expected_files(extra_packages([a.store])) if a.store else []
    with open(os.path.join(out, "extra-files.json"), "w") as f:
        json.dump(rows, f)
    for name, value in (("set-digest", digest), ("manifest-digest", mdigest)):
        with open(os.path.join(out, name), "w") as f:
            f.write(value + "\n")
    st = dist.stat_set(digest, [dist_dir])
    print("set %s (%s): %d paths, %d bytes, %d chunks; %d files to check" % (digest, sm["name"], st["paths"], st["narBytes"], st["uniqueChunks"], len(rows)))
    return 0


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest="verb", required=True)
    m = sub.add_parser("mkset")
    m.add_argument("--src", default="/")
    m.add_argument("--out", required=True)
    m.add_argument("--extra-store", action="append", default=[])
    m.add_argument("--monorepo")
    g0 = sub.add_parser("sign")
    g0.add_argument("--dist", required=True)
    g0.add_argument("--store")
    g0.add_argument("--out", required=True)
    g0.add_argument("--manifest", default="base")
    g0.add_argument("--arch", default=os.uname().machine)
    a = ap.parse_args(argv)
    return {"mkset": lambda x: cmd_mkset(x) or 0, "sign": cmd_sign}[a.verb](a)


if __name__ == "__main__":
    sys.exit(main())
