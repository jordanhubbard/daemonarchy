#!/usr/bin/env python3
"""Stage any Daemonarchy PkgOutputInfo into a deterministic Nix package input bundle (MONO-001).

Replaces both daemonarchy-src/nix/install.bzl's shell stager and daemonarchy-ports/nix/nixport.py
with one deterministic, pure-Python implementation that runs identically on FreeBSD, Linux and macOS.
"""

from __future__ import annotations

import argparse
import gzip
import json
import os
import re
from pathlib import Path
import shutil
import stat
import struct
import sys
import tarfile

ELF_MAGIC = b"\x7fELF"
ELFCLASS64 = 2
ELFDATA2LSB = 1
ELFDATA2MSB = 2
PT_LOAD = 1
PT_DYNAMIC = 2
DT_NULL = 0
DT_NEEDED = 1
DT_STRTAB = 5
DT_STRSZ = 10
DT_SONAME = 14
DT_RPATH = 15
DT_RUNPATH = 29

FORBIDDEN_RUNPATH_MARKERS = ("bazel-out", "execroot", "/tmp/", "/var/tmp/")


def store_mode(real_mode_octal: str) -> str:
    """Canonical Nix store mode: strip setuid/setgid/sticky and all write bits (0555 or 0444)."""
    mode = int(real_mode_octal, 8)
    cleaned = 0o555 if (mode & 0o111) else 0o444
    return f"{cleaned:04o}"


def validate_rel_dest(dest: str) -> str:
    """Ensure a destination path is relative and cannot escape the root."""
    if not dest or dest.startswith("/"):
        raise ValueError(f"destination must be relative, got {dest!r}")
    parts = Path(dest).parts
    if any(p in ("", ".", "..") for p in parts):
        raise ValueError(f"unsafe destination path {dest!r}")
    return "/".join(parts)


def parse_elf64_dynamic(path: Path) -> tuple[list[str], list[str], list[str]]:
    """Return (needed_sonames, provided_sonames, runpaths) for an ELF64 binary or shared object.

    Non-ELF files return ([], [], []).
    """
    data = path.read_bytes()
    if len(data) < 64 or data[:4] != ELF_MAGIC:
        return [], [], []
    ei_class = data[4]
    ei_data = data[5]
    if ei_class != ELFCLASS64:
        return [], [], []
    endian = "<" if ei_data == ELFDATA2LSB else ">" if ei_data == ELFDATA2MSB else None
    if endian is None:
        return [], [], []

    _, _, _, _, e_phoff, _, _, _, e_phentsize, e_phnum = struct.unpack_from(
        endian + "HHIQQQIHHH", data, 16
    )
    if e_phoff == 0 or e_phnum == 0 or e_phentsize < 56:
        return [], [], []

    loads: list[tuple[int, int, int]] = []  # (vaddr, offset, filesz)
    dyn_off = None
    dyn_sz = 0
    for idx in range(e_phnum):
        off = e_phoff + idx * e_phentsize
        if off + 56 > len(data):
            break
        p_type, _p_flags, p_offset, p_vaddr, _p_paddr, p_filesz, _p_memsz, _p_align = struct.unpack_from(
            endian + "IIQQQQQQ", data, off
        )
        if p_type == PT_LOAD and p_filesz > 0:
            loads.append((p_vaddr, p_offset, p_filesz))
        elif p_type == PT_DYNAMIC and p_filesz > 0:
            dyn_off = p_offset
            dyn_sz = p_filesz

    if dyn_off is None:
        return [], [], []

    needed_idx: list[int] = []
    soname_idx: list[int] = []
    runpath_idx: list[int] = []
    strtab_vaddr = None
    strtab_size = None

    pos = dyn_off
    end = min(len(data), dyn_off + dyn_sz)
    while pos + 16 <= end:
        d_tag, d_val = struct.unpack_from(endian + "qQ", data, pos)
        pos += 16
        if d_tag == DT_NULL:
            break
        if d_tag == DT_NEEDED:
            needed_idx.append(d_val)
        elif d_tag == DT_SONAME:
            soname_idx.append(d_val)
        elif d_tag in (DT_RPATH, DT_RUNPATH):
            runpath_idx.append(d_val)
        elif d_tag == DT_STRTAB:
            strtab_vaddr = d_val
        elif d_tag == DT_STRSZ:
            strtab_size = d_val

    if strtab_vaddr is None:
        return [], [], []

    strtab_off = None
    for vaddr, foff, fsz in loads:
        if vaddr <= strtab_vaddr < vaddr + fsz:
            strtab_off = foff + (strtab_vaddr - vaddr)
            break
    if strtab_off is None:
        if strtab_vaddr < len(data):
            strtab_off = strtab_vaddr
        else:
            return [], [], []

    strtab_end = len(data) if strtab_size is None else min(len(data), strtab_off + strtab_size)
    strtab = data[strtab_off:strtab_end]

    def read_cstr(offset: int) -> str:
        if offset < 0 or offset >= len(strtab):
            return ""
        nul = strtab.find(b"\x00", offset)
        raw = strtab[offset:] if nul == -1 else strtab[offset:nul]
        return raw.decode("utf-8", errors="surrogateescape")

    needed = [s for s in (read_cstr(i) for i in needed_idx) if s]
    sonames = [s for s in (read_cstr(i) for i in soname_idx) if s]
    runpaths: list[str] = []
    for idx in runpath_idx:
        val = read_cstr(idx)
        if val:
            runpaths.extend([p for p in val.split(":") if p])
    return needed, sonames, runpaths


