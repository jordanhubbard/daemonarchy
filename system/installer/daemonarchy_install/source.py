"""The monorepo source tree in ``/usr/src`` and the compatibility view of the old ``/usr/src`` and ``/usr/ports`` paths.

Daemonarchy 1.7 has one source tree, the monorepo, on its own ZFS dataset (``<pool>/monorepo``, mounted at ``/usr/src``), shared by every
boot environment. The old separate ports tree is retired: new installs have no ``/usr/ports`` dataset. Content comes from a signed DIST-001 set
(the default: from the medium or the sources) or, as a network option, from a git clone. A clone is not signature-checked and the plan says so.

The compatibility view is **generated from the taxonomy map** (``build/fetch/taxonomy-map.tsv`` inside the installed tree), never from a layout
written into the installer:

* ``/usr/ports/<category>/<name>`` -> ``/usr/src/<new>``   for every ``port`` row (in the boot environment, outside the dataset);
* ``/usr/src/<old path>``           -> ``/usr/src/<new>``   for every row whose origin is ``src:<old path>`` (inside the checkout).

The old-path links inside ``/usr/src`` must not disturb the checkout. Rules: a link is never created over an existing path (tracked or not, file,
directory or foreign link) or over a path git tracks, even a deleted one; such links are skipped and reported as conflicts. When the tree has a
``.git``, every link (and nothing else) is listed in ``.git/info/exclude`` inside an installer-managed block, so ``git status`` stays clean and no
tracked file is touched; a tree from a signed set has no ``.git`` and needs nothing. A link below another link (``sys/compat/linux`` under ``sys``)
is not made: it would resolve into the tree and could be written through. Rows with no destination (``pruned``, ``port-pending``) get none.

Regenerating (when the map changes, for example after the taxonomy rename lands): ``python3 -m daemonarchy_install compat-links --root R`` removes the
links the last run made (only symbolic links listed in ``var/db/daemonarchy/compat-links.json``, never anything else), makes the new ones, rewrites the exclude
block and the record. ``--dry-run`` lists what would be made and the conflicts. The installer runs the same code at the end of an install or migration.
"""
import hashlib
import json
import os
import subprocess

from .layout import ALTROOT, SOURCE_DATASET, SOURCE_MOUNT

MAP_PATH = "build/fetch/taxonomy-map.tsv"
PORTS_ROOT = "/usr/ports"
RECORD = "var/db/daemonarchy/compat-links.json"
BEGIN, END = "# BEGIN daemonarchy compat links (installer-managed)", "# END daemonarchy compat links"
KINDS = ("port", "src", "base")


class MapError(ValueError):
    pass


def parse_map(text):
    """Rows of the taxonomy map as dicts (current, new, category, kind, origin). The header must name the columns we read."""
    lines = text.splitlines()
    if not lines:
        raise MapError("empty taxonomy map")
    head = lines[0].split("\t")
    need = ["current", "new", "kind", "origin"]
    if any(n not in head for n in need):
        raise MapError("taxonomy map: expected columns %s, found %s" % (", ".join(need), ", ".join(head)))
    idx = {n: head.index(n) for n in need}
    rows = []
    for ln in lines[1:]:
        f = ln.split("\t")
        if len(f) <= max(idx.values()):
            f += [""] * (max(idx.values()) + 1 - len(f))
        rows.append({n: f[i] for n, i in idx.items()})
    return rows


def _safe(rel):
    parts = rel.split("/")
    return bool(rel) and not rel.startswith("/") and all(p not in ("", ".", "..") for p in parts)


