#!/usr/bin/env python3
"""Make tiny synthetic UFS2 fixtures on FreeBSD; these are not bootable images."""
import argparse
import hashlib
import io
import json
from pathlib import Path
import platform
import struct
import subprocess
import tarfile

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--work', type=Path, required=True)
parser.add_argument('--output', type=Path, required=True)
parser.add_argument('--arch', choices=('amd64', 'aarch64'), default='aarch64')
args = parser.parse_args()
assert platform.system() == 'FreeBSD'
args.work.mkdir(mode=0o700)
args.output.mkdir(mode=0o700)
root = args.work / 'root'
elf_machine, pe_machine = {'aarch64': (183, 0xaa64), 'amd64': (62, 0x8664)}[args.arch]


def write(path, data):
    selected = root / path
    selected.parent.mkdir(parents=True, exist_ok=True)
    selected.write_bytes(data)


kernel = bytearray(96)
kernel[:6] = b'\x7fELF\x02\x01'
struct.pack_into('<H', kernel, 18, elf_machine)
kernel += b'FreeBSD 16.0-CURRENT #0 synthetic test fixture\0'
loader = bytearray(256)
loader[:2] = b'MZ'
struct.pack_into('<I', loader, 60, 128)
loader[128:132] = b'PE\0\0'
struct.pack_into('<H', loader, 132, pe_machine)
struct.pack_into('<H', loader, 152, 0x20b)
write('boot/kernel/kernel', kernel)
module = bytearray(64)
module[:6] = b'\x7fELF\x02\x01'
struct.pack_into('<HH', module, 16, 1, elf_machine)
write('boot/kernel/geom_uzip.ko', module)
write('boot/loader.efi', loader)
write('boot/lua/loader.lua', b'-- Synthetic parser fixture, not a loader\n')
write('usr/local/libexec/daemonarchy-installer/install', b'#!/bin/sh\nexit 1 # Synthetic fixture, never install\n')
write('usr/local/share/daemonarchy-installer/ABI', ('FreeBSD:16:' + args.arch + '\n').encode())
archives = {}
for name, members in [('base.txz', [('bin/sh', b'synthetic shell, not executable\n')]),
                      ('kernel.txz', [('boot/kernel/kernel', kernel), ('boot/kernel/geom_uzip.ko', module)])]:
    content = io.BytesIO()
    with tarfile.open(fileobj=content, mode='w:xz') as archive:
        for member, data in members:
            info = tarfile.TarInfo(member)
            info.size = len(data)
            archive.addfile(info, io.BytesIO(data))
    archives[name] = content.getvalue()
    write('usr/freebsd-dist/' + name, archives[name])
write('usr/freebsd-dist/MANIFEST', ''.join(
    name + '\t' + hashlib.sha256(data).hexdigest() + '\t1\tfixture\n'
    for name, data in archives.items()).encode())
outer = {name: dict(bytes=len(data), sha256=hashlib.sha256(data).hexdigest())
         for name, data in [('boot/kernel/kernel', kernel), ('boot/loader.efi', loader)]}
(args.output / 'outer.json').write_text(json.dumps(outer, indent=2) + '\n')
for label in ('complete', 'missing-installer'):
    if label == 'missing-installer':
        (root / 'usr/local/libexec/daemonarchy-installer/install').unlink()
    image = args.work / (label + '.ufs')
    subprocess.run(['makefs', '-t', 'ffs', '-B', 'little', '-o', 'version=2', '-T', '0',
                    '-s', '16m', str(image), str(root)], check=True)
    subprocess.run(['mkuzip', '-o', str(args.output / (label + '.uzip')), str(image)], check=True)

# Additional mastering fixtures preserve the two original fixtures above.
write('usr/local/libexec/daemonarchy-installer/install', b'#!/bin/sh\nexit 1 # Synthetic fixture, never install\n')
write('usr/local/share/daemonarchy-installer/version', b'1.6.0\n')
python = bytearray(64)
python[:6] = b'\x7fELF\x02\x01'
struct.pack_into('<HH', python, 16, 2, elf_machine)
shared = bytearray(python)
struct.pack_into('<H', shared, 16, 3)
write('usr/local/bin/python3.12', python)
write('usr/local/lib/python3.12/site-packages/_sqlite3.cpython-312.so', shared)
write('usr/local/lib/libsqlite3.so.3.fixture', shared)
(root / 'usr/local/lib/libsqlite3.so.0').symlink_to('libsqlite3.so.3.fixture')
write('usr/local/lib/python3.12/sqlite3/__init__.py', b'# Synthetic parser fixture; not usable Python\n')
link = root / 'usr/local/lib/python3.12/lib-dynload/_sqlite3.cpython-312.so'
link.parent.mkdir(parents=True, exist_ok=True)
for label in ('master-complete', 'master-missing-sqlite', 'master-escaping-sqlite', 'master-sqlite-loop', 'master-preview-complete'):
    if label == 'master-preview-complete':
        write('usr/local/share/daemonarchy-installer/version', b'1.6.0 (RC1)\n')
    if link.is_symlink(): link.unlink()
    write('usr/local/lib/python3.12/site-packages/_sqlite3.cpython-312.so', shared)
    if label == 'master-missing-sqlite':
        (root / 'usr/local/lib/python3.12/site-packages/_sqlite3.cpython-312.so').unlink()
    elif label == 'master-escaping-sqlite':
        link.symlink_to('../../../../../../../../outside-image')
    elif label == 'master-sqlite-loop':
        link.symlink_to('_sqlite3.cpython-312.so')
    else:
        link.symlink_to('../site-packages/_sqlite3.cpython-312.so')
    image = args.work / (label + '.ufs')
    subprocess.run(['makefs', '-t', 'ffs', '-B', 'little', '-o', 'version=2', '-T', '0',
                    '-s', '16m', str(image), str(root)], check=True)
    subprocess.run(['mkuzip', '-j', '1', '-o', str(args.output / (label + '.uzip')), str(image)], check=True)