def check_runpaths(dest: str, runpaths: list[str]) -> None:
    for rp in runpaths:
        for marker in FORBIDDEN_RUNPATH_MARKERS:
            if marker in rp:
                raise ValueError(f"{dest}: forbidden build-tree RUNPATH/RPATH {rp!r}")


def write_deterministic_tar(tree_dir: Path, tar_path: Path) -> None:
    entries: list[Path] = []
    for root, dirs, files in os.walk(tree_dir):
        dirs.sort()
        files.sort()
        for name in files:
            entries.append(Path(root) / name)
        for name in dirs:
            p = Path(root) / name
            if p.is_symlink():
                entries.append(p)
    entries.sort(key=lambda p: p.relative_to(tree_dir).as_posix())

    with tarfile.open(tar_path, "w", format=tarfile.PAX_FORMAT) as tf:
        for entry in entries:
            rel = entry.relative_to(tree_dir).as_posix()
            st = os.lstat(entry)
            ti = tarfile.TarInfo(name=rel)
            ti.uid = 0
            ti.gid = 0
            ti.uname = ""
            ti.gname = ""
            ti.mtime = 0
            if stat.S_ISLNK(st.st_mode):
                ti.type = tarfile.SYMTYPE
                ti.linkname = os.readlink(entry)
                ti.mode = 0o777
                ti.size = 0
                tf.addfile(ti)
            else:
                ti.type = tarfile.REGTYPE
                ti.mode = stat.S_IMODE(st.st_mode)
                ti.size = st.st_size
                with entry.open("rb") as fh:
                    tf.addfile(ti, fh)


def stage_from_spec(
    spec_path: Path,
    tree_dir: Path,
    seen: dict[str, str],
    rows: list[str],
    needs: set[str],
    provides: set[str],
) -> None:
    for raw in spec_path.read_text(encoding="utf-8").splitlines():
        if not raw.strip():
            continue
        kind, src, dest, real_mode = raw.split("\t")
        dest = validate_rel_dest(dest)
        if dest in seen:
            raise ValueError(f"duplicate destination {dest!r}")
        seen[dest] = "f"
        sm = store_mode(real_mode)
        out_file = tree_dir / dest
        out_file.parent.mkdir(parents=True, exist_ok=True)
        if kind == "gz":
            raw_bytes = Path(src).read_bytes()
            with out_file.open("wb") as fh:
                with gzip.GzipFile(filename="", mode="wb", fileobj=fh, mtime=0) as gz:
                    gz.write(raw_bytes)
        elif kind == "cp":
            shutil.copyfile(src, out_file)
        else:
            raise ValueError(f"unknown stage kind {kind!r}")
        os.chmod(out_file, int(sm, 8))

        n, p, rps = parse_elf64_dynamic(out_file)
        check_runpaths(dest, rps)
        needs.update(n)
        provides.update(p)
        if ".so." in out_file.name and not p and n is not None:
            # Shared object without explicit DT_SONAME falls back to its filename.
            if out_file.read_bytes()[:4] == ELF_MAGIC:
                provides.add(out_file.name)
        rows.append(f"f {sm} {int(real_mode, 8):04o} {dest}")


