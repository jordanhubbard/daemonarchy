#!/usr/bin/env python3
"""nixport.py ROOT PLIST TAR INSTALL.LIST NEEDS PROVIDES PLIST-COPY: stage the package contents of one port for Nix.

  ROOT   the tree of port_install (usr/local/...)        PLIST  its sorted file list, relative to the prefix
  TAR    the files as one tar: sorted, owner 0, time 0     INSTALL.LIST  f <store mode> <real mode> <path> | s <path> <target>
  NEEDS  DT_NEEDED sonames of every ELF file               PROVIDES      DT_SONAME of every shared object
  PLIST-COPY  the plist, kept in the package (nix-support/plist)

The Nix store holds neither setuid nor group/other-writable files: the store mode is the real mode & 0755 (0555 for programs,
0444 for data). Bazel shows every output as 0555, so the mode is rebuilt from the content: an ELF file or a script (#!) is 0555,
anything else 0444. One process per port (a port can have tens of thousands of files); the ELF dynamic section is read here,
so no readelf is run.
"""
import io
import os
import shutil
import struct
import sys
import tarfile

root, plist, tar_out, lst, needs_out, prov_out, plist_out = sys.argv[1:8]
PREFIX = 'usr/local'
shutil.copyfile(plist, plist_out)
RR = os.path.realpath(root)


def resolve(p):
    """Bazel shows the files of a tree artifact as symlinks into the real tree, and port_install copied the stage that way:
    those absolute links are the files; a link that points anywhere else is the port's own symlink."""
    while os.path.islink(p):
        t = os.readlink(p)
        if t.startswith(RR + '/') or '/bazel-out/' in t:
            p = t
        else:
            break
    return p


def dynamic(data):
    """(needed, soname) of an ELF file image, or None when it is not ELF."""
    if data[:4] != b'\x7fELF' or len(data) < 64:
        return None
    cls, enc = data[4], data[5]
    e = '<' if enc == 1 else '>'
    try:
        if cls == 2:
            phoff, = struct.unpack_from(e + 'Q', data, 32)
            phentsize, phnum = struct.unpack_from(e + 'HH', data, 54)
        else:
            phoff, = struct.unpack_from(e + 'I', data, 28)
            phentsize, phnum = struct.unpack_from(e + 'HH', data, 42)
        loads, dyn = [], None
        for i in range(phnum):
            o = phoff + i * phentsize
            if cls == 2:
                ptype, _fl, off, vaddr, _pa, filesz, _ms, _al = struct.unpack_from(e + 'IIQQQQQQ', data, o)
            else:
                ptype, off, vaddr, _pa, filesz, _ms, _fl, _al = struct.unpack_from(e + 'IIIIIIII', data, o)
            if ptype == 1:
                loads.append((vaddr, off, filesz))
            elif ptype == 2:
                dyn = (off, filesz)
        if dyn is None:
            return [], None
        ents, step = [], (16 if cls == 2 else 8)
        for o in range(dyn[0], dyn[0] + dyn[1], step):
            tag, val = struct.unpack_from(e + ('qQ' if cls == 2 else 'iI'), data, o)
            if tag == 0:
                break
            ents.append((tag, val))
        strtab = next((v for t, v in ents if t == 5), None)
        if strtab is None:
            return [], None
        so = next((off + strtab - va for va, off, sz in loads if va <= strtab < va + max(sz, 1)), None)
        if so is None:
            return [], None

        def s(v):
            a = so + v
            return data[a:data.index(b'\0', a)].decode('latin-1')
        return [s(v) for t, v in ents if t == 1], next((s(v) for t, v in ents if t == 14), None)
    except (struct.error, ValueError):
        return [], None


needs, prov, rows, files = set(), set(), [], []
for rel in [l.rstrip('\n') for l in open(plist) if l.strip()]:
    dest = PREFIX + '/' + rel
    src = resolve(os.path.join(root, dest))
    if os.path.islink(src):
        rows.append('s %s %s' % (dest, os.readlink(src)))
        continue
    if not os.path.isfile(src):
        sys.exit('nixport: %s is in the plist but not in the package tree' % dest)
    with open(src, 'rb') as f:
        data = f.read()
    mode = 0o444
    d = dynamic(data)
    if d is not None:
        mode = 0o555
        needs.update(d[0])
        if d[1]:
            prov.add(d[1])
    elif data[:2] == b'#!':
        mode = 0o555
    rows.append('f 0%o 0%o %s' % (mode, mode, dest))
    files.append((dest, mode, data))
open(lst, 'w').write(''.join(r + '\n' for r in rows))
open(needs_out, 'w').write(''.join(n + '\n' for n in sorted(needs)))
open(prov_out, 'w').write(''.join(n + '\n' for n in sorted(prov)))
with tarfile.open(tar_out, 'w', format=tarfile.PAX_FORMAT) as t:
    for dest, mode, data in sorted(files):
        ti = tarfile.TarInfo(dest)
        ti.size, ti.mode, ti.mtime, ti.uid, ti.gid, ti.uname, ti.gname = len(data), mode, 0, 0, 0, '', ''
        t.addfile(ti, io.BytesIO(data))
