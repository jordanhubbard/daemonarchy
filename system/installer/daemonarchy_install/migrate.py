"""Migrating an installed machine from the separate ``/usr/src`` and ``/usr/ports`` trees to the monorepo (INSTALL-001).

Never destroys. The old trees are surveyed (local modifications and untracked work are detected and reported), snapshotted, renamed to
``<pool>/usr-src.pre-mono`` and ``<pool>/usr-ports.pre-mono`` and mounted read-only at ``/usr/old/src`` and ``/usr/old/ports`` (a tree that is a
plain directory is moved there instead). Then ``<pool>/monorepo`` is created with ``-u``, mounted at ``/usr/src``, filled from a signed set (or a git
clone) and the compatibility view is generated from the taxonomy map (``source.py``). Destroying an old tree is a separate, explicit,
operator-confirmed action and is not part of this module: no step of a migration plan destroys anything that existed before (the only
``destroy`` commands are *undo* commands for the snapshot this run took).
"""
import hashlib
import json
import os
import subprocess
from dataclasses import dataclass, field

from . import config as cfg, source as srcmod
from .layout import SOURCE_DATASET, SOURCE_MOUNT
from .model import Plan, Profile, Step

TREES = (("src", "/usr/src", "usr-src.pre-mono", "/usr/old/src"), ("ports", "/usr/ports", "usr-ports.pre-mono", "/usr/old/ports"))
REPORT_DIR = "var/db/daemonarchy/migration"
SNAP = "pre-mono"
LIST_LIMIT = 200


class MigrateError(ValueError):
    pass


@dataclass
class Tree:
    kind: str                       # "src" or "ports"
    path: str                       # where it is mounted: /usr/src or /usr/ports
    exists: bool = False
    dataset: str = ""               # the ZFS dataset mounted there, "" for a plain directory
    mountpoint: str = ""            # the dataset's mountpoint property (restored by undo)
    method: str = "none"            # "git status", "checksum scan" or "none"
    modified: list = field(default_factory=list)
    untracked: list = field(default_factory=list)
    files: int = 0
    digest: str = ""                # checksum scan: SHA-256 over the sorted (path, file digest) lines
    note: str = ""
    already: bool = False           # <pool>/usr-*.pre-mono exists: this tree was migrated before

    def dirty(self):
        return bool(self.modified or self.untracked)


@dataclass
class Survey:
    pool: str
    trees: list
    has_monorepo_dataset: bool = False