def stage_from_root(
    root_dir: Path,
    tree_dir: Path,
    seen: dict[str, str],
    rows: list[str],
    needs: set[str],
    provides: set[str],
) -> None:
    items: list[Path] = []
    for cur, dirs, files in os.walk(root_dir):
        dirs.sort()
        files.sort()
        for name in files:
            items.append(Path(cur) / name)
        for name in dirs:
            p = Path(cur) / name
            if p.is_symlink():
                items.append(p)
    items.sort(key=lambda p: p.relative_to(root_dir).as_posix())

    for src in items:
        dest = validate_rel_dest(src.relative_to(root_dir).as_posix())
        if dest in seen:
            raise ValueError(f"duplicate destination {dest!r}")
        out_path = tree_dir / dest
        out_path.parent.mkdir(parents=True, exist_ok=True)
        if src.is_symlink() and os.path.isabs(os.readlink(src)):
            # A sandboxed action sees each file of a tree artifact as an absolute symlink to the same path in the
            # output tree: a file, not a package symlink (a package's own symlinks are relative or name target paths).
            real = os.path.realpath(src)
            if os.path.isfile(real) and real.endswith("/" + dest):
                src = Path(real)
        if src.is_symlink():
            target = os.readlink(src)
            seen[dest] = "s"
            rows.append(f"s {dest} {target}")
            continue
        st = os.lstat(src)
        real_mode = f"{stat.S_IMODE(st.st_mode):04o}"
        sm = store_mode(real_mode)
        shutil.copyfile(src, out_path)
        os.chmod(out_path, int(sm, 8))
        seen[dest] = "f"
        n, p, rps = parse_elf64_dynamic(out_path)
        check_runpaths(dest, rps)
        needs.update(n)
        provides.update(p)
        if ".so." in out_path.name and not p:
            if out_path.read_bytes()[:4] == ELF_MAGIC:
                provides.add(out_path.name)
        rows.append(f"f {sm} {real_mode} {dest}")


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--pname", required=True)
    ap.add_argument("--version", required=True)
    ap.add_argument("--origin", required=True)
    ap.add_argument("--owner", required=True)
    ap.add_argument("--stratum", default="system")
    ap.add_argument("--spec", default="")
    ap.add_argument("--root", default="")
    ap.add_argument("--links", default="")
    ap.add_argument("--symlinks", default="")
    ap.add_argument("--modes", default="")
    ap.add_argument("--rdeps", default="")
    ap.add_argument("--compiled-deps", default="")
    ap.add_argument("--aliases", default="")
    ap.add_argument("--license-perms", default="")
    ap.add_argument("--kbi-requires", action="append", default=[])
    ap.add_argument("--kbi-provides", action="append", default=[])
    ap.add_argument("--out-tree", required=True)
    ap.add_argument("--out-tar", required=True)
    ap.add_argument("--out-manifest", required=True)
    ap.add_argument("--out-needs", required=True)
    ap.add_argument("--out-provides", required=True)
    ap.add_argument("--out-rdeps", required=True)
    ap.add_argument("--out-meta", required=True)
    args = ap.parse_args()

    tree_dir = Path(args.out_tree)
    if tree_dir.exists():
        shutil.rmtree(tree_dir)
    tree_dir.mkdir(parents=True, exist_ok=True)

    seen: dict[str, str] = {}
    rows: list[str] = []
    needs: set[str] = set()
    provides: set[str] = set()

    if args.spec:
        stage_from_spec(Path(args.spec), tree_dir, seen, rows, needs, provides)
    if args.root:
        stage_from_root(Path(args.root), tree_dir, seen, rows, needs, provides)

    for pair in [x for x in args.links.splitlines() if x.strip()]:
        dst, tgt = pair.split(":", 1)
        dst = validate_rel_dest(dst)
        tgt = validate_rel_dest(tgt)
        if tgt not in seen:
            raise ValueError(f"hard link {dst!r} target {tgt!r} is not installed")
        if dst in seen:
            raise ValueError(f"hard link destination {dst!r} already exists")
        seen[dst] = "h"
        rows.append(f"h {dst} {tgt}")

    for pair in [x for x in args.symlinks.splitlines() if x.strip()]:
        dst, tgt = pair.split(":", 1)
        dst = validate_rel_dest(dst)
        if dst in seen:
            rows = [r for r in rows if not r.startswith(f"s {dst} ")]
        seen[dst] = "s"
        rows.append(f"s {dst} {tgt}")

    for entry in [x for x in args.modes.splitlines() if x.strip()]:
        parts = entry.split(":")
        if len(parts) not in (2, 4):
            raise ValueError(f"invalid mode entry {entry!r}; expected 'dest:mode[:owner:group]'")
        dst = validate_rel_dest(parts[0])
        if seen.get(dst) != "f":
            raise ValueError(f"mode entry {entry!r}: {dst!r} is not an installed file")
        if parts[1]:
            if not re.fullmatch(r"[0-7]{3,4}", parts[1]):
                raise ValueError(f"mode entry {entry!r}: bad mode")
            for i, r in enumerate(rows):
                f = r.split(" ", 3)
                if f[0] == "f" and f[3] == dst:
                    rows[i] = f"f {store_mode(parts[1])} {int(parts[1], 8):04o} {dst}"
        if len(parts) == 4:
            if not all(re.fullmatch(r"[A-Za-z0-9_][A-Za-z0-9_.-]*", x) for x in parts[2:]):
                raise ValueError(f"mode entry {entry!r}: bad owner or group")
            rows.append(f"o {parts[2]} {parts[3]} {dst}")

    def read_kbi(items: list[str]) -> list[str]:
        out = []
        for entry in items:
            kind, digest_file = entry.split("=", 1)
            digest = Path(digest_file).read_text(encoding="utf-8").strip()
            if not digest:
                raise ValueError(f"empty KBI digest in {digest_file}")
            out.append(f"{kind}:{digest}")
        return sorted(set(out))

    kbi_req = read_kbi(args.kbi_requires)
    kbi_prov = read_kbi(args.kbi_provides)
    rdeps = sorted({x.strip() for x in args.rdeps.splitlines() if x.strip()})
    aliases = sorted({x.strip() for x in args.aliases.splitlines() if x.strip()})
    license_perms = sorted({x.strip() for x in args.license_perms.splitlines() if x.strip()})
    compiled_deps = sorted({x.strip() for x in args.compiled_deps.splitlines() if x.strip()})
    for entry in compiled_deps:
        if ":" not in entry or "@" not in entry.split(":", 1)[1]:
            raise ValueError(
                f"invalid compiled_dep {entry!r}; expected '<ecosystem>:<name>@<version>[:<license>[:<sha256>]]'"
            )

    write_deterministic_tar(tree_dir, Path(args.out_tar))
    Path(args.out_manifest).write_text("\n".join(rows) + ("\n" if rows else ""), encoding="utf-8")
    Path(args.out_needs).write_text("\n".join(sorted(needs)) + ("\n" if needs else ""), encoding="utf-8")
    Path(args.out_provides).write_text(
        "\n".join(sorted(provides)) + ("\n" if provides else ""), encoding="utf-8"
    )
    Path(args.out_rdeps).write_text("\n".join(rdeps) + ("\n" if rdeps else ""), encoding="utf-8")

    meta = {
        "pname": args.pname,
        "version": args.version,
        "origin": args.origin,
        "owner": args.owner,
        "stratum": args.stratum,
        "aliases": aliases,
        "license_perms": license_perms,
        "rdeps": rdeps,
        "compiled_deps": compiled_deps,
        "needs": sorted(needs),
        "provides": sorted(provides),
        "kbi_requires": kbi_req,
        "kbi_provides": kbi_prov,
    }
    Path(args.out_meta).write_text(json.dumps(meta, indent=2, sort_keys=True) + "\n", encoding="utf-8")
    return 0


if __name__ == "__main__":
    sys.exit(main())