def compat_links(rows):
    """``(links, skipped)``: ``links`` is a sorted list of ``(link, target)`` absolute paths in the installed system; ``skipped`` says why
    rows made none (counts by reason)."""
    out, skipped, seen = {}, {}, {}

    def skip(why):
        skipped[why] = skipped.get(why, 0) + 1
    for r in rows:
        new, kind, origin = r["new"], r["kind"], r["origin"]
        if kind not in KINDS:
            skip("kind " + (kind or "none"))
            continue
        if not new or not origin:
            skip("no destination")
            continue
        if not _safe(new):
            skip("unsafe destination")
            continue
        if origin.startswith("src:"):
            old = origin[4:]
            link = "%s/%s" % (SOURCE_MOUNT, old)
        elif kind == "port":
            old = origin
            link = "%s/%s" % (PORTS_ROOT, old)
        else:
            skip("not a path origin")
            continue
        if not _safe(old):
            skip("unsafe origin")
            continue
        target = "%s/%s" % (SOURCE_MOUNT, new)
        if target == link:
            skip("already at the old path")
            continue
        if link in out:
            skip("duplicate" if out[link] == target else "conflict")
            continue
        out[link] = target
    links = sorted(out.items())
    kept = []
    prefixes = []
    for link, target in links:               # sorted: a parent comes before its children
        if any(link.startswith(p + "/") for p in prefixes):
            skip("below another link")
            continue
        prefixes.append(link)
        kept.append((link, target))
    return kept, skipped


def git_tracked(checkout):
    """The set of tracked paths and of every directory above one, relative to ``checkout``; None if there is no ``.git``."""
    if not os.path.exists(os.path.join(checkout, ".git")):
        return None
    r = subprocess.run(["git", "-C", checkout, "ls-files", "-z"], stdout=subprocess.PIPE, stderr=subprocess.PIPE)
    if r.returncode:
        raise MapError("git ls-files failed in %s: %s" % (checkout, r.stderr.decode(errors="replace").strip()))
    out = set()
    for f in r.stdout.decode(errors="surrogateescape").split("\0"):
        while f and f not in out:
            out.add(f)
            f = f.rpartition("/")[0]
    return out


def read_record(root):
    try:
        with open(root.rstrip("/") + "/" + RECORD, "r", encoding="utf-8") as f:
            return json.load(f)
    except (OSError, ValueError):
        return {}


def plan_links(root, links, tracked=None, previous=()):
    """Split ``links`` into ``(make, conflicts)``. ``conflicts`` is ``[(link, why)]``. ``previous`` are links this tool made before (they may be replaced).
    A link under /usr/src is checked against the checkout: an existing path, a tracked path, a tracked directory in its way."""
    make, conflicts, prev = [], [], set(previous)
    base = root.rstrip("/")
    for link, target in links:
        path = base + link
        if link.startswith(SOURCE_MOUNT + "/"):
            rel = link[len(SOURCE_MOUNT) + 1:]
            if tracked is not None and rel in tracked:
                conflicts.append((link, "tracked by git"))
                continue
            parent = rel.rpartition("/")[0]
            blocked = None
            while parent:                           # a file (tracked or not) where a directory is needed
                if (tracked is not None and parent in tracked and not os.path.isdir(base + SOURCE_MOUNT + "/" + parent)) or (
                        os.path.lexists(base + SOURCE_MOUNT + "/" + parent) and not os.path.isdir(base + SOURCE_MOUNT + "/" + parent)):
                    blocked = parent
                parent = parent.rpartition("/")[0]
            if blocked:
                conflicts.append((link, "%s is not a directory" % blocked))
                continue
        if os.path.lexists(path) and not (os.path.islink(path) and link in prev):
            conflicts.append((link, "exists"))
            continue
        make.append((link, target))
    return make, conflicts


def _glob_escape(path):
    """A path as a literal gitignore pattern."""
    out = "".join("\\" + c if c in "\\*?[" else c for c in path)
    return out.replace(" ", "\\ ") if out.endswith(" ") else out


def _write_exclude(checkout, rels):
    """Rewrite the installer-managed block of ``.git/info/exclude`` (not a tracked file); other lines are kept."""
    path = os.path.join(checkout, ".git", "info", "exclude")
    os.makedirs(os.path.dirname(path), exist_ok=True)
    try:
        with open(path, "r", encoding="utf-8") as f:
            lines = f.read().splitlines()
    except OSError:
        lines = []
    keep, skip = [], False
    for ln in lines:
        if ln == BEGIN:
            skip = True
        elif ln == END:
            skip = False
        elif not skip:
            keep.append(ln)
    if rels:
        keep += [BEGIN] + ["/" + _glob_escape(r) for r in sorted(rels)] + [END]
    with open(path + ".new", "w", encoding="utf-8") as f:
        f.write("\n".join(keep) + ("\n" if keep else ""))
    os.replace(path + ".new", path)


