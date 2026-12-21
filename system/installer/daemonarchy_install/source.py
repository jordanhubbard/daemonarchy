"""The monorepo source tree in ``/usr/src`` and the compatibility view of the old ``/usr/src`` and ``/usr/ports`` paths.

Daemonarchy 1.7 has one source tree, the monorepo, on its own ZFS dataset (``<pool>/monorepo``, mounted at ``/usr/src``), shared by every
boot environment. The old separate ports tree is retired: new installs have no ``/usr/ports`` dataset. Content comes from a signed DIST-001 set
(the default: from the medium or the sources) or, as a network option, from a git clone. A clone is not signature-checked and the plan says so.

The compatibility view is **generated from the taxonomy map** (``build/fetch/taxonomy-map.tsv`` inside the installed tree), never from a layout
written into the installer:

* ``/usr/ports/<category>/<name>`` -> ``/usr/src/<new>``      for every ``port`` row;
* ``/usr/compat/src/<old path>``    -> ``/usr/src/<new>``      for every row whose origin is ``src:<old path>``.

The links live in the boot environment's file system, not in the monorepo dataset, so ``git status`` in ``/usr/src`` stays clean and nothing is
written into the source tree. (The operator's example, ``/usr/src/bin/ls``, would put generated files inside the dataset; the view is at
``/usr/compat/src`` instead.) A link below another link of the view (``sys/compat/linux`` under ``sys``) is not made: it would resolve into the
tree and could be written through. Rows with no destination (``pruned``, ``port-pending``) get no link.
"""
import os

from .layout import ALTROOT, SOURCE_DATASET, SOURCE_MOUNT

MAP_PATH = "build/fetch/taxonomy-map.tsv"
PORTS_ROOT, COMPAT_SRC_ROOT = "/usr/ports", "/usr/compat/src"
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
            link = "%s/%s" % (COMPAT_SRC_ROOT, old)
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


def apply_links(root, links):
    """Create the links under ``root`` (the target root). Existing links are replaced; a real file or directory is never touched."""
    made = 0
    for link, target in links:
        path = root.rstrip("/") + link
        os.makedirs(os.path.dirname(path), exist_ok=True)
        if os.path.islink(path):
            os.unlink(path)
        elif os.path.lexists(path):
            raise MapError("%s exists and is not a link; not replaced" % link)
        os.symlink(target, path)
        made += 1
    return made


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
    add("compat-links", "Generate the old /usr/ports and /usr/src path view from the taxonomy map", "install", "packages", kind="action",
        name="compat-links", params={"target": altroot, "map": MAP_PATH})
