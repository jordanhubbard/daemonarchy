#!/usr/local/bin/python3.12
# SPDX-License-Identifier: BSD-2-Clause
"""Stage and install a bounded, explicit Pi4 UEFI first-stage firmware payload."""
import argparse
import hashlib
import json
import os
from pathlib import Path, PurePosixPath
import re
import shutil
import stat
import subprocess
import sys
import tempfile

SCHEMA = 'daemonarchy/platform-boot-payload@1'
ABI = 'FreeBSD:16:aarch64'
RELATIVE = 'usr/local/share/daemonarchy-installer/platform-boot'
MAX_BYTES = 32 * 1024 * 1024
REQUIRED = {'RPI_EFI.fd', 'config.txt', 'start4.elf', 'fixup4.dat',
            'bcm2711-rpi-4-b.dtb'}
ROOT_FILES = REQUIRED | {'Readme.md', 'bcm2711-rpi-400.dtb', 'bcm2711-rpi-cm4.dtb'}


def digest(data):
    return hashlib.sha256(data).hexdigest()


def arm_loader(data):
    if len(data) < 64 or data[:2] != b'MZ':
        raise ValueError('AArch64 PE EFI loader required')
    offset = int.from_bytes(data[60:64], 'little')
    if (not 64 <= offset <= len(data) - 24 or data[offset:offset+4] != b'PE\0\0' or
            int.from_bytes(data[offset+4:offset+6], 'little') != 0xaa64):
        raise ValueError('AArch64 PE EFI loader required')


def relative(name):
    if (not isinstance(name, str) or len(name) > 240 or
            str(PurePosixPath(name)) != name or name.startswith('/') or
            any(not re.fullmatch(r'[A-Za-z0-9_.-]+', p) or p in ('.', '..')
                for p in name.split('/'))):
        raise ValueError('unsafe platform firmware path')
    parts = name.split('/')
    if not (name in ROOT_FILES or
            len(parts) > 1 and parts[0] in ('firmware', 'overlays')):
        raise ValueError('path outside Pi4 first-stage payload: ' + name)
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


def mtool(argv, directory, blocks):
    # Bound both directory-list output and a malformed FAT file's extraction.
    # POSIX shells differ between 512/1024-byte units; either bound is safe.
    # Use an ordinary command name for $0: FreeBSD sh consumes a bare "--".
    with tempfile.TemporaryFile() as out, tempfile.TemporaryFile() as err:
        result = subprocess.run(['/bin/sh', '-c',
                                 'ulimit -f ' + str(blocks) + '; exec "$@"',
                                 'platform-boot-mtools', *argv],
                                stdin=subprocess.DEVNULL, stdout=out, stderr=err,
                                cwd=directory, timeout=15)
        out.seek(0)
        err.seek(0)
        data, error = out.read(65537), err.read(65537)
        if result.returncode != 0 or len(data) > 65536 or len(error) > 65536:
            raise ValueError('bounded firmware FAT operation failed: ' +
                             error[:1000].decode(errors='replace'))
        return data


def config_files(files):
    options = []
    for line in files['config.txt'].decode('ascii').splitlines():
        line = line.strip()
        if not line or line.startswith('#'):
            continue
        if '=' not in line:
            raise ValueError('unsupported Pi4 firmware configuration')
        key, value = line.split('=', 1)
        if key not in {'arm_64bit', 'arm_boost', 'enable_uart', 'uart_2ndstage',
                       'enable_gic', 'armstub', 'disable_commandline_tags',
                       'disable_overscan', 'device_tree_address', 'device_tree_end',
                       'dtoverlay'}:
            raise ValueError('unsupported Pi4 firmware directive: ' + key)
        options.append((key, value))
        if key == 'dtoverlay':
            overlay = value.split(',', 1)[0]
            relative('overlays/' + overlay + '.dtbo')
            if 'overlays/' + overlay + '.dtbo' not in files:
                raise ValueError('referenced Pi4 overlay missing')
    for item in (('arm_64bit', '1'), ('enable_gic', '1'), ('armstub', 'RPI_EFI.fd')):
        if options.count(item) != 1 or sum(k == item[0] for k, v in options) != 1:
            raise ValueError('Pi4 UEFI configuration does not select the staged firmware')


