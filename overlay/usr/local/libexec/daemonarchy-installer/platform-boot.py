#!/usr/local/bin/python3.12
# SPDX-License-Identifier: BSD-2-Clause
"""Stage and install a bounded, explicit Raspberry Pi UEFI first-stage firmware payload.

Ported from main (7c85ae7b, 33ca3d85, 3952b902) for 1.6.1. The input is the
SHA-256-pinned upstream release ZIP, not a prepared ESP image, so the build
needs no mtools and no FAT image carrying another build's EFI loader. The
image ESP and the installed target ESP both receive the image's own loader.

One board per image. pi4: the pftf RPi4 UEFI release (Pi 4, Pi 400, CM4).
pi5: the worproject rpi5-uefi release (Pi 5 Model B), on its own image. The
two cannot share an ESP: both firmwares write their UEFI variables back into
the file named RPI_EFI.FD on the boot volume (edk2-platforms
Platform/RaspberryPi/Drivers/VarBlockServiceDxe/VarBlockService.c), so each
keeps its upstream name on its own medium.
"""
import argparse
import hashlib
import io
import json
import os
from pathlib import Path, PurePosixPath
import re
import shutil
import stat
import sys
import tempfile
import zipfile

SCHEMA = 'daemonarchy/platform-boot-payload@2'
ABI = 'FreeBSD:16:aarch64'
RELATIVE = 'usr/local/share/daemonarchy-installer/platform-boot'
LIBEXEC = 'usr/local/libexec/daemonarchy-installer'
MAX_BYTES = 32 * 1024 * 1024
# Each board: its payload platform name, the files and config.txt directives the
# pinned upstream ZIP holds, the directives that select its UEFI, and the SMBIOS
# Type 1 product names its UEFI reports (edk2-platforms
# Platform/RaspberryPi/Library/BoardRevisionHelperLib/BoardRevisionHelperLib.c).
BOARDS = {
    'pi4': dict(
        platform='pi4-uefi', name='Pi 4',
        required=frozenset({'RPI_EFI.fd', 'config.txt', 'start4.elf', 'fixup4.dat',
                            'bcm2711-rpi-4-b.dtb'}),
        optional=frozenset({'Readme.md', 'bcm2711-rpi-400.dtb', 'bcm2711-rpi-cm4.dtb'}),
        directories=('firmware', 'overlays'),
        directives=frozenset({'arm_64bit', 'arm_boost', 'enable_uart', 'uart_2ndstage',
                              'enable_gic', 'armstub', 'disable_commandline_tags',
                              'disable_overscan', 'device_tree_address', 'device_tree_end',
                              'dtoverlay'}),
        selects=(('arm_64bit', '1'), ('enable_gic', '1'), ('armstub', 'RPI_EFI.fd')),
        products=('Raspberry Pi 4 Model B', 'Raspberry Pi 400', 'Raspberry Pi Compute Module 4')),
    # rpi5-uefi v0.3: exactly config.txt, bcm2712-rpi-5-b.dtb and RPI_EFI.fd.
    'pi5': dict(
        platform='pi5-uefi', name='Pi 5',
        required=frozenset({'RPI_EFI.fd', 'config.txt', 'bcm2712-rpi-5-b.dtb'}),
        optional=frozenset(),
        directories=(),
        directives=frozenset({'armstub', 'device_tree_address', 'device_tree_end',
                              'framebuffer_depth', 'disable_overscan',
                              'usb_max_current_enable', 'force_turbo'}),
        selects=(('armstub', 'RPI_EFI.fd'),),
        # Upstream forces the maximum CPU clock. Booting from USB already draws
        # enough power that a Pi 5 warns about its supply, so leave the clock to
        # the firmware's normal scaling.
        overrides=(('force_turbo', '0'),),
        products=('Raspberry Pi 5 Model B',)),
}
PLATFORMS = {spec['platform']: board for board, spec in BOARDS.items()}
# The Pi 4 names, kept for callers of the first version.
REQUIRED = BOARDS['pi4']['required']
ROOT_FILES = REQUIRED | BOARDS['pi4']['optional']


def board_spec(board):
    if board not in BOARDS:
        raise ValueError('unsupported Raspberry Pi board: ' + str(board))
    return BOARDS[board]


def product_board(product):
    """The board whose firmware an SMBIOS product needs, or None."""
    for board, spec in BOARDS.items():
        if product in spec['products']:
            return board
    return None


def digest(data):
    return hashlib.sha256(data).hexdigest()


def arm_loader(data):
    if len(data) < 64 or data[:2] != b'MZ':
        raise ValueError('AArch64 PE EFI loader required')
    offset = int.from_bytes(data[60:64], 'little')
    if (not 64 <= offset <= len(data) - 24 or data[offset:offset+4] != b'PE\0\0' or
            int.from_bytes(data[offset+4:offset+6], 'little') != 0xaa64):
        raise ValueError('AArch64 PE EFI loader required')


