"""Lay the packages of an unpacked set out in the target's root file system.

A package in the store keeps its files at store modes (no setuid, no write bits). Its ``nix-support/install-manifest``
says where each file goes and with which real mode::

    f <store mode> <real mode> <dest>     copy <store path>/<dest> to <target>/<dest> and give it the real mode
    h <dest> <link target>                hard link (the target is another <dest> of this install)
    s <dest> <link target>                symbolic link
    d <mode> <dest>                       directory with this mode (an installer extension: an empty directory such as
                                          /var/empty or /tmp cannot be a file; ``nix-install`` does not know ``d``)

Same format and rules as ``nix-install`` (nix-installer.md): destinations are relative, without ``..`` and never below a
symbolic link; a file installed by two packages is refused; the closure and the files with their modes are recorded
under ``var/db/daemonarchy/nix-install`` for ``verify``. Every file is written to a temporary name and renamed.
"""
import os
import re
import shutil
import stat

MANIFEST = "nix-support/install-manifest"
RECORD_DIR = "var/db/daemonarchy/nix-install"
MODE = re.compile(r"^[0-7]{3,4}$")


class LayoutError(ValueError):
    pass


def parse_manifest(text, where="manifest"):
    entries = []
    for n, raw in enumerate(text.splitlines(), 1):
        line = raw.strip()
        if not line or line.startswith("#"):
            continue
        parts = line.split(None, 3)
        kind = parts[0]
        try:
            if kind == "f":
                _k, store_mode, real_mode, dest = parts
                if not (MODE.match(store_mode) and MODE.match(real_mode)):
                    raise ValueError("bad mode")
                entries.append(("f", dest, real_mode))
            elif kind == "d":
                if len(parts) != 3 or not MODE.match(parts[1]):
                    raise ValueError("needs a mode and a destination")
                entries.append(("d", parts[2], parts[1]))
            elif kind in ("h", "s"):
                if len(parts) != 3:
                    raise ValueError("needs a destination and a target")
                entries.append((kind, parts[1], parts[2]))
            else:
                raise ValueError("unknown entry %r" % kind)
        except ValueError as e:
            raise LayoutError("%s:%d: %s" % (where, n, e))
    return entries


def _check_dest(dest, where):
    if not dest or dest.startswith("/") or ".." in dest.split("/") or "\0" in dest or dest.endswith("/"):
        raise LayoutError("%s: destination %r must be relative, without .. and not a directory" % (where, dest))


def _no_symlink_parent(target, dest, where):
    cur = target
    for part in dest.split("/")[:-1]:
        cur = os.path.join(cur, part)
        if os.path.islink(cur):
            raise LayoutError("%s: %s passes through a symbolic link (%s)" % (where, dest, part))


def lay_out(store_dir, store_paths, target, allow_overwrite=False):
    """Install every package of ``store_paths`` (base names in ``store_dir``) into ``target``. Returns the records
    ``[(real mode, dest, store base name)]`` of the files placed."""
    owner, records, links = {}, [], []
    for base in sorted(store_paths):
        mpath = os.path.join(store_dir, base, MANIFEST)
        if not os.path.isfile(mpath):
            continue        # a library or data package that installs nothing outside the store
        with open(mpath, "r", encoding="utf-8") as f:
            entries = parse_manifest(f.read(), "%s/%s" % (base, MANIFEST))
        for kind, a, b in entries:
            where = "%s: %s" % (base, a)
            _check_dest(a, where)
            if kind == "d":
                _no_symlink_parent(target, a + "/x", where)
                os.makedirs(os.path.join(target, a), exist_ok=True)
                os.chmod(os.path.join(target, a), int(b, 8))
                continue
            if a in owner and not allow_overwrite:
                raise LayoutError("%s is installed by both %s and %s" % (a, owner[a], base))
            owner[a] = base
            if kind == "f":
                _no_symlink_parent(target, a, where)
                src, dst = os.path.join(store_dir, base, a), os.path.join(target, a)
                if not os.path.isfile(src) or os.path.islink(src):
                    raise LayoutError("%s: %s is not a regular file in the package" % (base, a))
                os.makedirs(os.path.dirname(dst), exist_ok=True)
                tmp = "%s.dist-%d" % (dst, os.getpid())
                try:
                    shutil.copyfile(src, tmp)
                    os.chmod(tmp, int(b, 8))
                    os.replace(tmp, dst)
                finally:
                    if os.path.lexists(tmp):
                        os.unlink(tmp)
                records.append((b, a, base))
            else:
                if kind == "h":
                    _check_dest(b, where)
                links.append((kind, a, b, base))
    for kind, a, b, base in links:
        _no_symlink_parent(target, a, "%s: %s" % (base, a))
        dst = os.path.join(target, a)
        os.makedirs(os.path.dirname(dst), exist_ok=True)
        if os.path.lexists(dst):
            os.unlink(dst)
        if kind == "s":
            os.symlink(b, dst)
        else:
            os.link(os.path.join(target, b), dst)
    return records


def write_records(target, set_digest, store_paths, records):
    d = os.path.join(target, RECORD_DIR)
    os.makedirs(d, exist_ok=True)
    with open(os.path.join(d, "closure"), "w") as f:
        f.write("# set %s\n" % set_digest)
        f.writelines("%s\n" % p for p in sorted(store_paths))
    with open(os.path.join(d, "files"), "w") as f:
        f.writelines("%s %s %s\n" % rec for rec in sorted(records, key=lambda r: r[1]))


def verify_records(target, store_dir):
    """Problems found: files missing or at the wrong mode, store paths missing. Empty list: the install is whole."""
    d = os.path.join(target, RECORD_DIR)
    problems = []
    try:
        with open(os.path.join(d, "closure")) as f:
            closure = [l.strip() for l in f if l.strip() and not l.startswith("#")]
        with open(os.path.join(d, "files")) as f:
            files = [l.split() for l in f if l.strip()]
    except OSError as e:
        return ["install records missing: %s" % e]
    for base in closure:
        if not os.path.isdir(os.path.join(store_dir, base)):
            problems.append("store path missing: %s" % base)
    for mode, dest, base in files:
        p = os.path.join(target, dest)
        try:
            st = os.lstat(p)
        except OSError:
            problems.append("file missing: %s (from %s)" % (dest, base))
            continue
        if stat.S_IMODE(st.st_mode) != int(mode, 8):
            problems.append("mode of %s is %o, expected %s" % (dest, stat.S_IMODE(st.st_mode), mode))
    return problems