def _run(argv, cwd=None):
    r = subprocess.run(argv, cwd=cwd, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
    return r.returncode, r.stdout.decode(errors="replace")


def zfs_datasets(run):
    """``{name: mountpoint}`` of every file system dataset."""
    rc, out = run(["zfs", "list", "-H", "-t", "filesystem", "-o", "name,mountpoint"])
    if rc:
        raise MigrateError("zfs list failed: is this a ZFS system?")
    return {l.split("\t")[0]: l.split("\t")[1] for l in out.splitlines() if "\t" in l}


def parse_porcelain(text):
    """``(modified, untracked)`` path lists from ``git status --porcelain=v1 -z``-less output (one ``XY path`` per line)."""
    mod, unt = [], []
    for line in text.splitlines():
        if len(line) < 4:
            continue
        (unt if line[:2] == "??" else mod).append(line[3:])
    return mod, unt


def checksum_scan(path):
    """No pristine source to compare with: count and digest the files so the state is recorded. Returns (files, digest)."""
    h, n = hashlib.sha256(), 0
    for dirpath, dirs, files in os.walk(path):
        dirs.sort()
        for f in sorted(files):
            p = os.path.join(dirpath, f)
            rel = os.path.relpath(p, path)
            try:
                if os.path.islink(p):
                    d = "link:" + os.readlink(p)
                else:
                    fh = hashlib.sha256()
                    with open(p, "rb") as fp:
                        for chunk in iter(lambda: fp.read(1 << 20), b""):
                            fh.update(chunk)
                    d = fh.hexdigest()
            except OSError as e:
                d = "unreadable:%s" % e.__class__.__name__
            h.update(("%s\t%s\n" % (rel, d)).encode())
            n += 1
    return n, h.hexdigest()


def survey(root="/", pool="", run=None):
    """Look at the old trees. Changes nothing. ``root`` is the system's root (a scratch directory in tests)."""
    run = run or _run
    ds = zfs_datasets(run)
    pre = root.rstrip("/")                          # with an altroot, zfs shows every mountpoint under it
    if not pool:                  # a live system: the pool that holds the root file system, and only that one
        roots = sorted({n.split("/")[0] for n, mp in ds.items() if mp == (pre or "/")})
        if len(roots) != 1:
            raise MigrateError("cannot tell which pool holds the root file system (%s): name it in the configuration" % (", ".join(roots) or "none"))
        pool = roots[0]
    if not pool:
        raise MigrateError("no pool: name it in the configuration")
    # only this pool's datasets are ever considered: a host can have other pools (or, with --root, its own /usr/src) mounted at the same paths
    ds = {n: mp for n, mp in ds.items() if n == pool or n.startswith(pool + "/")}
    trees = []
    for kind, path, _pre, _old in TREES:
        t = Tree(kind, path)
        real = root.rstrip("/") + path
        t.exists = os.path.isdir(real) and bool(os.listdir(real))
        for name, mp in ds.items():
            if mp == pre + path:
                t.dataset, t.mountpoint = name, path
        if t.dataset:
            t.exists = True
        trees.append(t)
    for t, (kind, path, pre, old) in zip(trees, TREES):
        t.already = ("%s/%s" % (pool, pre)) in ds
        if not t.exists:
            continue
        real = root.rstrip("/") + t.path
        if os.path.isdir(os.path.join(real, ".git")):
            rc, out = run(["git", "-C", real, "status", "--porcelain=v1", "--untracked-files=all"])
            if rc == 0:
                t.method = "git status"
                t.modified, t.untracked = parse_porcelain(out)
                continue
            t.note = "git status failed; fell back to a checksum scan"
        t.method = "checksum scan"
        t.files, t.digest = checksum_scan(real)
        t.note = (t.note + "; " if t.note else "") + "no pristine source to compare with: local modifications cannot be told apart; treat the tree as possibly modified"
    return Survey(pool, trees, ("%s/%s" % (pool, SOURCE_DATASET)) in ds)


def report_text(sv):
    out = ["Old source trees (survey; nothing has been changed):"]
    for t in sv.trees:
        if not t.exists:
            out.append("  %-10s not present" % t.path)
            continue
        where = "dataset %s" % t.dataset if t.dataset else "plain directory"
        if t.already:
            out.append("  %-10s %s: a pre-mono copy already exists" % (t.path, where))
        if t.method == "git status":
            out.append("  %-10s %s: %d modified, %d untracked (git status)" % (t.path, where, len(t.modified), len(t.untracked)))
            for tag, items in (("modified", t.modified), ("untracked", t.untracked)):
                for i in items[:LIST_LIMIT]:
                    out.append("      %s %s" % (tag, i))
                if len(items) > LIST_LIMIT:
                    out.append("      ... and %d more %s" % (len(items) - LIST_LIMIT, tag))
        else:
            out.append("  %-10s %s: %d files, checksum %s (%s)" % (t.path, where, t.files, t.digest[:16], t.note))
    out.append("The old trees are kept: snapshot, rename, read-only under /usr/old. Destroying them is a separate, explicit action.")
    return "\n".join(out) + "\n"


def _mount(ds):
    """Mount unless mounted: ``zfs set mountpoint`` and ``zfs rename`` may already have mounted the dataset (they do on FreeBSD)."""
    return ["sh", "-c", 'if [ "$(zfs get -H -o value mounted "$1")" != yes ]; then zfs mount "$1"; fi', "mount-if-needed", ds]


def migrate_config(data):
    """The configuration of a migration: a subset of the install configuration (no disk is touched). Unknown fields are refused."""
    allowed = {"format", "pool", "sources", "trusted_keys", "allow_unsigned_dev", "source", "source_set", "source_git"}
    extra = sorted(set(data) - allowed)
    if extra:
        raise cfg.ConfigError("%s: unknown field for a migration" % extra[0])
    d = dict(data)
    d.pop("format", None)
    pool = d.pop("pool", "")
    if d.get("source", "none") not in ("set", "git"):
        raise cfg.ConfigError("source: a migration needs source set or git")
    # "none0" stands in for the disk the install configuration requires; a migration never reads it
    c = cfg.parse(dict(d, disk="none0", profile="migrate-source"))
    c.pool = pool
    return c


def build_plan(config, sv, source_info, arch, root="/"):
    """The plan: report, then per old tree snapshot / rename / read-only / mount at /usr/old, then the monorepo dataset, its content and the
    compatibility view, then a check. Raises MigrateError for a state it will not touch."""
    pool = sv.pool
    if sv.has_monorepo_dataset:
        raise MigrateError("%s/%s already exists: the machine looks migrated; nothing to do" % (pool, SOURCE_DATASET))
    if config.source == "set" and source_info is None:
        raise MigrateError("source set requested but no source set was resolved")
    if config.source == "set" and source_info.signature != "verified" and not (
            source_info.signature == "unsigned-dev" and config.allow_unsigned_dev):
        raise MigrateError("the source set's signature was not verified (%s)" % source_info.signature)
    warnings = []
    if config.source == "git":
        warnings.append("the monorepo is cloned from %s: git content is NOT signature-checked" % config.source_git)
    if config.source == "set" and source_info.signature == "unsigned-dev":
        warnings.append("DEVELOPMENT: the source set is not signed; accepted only because allow_unsigned_dev is set")
    for t in sv.trees:
        if t.already and t.exists:
            raise MigrateError("%s is still present and %s/%s exists: resolve this by hand (never overwritten)" % (
                t.path, pool, dict((k, p) for k, _a, p, _b in TREES)[t.kind]))
        if t.exists and t.dirty():
            warnings.append("%s has %d modified and %d untracked paths: kept under /usr/old/%s, never destroyed" % (
                t.path, len(t.modified), len(t.untracked), t.kind))
        elif t.exists and t.method == "checksum scan":
            warnings.append("%s could not be compared with a pristine source: kept under /usr/old/%s, never destroyed" % (t.path, t.kind))
    steps = []

    def add(*a, **k):
        steps.append(Step(*a, **k))
    r = root.rstrip("/")
    add("report", "Write the survey of the old trees", "disk", "partition", kind="action", name="write-migration-report",
        params={"target": root, "text": report_text(sv), "survey": [_tree_dict(t) for t in sv.trees]})
    old_base = r + "/usr/old"
    for t, (kind, path, pre, old) in zip(sv.trees, TREES):
        if not t.exists:
            continue
        if t.dataset:
            new = "%s/%s" % (pool, pre)
            add("snapshot-" + kind, "Snapshot %s as @%s" % (t.dataset, SNAP), "disk", "partition",
                argv=["zfs", "snapshot", "-r", "%s@%s" % (t.dataset, SNAP)], undo=[["zfs", "destroy", "-r", "%s@%s" % (t.dataset, SNAP)]])
            add("unmount-" + kind, "Unmount %s" % t.dataset, "disk", "partition", argv=["zfs", "unmount", t.dataset],
                undo=[_mount(t.dataset)], destructive=True)
            add("rename-" + kind, "Rename %s to %s (kept, not destroyed)" % (t.dataset, new), "disk", "partition",
                argv=["zfs", "rename", "-u", t.dataset, new], undo=[["zfs", "rename", "-u", new, t.dataset]], destructive=True)
            add("readonly-" + kind, "Make %s read-only" % new, "disk", "partition", argv=["zfs", "set", "readonly=on", new],
                undo=[["zfs", "inherit", "readonly", new]])
            add("mountpoint-" + kind, "Mount %s at %s" % (new, old), "disk", "partition", argv=["zfs", "set", "mountpoint=" + old, new],
                undo=[["zfs", "set", "mountpoint=" + t.mountpoint, new]])
            add("mount-old-" + kind, "Mount %s" % new, "disk", "partition", argv=_mount(new), undo=[["zfs", "unmount", new]])
        else:
            add("mkdir-old-" + kind, "Make /usr/old", "disk", "partition", argv=["mkdir", "-p", old_base])
            add("move-" + kind, "Move %s to %s (kept, not destroyed)" % (path, old), "disk", "partition",
                argv=["mv", r + path, r + old], undo=[["mv", r + old, r + path]], destructive=True)
    mono = "%s/%s" % (pool, SOURCE_DATASET)
    add("create-monorepo", "Create %s (mounted at %s)" % (mono, SOURCE_MOUNT), "disk", "pool",
        argv=["zfs", "create", "-u", "-o", "mountpoint=" + SOURCE_MOUNT, "-o", "canmount=on", "-o", "setuid=off", mono],
        undo=[["zfs", "destroy", mono]])      # undo of this run's own, still empty dataset
    add("mount-monorepo", "Mount %s" % mono, "disk", "pool", argv=["zfs", "mount", mono], undo=[["zfs", "unmount", mono]])
    srcmod.source_steps(config, pool, root, source_info, add)
    add("verify-migration", "Check the new tree and the kept trees", "finish", "finish", kind="action", name="verify-migration",
        params={"target": root, "kept": [old for t, (_k, _p, _pre, old) in zip(sv.trees, TREES) if t.exists],
                "map": srcmod.MAP_PATH})
    summary = {"pool": pool, "source": config.source, "monorepo": mono, "kept": {t.kind: ("%s/%s" % (pool, dict((k, p) for k, _a, p, _b in TREES)[t.kind]) if t.dataset else "/usr/old/" + t.kind)
                                                                              for t in sv.trees if t.exists},
               "destroys": 0, "steps": len(steps)}
    return Plan(arch, Profile("migrate-source", "Migrate the source trees to the monorepo", arch, "0" * 64), "(no disk)", steps, warnings, summary)


def _tree_dict(t):
    return {"kind": t.kind, "path": t.path, "exists": t.exists, "dataset": t.dataset, "method": t.method, "modified": t.modified[:LIST_LIMIT],
            "untracked": t.untracked[:LIST_LIMIT], "files": t.files, "digest": t.digest, "note": t.note}


def plan_text(plan, sv):
    out = [report_text(sv), "Migration plan (dry run: nothing has been changed)", ""]
    for w in plan.warnings:
        out.append("WARNING: " + w)
    for n, s in enumerate(plan.steps, 1):
        import shlex
        what = shlex.join(s.argv) if s.kind == "exec" else "%s" % s.name
        out.append("  %s %2d. %s" % ("!" if s.destructive else " ", n, s.title))
        out.append("         %s" % what)
    out += ["", "! marks a step that renames or moves something that exists now. No step destroys anything."]
    return "\n".join(out) + "\n"