def relative(name, board='pi4'):
    spec = board_spec(board)
    if (not isinstance(name, str) or len(name) > 240 or
            str(PurePosixPath(name)) != name or name.startswith('/') or
            any(not re.fullmatch(r'[A-Za-z0-9_.-]+', p) or p in ('.', '..')
                for p in name.split('/'))):
        raise ValueError('unsafe platform firmware path')
    parts = name.split('/')
    if not (name in spec['required'] | spec['optional'] or
            len(parts) > 1 and parts[0] in spec['directories']):
        raise ValueError(f"path outside {spec['name']} first-stage payload: " + name)
    return name


def checked(root, name=''):
    root = Path(root)
    if root.is_symlink() or not root.is_dir():
        raise ValueError('regular directory required: ' + str(root))
    path = root
    for part in PurePosixPath(name).parts:
        if part in ('.', '..') or '/' in part:
            raise ValueError('unsafe destination')
        path = path / part
        if path.is_symlink():
            raise ValueError('symlink in platform firmware path')
        if path.exists() and path != root / name and not path.is_dir():
            raise ValueError('non-directory platform firmware parent')
    return path


def read_file(path, limit=MAX_BYTES):
    path = Path(path)
    # Nonblocking open lets fstat reject a FIFO without waiting for its writer.
    fd = os.open(path, os.O_RDONLY | os.O_NOFOLLOW | os.O_CLOEXEC | os.O_NONBLOCK)
    try:
        before = os.fstat(fd)
        if not stat.S_ISREG(before.st_mode) or not 0 < before.st_size <= limit:
            raise ValueError('bounded regular platform firmware file required')
        with os.fdopen(os.dup(fd), 'rb') as stream:
            data = stream.read(limit + 1)
        def node(s):
            return s.st_dev, s.st_ino, s.st_size, s.st_mtime_ns, s.st_ctime_ns
        if (len(data) != before.st_size or node(os.fstat(fd)) != node(before) or
                node(path.lstat()) != node(before)):
            raise ValueError('platform firmware input changed during read')
        return data
    finally:
        os.close(fd)


def unique(pairs):
    result = {}
    for key, value in pairs:
        if key in result:
            raise ValueError('duplicate firmware manifest key')
        result[key] = value
    return result


def config_files(files, board='pi4'):
    spec = board_spec(board)
    options = []
    for line in files['config.txt'].decode('ascii').splitlines():
        line = line.strip()
        if not line or line.startswith('#'):
            continue
        if '=' not in line:
            raise ValueError(f"unsupported {spec['name']} firmware configuration")
        key, value = line.split('=', 1)
        if key not in spec['directives']:
            raise ValueError(f"unsupported {spec['name']} firmware directive: " + key)
        options.append((key, value))
        if key == 'dtoverlay':
            overlay = value.split(',', 1)[0]
            relative('overlays/' + overlay + '.dtbo', board)
            if 'overlays/' + overlay + '.dtbo' not in files:
                raise ValueError(f"referenced {spec['name']} overlay missing")
    for item in spec['selects']:
        if options.count(item) != 1 or sum(k == item[0] for k, v in options) != 1:
            raise ValueError(f"{spec['name']} UEFI configuration does not select the staged firmware")


