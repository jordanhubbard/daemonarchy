#!/usr/bin/env python3
"""Select a pinned amd64 live-media loader without changing the packed root."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import stat
import struct
import tempfile


def select(bundle, world, outer, boot_file):
    if boot_file != 'BOOTX64.EFI':
        raise ValueError('RAM EFI loader selection requires amd64 media')
    if bundle.is_symlink() or not bundle.is_dir():
        raise ValueError('RAM EFI loader bundle must be a regular directory')
    manifest = bundle / 'selection.json'
    if manifest.is_symlink() or not manifest.is_file() or manifest.stat().st_size > 16384:
        raise ValueError('Invalid RAM EFI loader selection')
    selection = json.loads(manifest.read_text())
    if (not isinstance(selection, dict)
            or selection.get('schema') != 'daemonarchy/ram-efi-loader@1'
            or selection.get('scope') != 'amd64-outer-live-media-only'
            or not isinstance(selection.get('source_revision'), str)
            or not re.fullmatch('[0-9a-f]{40}', selection['source_revision'])
            or type(selection.get('staging_mib')) is not int
            or not 64 <= selection['staging_mib'] < 4096):
        raise ValueError('Invalid RAM EFI loader scope, source or reservation')
    loader = bundle / 'loader.efi'
    if loader.is_symlink() or not loader.is_file() or not 0 < loader.stat().st_size <= 4 * 1024**2:
        raise ValueError('Invalid RAM EFI loader file')
    data = loader.read_bytes()
    identity = dict(bytes=len(data), sha256=hashlib.sha256(data).hexdigest())
    if selection.get('loader') != identity:
        raise ValueError('RAM EFI loader identity mismatch')
    offset = struct.unpack_from('<I', data, 60)[0] if len(data) >= 64 else len(data)
    if (data[:2] != b'MZ' or offset < 64 or offset + 26 > len(data)
            or data[offset:offset + 4] != b'PE\0\0'
            or struct.unpack_from('<H', data, offset + 4)[0] != 0x8664
            or struct.unpack_from('<H', data, offset + 24)[0] != 0x20b):
        raise ValueError('RAM EFI loader must be an amd64 PE32+ executable')
    if world.is_symlink() or not world.is_dir():
        raise ValueError('Expected a regular packed-root source directory')
    secure = world / 'usr/local/share/daemonarchy-installer/secureboot'
    if secure.exists() or secure.is_symlink():
        raise ValueError('RAM EFI loader selection cannot bypass a Secure Boot bundle')
    if (world / 'usr/local/share/daemonarchy-installer/test-loader').exists():
        raise ValueError('Select only one live-media loader override')
    if outer.is_symlink() or not outer.is_dir() or (outer / 'boot').is_symlink():
        raise ValueError('Expected regular outer boot directories')
    target = outer / 'boot/loader.efi'
    packed = outer / 'boot/mfsroot.uzip'
    if any(path.is_symlink() or not path.is_file() for path in (target, packed)):
        raise ValueError('Expected regular outer loader and packed root')
    if packed.stat().st_size >= selection['staging_mib'] * 1024**2:
        raise ValueError('Packed root alone exhausts the selected staging reservation')
    alias = outer / 'boot/loader_lua.efi'
    linked_alias = alias.exists() and not alias.is_symlink() and alias.samefile(target)
    # Replace the inode, retaining permissions and any cached/hardlinked input.
    descriptor, temporary = tempfile.mkstemp(prefix='.ram-efi-', dir=target.parent)
    try:
        with os.fdopen(descriptor, 'wb') as stream:
            stream.write(data)
            os.fchmod(stream.fileno(), stat.S_IMODE(target.stat().st_mode))
        os.replace(temporary, target)
        if linked_alias:
            alias.unlink()
            os.link(target, alias)
    finally:
        if os.path.exists(temporary):
            os.unlink(temporary)
    return dict(selection=selection, loader=identity,
                packed_root_bytes=packed.stat().st_size,
                native_boot_accepted=False, installed_payload_changed=False)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--bundle', type=Path, required=True)
    parser.add_argument('--world', type=Path, required=True)
    parser.add_argument('--outer', type=Path, required=True)
    parser.add_argument('--boot-file', required=True)
    args = parser.parse_args()
    print(json.dumps(select(args.bundle, args.world, args.outer, args.boot_file), indent=2))