def load(bundle, abi, shared=False):
    if abi != ABI or shared:
        raise ValueError('Pi4 firmware handoff requires aarch64 and a fresh whole-disk ESP; shared ESP support is unqualified')
    bundle = Path(bundle)
    manifest = json.loads(read_file(checked(bundle, 'manifest.json'), 65536),
                          object_pairs_hook=unique)
    if (not isinstance(manifest, dict) or
            set(manifest) != {'schema', 'platform', 'ABI', 'source_ESP', 'loader_SHA256',
                         'helper_SHA256', 'installer_SHA256', 'files'} or
            manifest['schema'] != SCHEMA or manifest['platform'] != 'pi4-uefi' or
            manifest['ABI'] != ABI or set(p.name for p in bundle.iterdir()) != {'manifest.json', 'files'}):
        raise ValueError('unsupported platform firmware manifest')
    if not isinstance(manifest['source_ESP'], dict):
        raise ValueError('invalid source ESP manifest')
    for value in (manifest['loader_SHA256'], manifest['helper_SHA256'],
                  manifest['installer_SHA256'], manifest['source_ESP'].get('SHA256')):
        if not isinstance(value, str) or not re.fullmatch('[0-9a-f]{64}', value):
            raise ValueError('invalid platform firmware digest')
    if (digest(read_file(Path(__file__), 262144)) != manifest['helper_SHA256'] or
            digest(read_file(Path(__file__).with_name('install'), 262144)) != manifest['installer_SHA256']):
        raise ValueError('platform firmware installer implementation differs from manifest')
    size = manifest['source_ESP'].get('bytes')
    if (set(manifest['source_ESP']) != {'bytes', 'SHA256'} or type(size) is not int or
            not 512 <= size <= 64 * 1024 * 1024 or size % 512):
        raise ValueError('invalid source ESP size')
    entries = manifest['files']
    if not isinstance(entries, dict) or not REQUIRED <= set(entries) or not 1 <= len(entries) <= 128:
        raise ValueError('incomplete or excessive platform firmware files')
    files, names, total = {}, set(), 0
    for name, entry in entries.items():
        relative(name)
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
    config_files(files)
    return manifest, files


def install(bundle, target, abi, shared=False):
    manifest, files = load(bundle, abi, shared)
    target = Path(target)
    if target.resolve() == Path('/'):
        raise ValueError('offline installation target required')
    esp = checked(target, 'boot/efi')
    if not esp.is_dir():
        raise ValueError('mounted fresh target ESP required')
    if digest(read_file(checked(target, 'boot/loader.efi'))) != manifest['loader_SHA256']:
        raise ValueError('target EFI loader differs from selected firmware boot set')
    if digest(read_file(checked(esp, 'EFI/BOOT/BOOTAA64.EFI'))) != manifest['loader_SHA256']:
        raise ValueError('target fallback EFI loader differs from selected boot set')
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
    return dict(schema='daemonarchy/platform-boot-install@1', platform='pi4-uefi',
                files=created, files_SHA256={n: digest(d) for n, d in files.items()},
                shared_ESP_modified=False, physical_boot_qualified=False)


def stage(root, esp, expected, mcopy='mcopy', mdir='mdir'):
    root = Path(root)
    if read_file(checked(root, 'usr/local/share/daemonarchy-installer/ABI'), 128).strip() != ABI.encode():
        raise ValueError('Pi4 staging requires the aarch64 live root')
    raw = read_file(esp, 64 * 1024 * 1024)
    if digest(raw) != expected or len(raw) % 512:
        raise ValueError('source ESP digest or geometry mismatch')
    loader = read_file(checked(root, 'boot/loader.efi'))
    arm_loader(loader)
    helper = read_file(Path(__file__), 262144)
    installer = read_file(Path(__file__).with_name('install'), 262144)
    bundle = checked(root, RELATIVE)
    if bundle.exists():
        raise ValueError('platform firmware staging destination already exists')
    scripts = {}
    for name, data in (('platform-boot.py', helper), ('install', installer)):
        path = checked(root, 'usr/local/libexec/daemonarchy-installer/' + name)
        if path.exists() and (not path.is_file() or path.stat().st_nlink != 1):
            raise ValueError('unsafe installer staging destination')
        scripts[path] = data
    with tempfile.TemporaryDirectory(prefix='daemonarchy-pi4-stage-') as temporary:
        temporary = Path(temporary)
        frozen = temporary / 'source.fat'
        frozen.write_bytes(raw)
        frozen.chmod(0o400)
        listing = mtool([mdir, '-b', '-s', '-i', str(frozen), '::/'], temporary, 128)
        names = []
        for line in listing.decode('ascii').splitlines():
            if not line.startswith('::/'):
                raise ValueError('invalid source ESP listing')
            name = line[3:]
            if name.endswith('/') or name.split('/')[0].casefold() == 'efi':
                continue
            names.append(relative(name))
        if (not REQUIRED <= set(names) or len(names) > 128 or
                len({name.casefold() for name in names}) != len(names)):
            raise ValueError('incomplete or ambiguous source firmware payload')
        candidate = temporary / 'bundle'
        (candidate / 'files').mkdir(parents=True)
        entries, total = {}, 0
        for name in names + ['EFI/BOOT/BOOTAA64.EFI']:
            destination = temporary / 'loader' if name.startswith('EFI/') else candidate / 'files' / name
            destination.parent.mkdir(parents=True, exist_ok=True)
            mtool([mcopy, '-i', str(frozen), '::/' + name, str(destination)], temporary, 32768)
            data = read_file(destination)
            if name.startswith('EFI/'):
                if data != loader:
                    raise ValueError('source ESP and live-root EFI loaders differ')
                continue
            total += len(data)
            if total > MAX_BYTES:
                raise ValueError('source firmware payload too large')
            entries[name] = dict(bytes=len(data), SHA256=digest(data))
        manifest = dict(schema=SCHEMA, platform='pi4-uefi', ABI=ABI,
                        source_ESP=dict(bytes=len(raw), SHA256=digest(raw)),
                        loader_SHA256=digest(loader), helper_SHA256=digest(helper),
                        installer_SHA256=digest(installer), files=entries)
        (candidate / 'manifest.json').write_text(json.dumps(manifest, sort_keys=True, indent=2) + '\n')
        load(candidate, ABI)
        # Only now modify the owned live-root staging tree, never the input ESP.
        bundle.parent.mkdir(parents=True, exist_ok=True)
        shutil.copytree(candidate, bundle)
        for path, data in scripts.items():
            path.parent.mkdir(parents=True, exist_ok=True)
            fd, name = tempfile.mkstemp(prefix='.platform-', dir=path.parent)
            try:
                with os.fdopen(fd, 'wb') as stream:
                    stream.write(data)
                    os.fchmod(stream.fileno(), 0o555)
                os.replace(name, path)
            finally:
                if os.path.exists(name):
                    os.unlink(name)
    return manifest