def load(bundle, abi, shared=False, product=None):
    """Admit the staged payload. With an SMBIOS product, it must be that board's."""
    if abi != ABI or shared:
        raise ValueError('Raspberry Pi firmware handoff requires aarch64 and a fresh whole-disk ESP; shared ESP support is unqualified')
    bundle = Path(bundle)
    manifest = json.loads(read_file(checked(bundle, 'manifest.json'), 65536),
                          object_pairs_hook=unique)
    if (not isinstance(manifest, dict) or
            set(manifest) != {'schema', 'platform', 'ABI', 'source', 'helper_SHA256',
                              'installer_SHA256', 'files'} or
            manifest['schema'] != SCHEMA or manifest['platform'] not in PLATFORMS or
            manifest['ABI'] != ABI or set(p.name for p in bundle.iterdir()) != {'manifest.json', 'files'}):
        raise ValueError('unsupported platform firmware manifest')
    board = PLATFORMS[manifest['platform']]
    spec = BOARDS[board]
    if product is not None and product_board(product) != board:
        # A medium for one board never boots another; refuse rather than copy
        # firmware the target cannot start.
        raise ValueError(f"this medium carries {spec['name']} firmware, not firmware for {product!r}")
    source = manifest['source']
    if (not isinstance(source, dict) or set(source) != {'name', 'bytes', 'SHA256'} or
            not isinstance(source['name'], str) or type(source['bytes']) is not int or
            not 0 < source['bytes'] <= MAX_BYTES):
        raise ValueError('invalid firmware source manifest')
    for value in (manifest['helper_SHA256'], manifest['installer_SHA256'], source['SHA256']):
        if not isinstance(value, str) or not re.fullmatch('[0-9a-f]{64}', value):
            raise ValueError('invalid platform firmware digest')
    here = Path(__file__)
    if (digest(read_file(here, 262144)) != manifest['helper_SHA256'] or
            digest(read_file(here.with_name('install'), 262144)) != manifest['installer_SHA256']):
        raise ValueError('platform firmware installer implementation differs from manifest')
    entries = manifest['files']
    if not isinstance(entries, dict) or not spec['required'] <= set(entries) or not 1 <= len(entries) <= 128:
        raise ValueError('incomplete or excessive platform firmware files')
    files, names, total = {}, set(), 0
    for name, entry in entries.items():
        relative(name, board)
        if name.casefold() in names or not isinstance(entry, dict) or set(entry) != {'bytes', 'SHA256'}:
            raise ValueError('duplicate or invalid firmware entry')
        names.add(name.casefold())
        data = read_file(checked(bundle, 'files/' + name))
        if type(entry['bytes']) is not int or entry['bytes'] != len(data) or entry['SHA256'] != digest(data):
            raise ValueError('platform firmware file digest mismatch: ' + name)
        total += len(data)
        if total > MAX_BYTES:
            raise ValueError('platform firmware payload too large')
        files[name] = data
    actual = set()
    for path in (bundle / 'files').rglob('*'):
        if path.is_symlink():
            raise ValueError('symlink in platform firmware payload')
        if path.is_file():
            actual.add(path.relative_to(bundle / 'files').as_posix())
        elif not path.is_dir():
            raise ValueError('special node in platform firmware payload')
    if actual != set(files):
        raise ValueError('unmanifested platform firmware files')
    config_files(files, board)
    return manifest, files


def install(bundle, target, abi, shared=False, product=None):
    manifest, files = load(bundle, abi, shared, product)
    target = Path(target)
    if target.resolve() == Path('/'):
        raise ValueError('offline installation target required')
    esp = checked(target, 'boot/efi')
    if not esp.is_dir():
        raise ValueError('mounted fresh target ESP required')
    # The Pi firmware hands off to the generic removable-media loader that the
    # installer has just written; it must be the target's own AArch64 loader.
    loader = read_file(checked(target, 'boot/loader.efi'))
    arm_loader(loader)
    if read_file(checked(esp, 'EFI/BOOT/BOOTAA64.EFI')) != loader:
        raise ValueError('target fallback EFI loader differs from the installed loader')
    for item in esp.iterdir():
        if item.name != 'EFI' or item.is_symlink() or not item.is_dir():
            raise ValueError('target ESP contains preexisting platform files')
    # Validate the complete source and destination set before the first write.
    for name in files:
        if checked(esp, name).exists():
            raise ValueError('target firmware destination already exists')
    created = []
    for name, data in files.items():
        path = checked(esp, name)
        path.parent.mkdir(parents=True, exist_ok=True)
        with path.open('xb') as stream:
            stream.write(data)
            stream.flush()
            os.fsync(stream.fileno())
        if read_file(path) != data:
            raise ValueError('target firmware readback mismatch')
        created.append(name)
    return dict(schema='daemonarchy/platform-boot-install@1', platform=manifest['platform'],
                source=manifest['source'], files=created,
                files_SHA256={n: digest(d) for n, d in files.items()},
                loader_SHA256=digest(loader), shared_ESP_modified=False,
                physical_boot_qualified=False)


def override_config(files, board):
    """Apply the board's config.txt overrides: each directive must appear exactly once."""
    overrides = board_spec(board).get('overrides', ())
    if not overrides:
        return files
    lines = files['config.txt'].decode('ascii').splitlines(keepends=True)
    for key, value in overrides:
        hits = [i for i, line in enumerate(lines)
                if line.strip().split('=', 1)[0] == key and not line.lstrip().startswith('#')]
        if len(hits) != 1:
            raise ValueError(f"{board_spec(board)['name']} firmware configuration must set {key} exactly once")
        ending = lines[hits[0]][len(lines[hits[0]].rstrip('\r\n')):] or '\n'
        lines[hits[0]] = f'{key}={value}' + ending
    return {**files, 'config.txt': ''.join(lines).encode('ascii')}