def _remove_previous(root, previous):
    base = root.rstrip("/")
    for link in previous:
        path = base + link
        if os.path.islink(path):                   # only what this tool made, and only if it still is a link
            os.unlink(path)
            parent = os.path.dirname(path)
            stop = base + SOURCE_MOUNT if link.startswith(SOURCE_MOUNT + "/") else base + PORTS_ROOT
            while parent.startswith(stop + "/"):
                try:
                    os.rmdir(parent)               # an empty directory we made for it; a directory with anything in it stays
                except OSError:
                    break
                parent = os.path.dirname(parent)


def regenerate(root, rows, dry_run=False, tracked=None):
    """Make the compatibility view from ``rows``. Returns a report dict ``{made, conflicts, skipped, exclude}``. With ``dry_run`` nothing is changed."""
    links, skipped = compat_links(rows)
    checkout = root.rstrip("/") + SOURCE_MOUNT
    if tracked is None:
        tracked = git_tracked(checkout)
    prev = read_record(root).get("links", [])
    make, conflicts = plan_links(root, links, tracked, prev)
    report = {"made": [l for l, _t in make], "conflicts": [{"link": l, "why": w} for l, w in conflicts], "skipped": skipped,
              "exclude": tracked is not None}
    if dry_run:
        return report
    _remove_previous(root, prev)
    make, conflicts = plan_links(root, links, tracked, ())          # again, now that the old links are gone
    report["made"], report["conflicts"] = [l for l, _t in make], [{"link": l, "why": w} for l, w in conflicts]
    for link, target in make:
        path = root.rstrip("/") + link
        os.makedirs(os.path.dirname(path), exist_ok=True)
        os.symlink(target, path)
    if tracked is not None:
        _write_exclude(checkout, [l[len(SOURCE_MOUNT) + 1:] for l, _t in make if l.startswith(SOURCE_MOUNT + "/")])
    rec = root.rstrip("/") + "/" + RECORD
    os.makedirs(os.path.dirname(rec), exist_ok=True)
    with open(rec + ".new", "w", encoding="utf-8") as f:
        json.dump({"format": "daemonarchy-compat-links/1", "links": [l for l, _t in make], "conflicts": report["conflicts"]}, f, indent=1, sort_keys=True)
    os.replace(rec + ".new", rec)
    return report


def source_steps(config, pool, altroot, source_info, add):
    """Add the steps that put the source tree into the mounted ``<pool>/monorepo``. ``add`` is the plan's step adder."""
    mount = altroot.rstrip("/") + SOURCE_MOUNT
    if config.source == "set":
        add("fetch-source", "Fetch the manifests of the source set %s and verify its signatures" % source_info.name[:40], "fetch", "fetch", kind="action",
            name="fetch-set", params={"set": source_info.digest, "sources": list(config.sources), "trusted_keys": list(config.trusted_keys),
                                      "allow_unsigned_dev": config.allow_unsigned_dev, "target": altroot})
        add("unpack-source", "Download and unpack the source set (%d paths)" % source_info.paths, "install", "packages", kind="action",
            name="unpack-set", params={"set": source_info.digest, "sources": list(config.sources), "target": altroot,
                                       "paths": source_info.paths})
        add("layout-source", "Lay the monorepo out in /usr/src", "install", "packages", kind="action",
            name="layout-files", params={"set": source_info.digest, "target": altroot})
    else:
        add("clone-source", "Clone the monorepo into /usr/src (NOT signature-checked: it is only as trusted as %s)" % config.source_git,
            "install", "packages", argv=["git", "clone", "--depth", "1", "--", config.source_git, mount])
    add("compat-links", "Generate the old /usr/ports and /usr/src path links from the taxonomy map (conflicts are skipped and reported)", "install", "packages", kind="action",
        name="compat-links", params={"target": altroot, "map": MAP_PATH})