def prepare_esp(root, esp, expected, output):
    """Bind the complete image ESP to the already archived target boot payload."""
    root = Path(root)
    if read_file(checked(root, 'usr/local/share/daemonarchy-installer/ABI'), 128).strip() != ABI.encode():
        raise ValueError('Pi4 image requires the aarch64 live root')
    manifest, _ = load(checked(root, RELATIVE), ABI)
    raw = read_file(esp, 64 * 1024 * 1024)
    if (expected != manifest['source_ESP']['SHA256'] or digest(raw) != expected or
            len(raw) != manifest['source_ESP']['bytes']):
        raise ValueError('image ESP differs from staged target firmware source')
    loader = read_file(checked(root, 'boot/loader.efi'))
    arm_loader(loader)
    if digest(loader) != manifest['loader_SHA256']:
        raise ValueError('image EFI loader differs from staged firmware boot set')
    for name, key in (('platform-boot.py', 'helper_SHA256'), ('install', 'installer_SHA256')):
        if digest(read_file(checked(root, 'usr/local/libexec/daemonarchy-installer/' + name), 262144)) != manifest[key]:
            raise ValueError('image installer differs from staged firmware implementation')
    with Path(output).open('xb') as stream:
        stream.write(raw)
        stream.flush()
        os.fsync(stream.fileno())
    if read_file(output, 64 * 1024 * 1024) != raw:
        raise ValueError('image ESP readback mismatch')
    return manifest


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest='operation', required=True)
    command = commands.add_parser('stage')
    command.add_argument('--root', type=Path, required=True)
    command.add_argument('--esp', type=Path, required=True)
    command.add_argument('--sha256', required=True)
    command = commands.add_parser('prepare-esp')
    command.add_argument('--root', type=Path, required=True)
    command.add_argument('--esp', type=Path, required=True)
    command.add_argument('--sha256', required=True)
    command.add_argument('--output', type=Path, required=True)
    for name in ('check', 'install'):
        command = commands.add_parser(name)
        command.add_argument('--bundle', type=Path, required=True)
        command.add_argument('--abi', required=True)
        command.add_argument('--shared', choices=('true', 'false'), required=True)
        if name == 'install':
            command.add_argument('--target', type=Path, required=True)
    args = parser.parse_args()
    if args.operation == 'stage':
        result = stage(args.root, args.esp, args.sha256)
    elif args.operation == 'prepare-esp':
        result = prepare_esp(args.root, args.esp, args.sha256, args.output)
    elif args.operation == 'check':
        result, _ = load(args.bundle, args.abi, args.shared == 'true')
    else:
        if not sys.platform.startswith('freebsd') or os.geteuid() != 0:
            raise ValueError('native privileged installer required')
        result = install(args.bundle, args.target, args.abi, args.shared == 'true')
    print(json.dumps(result, sort_keys=True))


if __name__ == '__main__':
    try:
        main()
    except (ValueError, OSError, subprocess.SubprocessError, UnicodeError) as error:
        raise SystemExit('platform-boot: ' + str(error))