def firmware_members(raw, board='pi4'):
    """Read the pinned ZIP into memory: regular members only, bounded, no aliases."""
    spec = board_spec(board)
    try:
        archive = zipfile.ZipFile(io.BytesIO(raw))
    except zipfile.BadZipFile as error:
        raise ValueError('firmware ZIP is unreadable: ' + str(error))
    files, folded, total = {}, set(), 0
    with archive:
        infos = archive.infolist()
        if len(infos) > 256:
            raise ValueError('firmware ZIP has too many members')
        for info in infos:
            name = info.filename
            if info.is_dir():
                continue  # directories are implied by the validated file paths
            if (info.external_attr >> 16) & 0o170000 not in (0, stat.S_IFREG):
                raise ValueError('special member in firmware ZIP: ' + name)
            relative(name, board)
            if name.casefold() in folded:
                raise ValueError('duplicate firmware ZIP member: ' + name)
            folded.add(name.casefold())
            total += info.file_size
            if total > MAX_BYTES:
                raise ValueError('firmware ZIP payload too large')
            data = archive.read(info)
            if len(data) != info.file_size:
                raise ValueError('firmware ZIP member size mismatch: ' + name)
            files[name] = data
    if not spec['required'] <= set(files):
        raise ValueError(f"firmware ZIP lacks {spec['name']} boot inputs: " +
                         ', '.join(sorted(spec['required'] - set(files))))
    config_files(files, board)
    files = override_config(files, board)
    config_files(files, board)
    return files


def stage(root, firmware, expected, board='pi4'):
    """Stage the pinned firmware in an owned live root before it is mastered."""
    root = Path(root)
    if read_file(checked(root, 'usr/local/share/daemonarchy-installer/ABI'), 128).strip() != ABI.encode():
        raise ValueError('Raspberry Pi firmware staging requires the aarch64 live root')
    if not re.fullmatch('[0-9a-f]{64}', expected or ''):
        raise ValueError('a SHA-256 pin is required for the firmware ZIP')
    raw = read_file(firmware, MAX_BYTES)
    if digest(raw) != expected:
        raise ValueError('firmware ZIP digest differs from its pin')
    arm_loader(read_file(checked(root, 'boot/loader.efi')))
    # Bind the live root's own installer copies; the overlay put them there.
    helper = read_file(checked(root, LIBEXEC + '/platform-boot.py'), 262144)
    installer = read_file(checked(root, LIBEXEC + '/install'), 262144)
    files = firmware_members(raw, board)
    bundle = checked(root, RELATIVE)
    if bundle.exists() or bundle.is_symlink():
        raise ValueError('platform firmware staging destination already exists')
    manifest = dict(schema=SCHEMA, platform=board_spec(board)['platform'], ABI=ABI,
                    source=dict(name=Path(firmware).name, bytes=len(raw), SHA256=expected),
                    helper_SHA256=digest(helper), installer_SHA256=digest(installer),
                    files={n: dict(bytes=len(d), SHA256=digest(d)) for n, d in sorted(files.items())})
    with tempfile.TemporaryDirectory(prefix='daemonarchy-rpi-stage-') as temporary:
        candidate = Path(temporary) / 'bundle'
        for name, data in files.items():
            path = candidate / 'files' / name
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(data)
        (candidate / 'manifest.json').write_text(json.dumps(manifest, sort_keys=True, indent=2) + '\n')
        # Only now modify the owned live-root staging tree, never the input.
        bundle.parent.mkdir(parents=True, exist_ok=True)
        shutil.copytree(candidate, bundle)
    for path in [bundle, *bundle.rglob('*')]:
        path.chmod(0o755 if path.is_dir() else 0o444)
    if digest(read_file(firmware, MAX_BYTES)) != expected:
        raise ValueError('firmware ZIP changed during staging')
    return manifest


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest='operation', required=True)
    command = commands.add_parser('stage')
    command.add_argument('--root', type=Path, required=True)
    command.add_argument('--firmware-zip', type=Path, required=True)
    command.add_argument('--sha256', required=True)
    command.add_argument('--board', choices=sorted(BOARDS), required=True)
    for name in ('check', 'install'):
        command = commands.add_parser(name)
        command.add_argument('--bundle', type=Path, required=True)
        # The machine's SMBIOS product: the payload must be for that board.
        command.add_argument('--product', required=True)
        command.add_argument('--abi', required=True)
        command.add_argument('--shared', choices=('true', 'false'), required=True)
        if name == 'install':
            command.add_argument('--target', type=Path, required=True)
    args = parser.parse_args()
    if args.operation == 'stage':
        result = stage(args.root, args.firmware_zip, args.sha256, args.board)
    elif args.operation == 'check':
        result, _ = load(args.bundle, args.abi, args.shared == 'true', args.product)
    else:
        if not sys.platform.startswith('freebsd') or os.geteuid() != 0:
            raise ValueError('native privileged installer required')
        result = install(args.bundle, args.target, args.abi, args.shared == 'true', args.product)
    print(json.dumps(result, sort_keys=True))


if __name__ == '__main__':
    try:
        main()
    except (ValueError, OSError, UnicodeError) as error:
        raise SystemExit('platform-boot: ' + str(error))
