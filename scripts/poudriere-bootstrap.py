#!/usr/bin/env python3
"""Capture and seed a private pkg-static through Poudriere's jail mount hook.

This is build-tool custody, not package, SDK, or release admission. The helper
never installs pkg into a jail database and never edits cached package archives.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import platform
import re
import shlex
import stat
import struct
import subprocess
import sys
import time

SCHEMA = 'daemonarchy/poudriere-bootstrap@1'
NAMESPACE = '.daemonarchy-bootstrap'
RELATIVE_TOOL = '/' + NAMESPACE + '/pkg-static'
MARKER = '# Daemonarchy private pkg bootstrap; no package database installation.\n'


def digest(body):
    return hashlib.sha256(body).hexdigest()


def regular_bytes(path, maximum=128 * 1024**2):
    fd = os.open(path, os.O_RDONLY | os.O_NOFOLLOW)
    with os.fdopen(fd, 'rb') as stream:
        before = os.fstat(stream.fileno())
        if (not stat.S_ISREG(before.st_mode) or before.st_uid != os.geteuid()
                or before.st_mode & 0o022 or before.st_size > maximum):
            raise ValueError('bootstrap input must be an owned bounded regular file without shared write access')
        body = stream.read(maximum + 1)
        after = os.fstat(stream.fileno())
        signature = lambda s: (s.st_dev, s.st_ino, s.st_size, s.st_mtime_ns, s.st_ctime_ns)
        if len(body) != before.st_size or signature(before) != signature(after):
            raise ValueError('bootstrap input changed while reading')
        return body


def require_native():
    if platform.system() != 'FreeBSD' or os.geteuid() != 0:
        raise ValueError('bootstrap configuration and hook execution require the actual root FreeBSD worker')


def observe_tool(path, abi):
    if re.fullmatch(r'FreeBSD:16:(amd64|aarch64)', abi) is None:
        raise ValueError('explicit supported target ABI required')
    body = regular_bytes(path)
    machine = 62 if abi.endswith(':amd64') else 183
    if (len(body) < 64 or body[:6] != b'\x7fELF\x02\x01'
            or body[7] != 9 or int.from_bytes(body[18:20], 'little') != machine):
        raise ValueError('bootstrap tool is not the selected native FreeBSD ELF')
    offset = struct.unpack_from('<Q', body, 32)[0]
    width, count = struct.unpack_from('<HH', body, 54)
    if width != 56 or not 0 < count <= 1024 or offset + width * count > len(body):
        raise ValueError('invalid bootstrap ELF program headers')
    types = [struct.unpack_from('<I', body, offset + i * width)[0] for i in range(count)]
    if 3 in types or 1 not in types:
        raise ValueError('bootstrap tool must be standalone, without an ELF interpreter')
    env = dict(PATH=str(path.parent), LC_ALL='C', LANG='C', TZ='UTC')
    values = []
    for args in [('-v',), ('config', 'ABI')]:
        result = subprocess.run([str(path), '-C', os.devnull, '-o', 'PKG_ENABLE_PLUGINS=false', *args],
            env=env, capture_output=True, timeout=15, check=True)
        value = result.stdout.decode().strip()
        if not value or len(value) > 128 or '\n' in value or result.stderr:
            raise ValueError('native bootstrap probe returned an invalid result')
        values.append(value)
    if values[1] != abi or regular_bytes(path) != body:
        raise ValueError('bootstrap ABI differs or its bytes changed')
    return body, values[0]


def place_tool(root, allowed, source, expected):
    """No-follow, non-replacing publication into one owned jail namespace."""
    root, allowed = Path(root).absolute(), Path(allowed).absolute()
    if (root.resolve(strict=True) != root or allowed.resolve(strict=True) != allowed
            or not root.is_relative_to(allowed) or root == allowed):
        raise ValueError('jail root leaves the explicitly allowed canonical work directory')
    relative = root.relative_to(allowed).parts
    if len(relative) != 2 or not (relative[1] == 'ref' or re.fullmatch(r'[0-9]{2}', relative[1])):
        raise ValueError('unexpected Poudriere jail mount path')
    body = regular_bytes(source)
    if digest(body) != expected:
        raise ValueError('captured bootstrap bytes changed')
    flags = os.O_RDONLY | os.O_DIRECTORY | os.O_NOFOLLOW
    rootfd = os.open(root, flags)
    directory = None
    try:
        if os.fstat(rootfd).st_uid != os.geteuid() or os.fstat(rootfd).st_mode & 0o022:
            raise ValueError('jail root is not privately administered')
        created = False
        try:
            os.mkdir(NAMESPACE, 0o755, dir_fd=rootfd)
            created = True
        except FileExistsError:
            pass
        directory = os.open(NAMESPACE, flags, dir_fd=rootfd)
        meta = os.fstat(directory)
        if meta.st_uid != os.geteuid() or meta.st_mode & 0o022:
            raise ValueError('bootstrap namespace owner or permissions changed')
        if created:
            os.fchmod(directory, 0o755)
        elif stat.S_IMODE(meta.st_mode) != 0o755:
            raise ValueError('existing bootstrap namespace has unexpected permissions')
        try:
            fd = os.open('pkg-static', os.O_RDONLY | os.O_NOFOLLOW, dir_fd=directory)
        except FileNotFoundError:
            temporary = 'pkg-static.next.' + str(os.getpid())
            fd = os.open(temporary, os.O_WRONLY | os.O_CREAT | os.O_EXCL | os.O_NOFOLLOW, 0o555, dir_fd=directory)
            with os.fdopen(fd, 'wb') as stream:
                stream.write(body)
                os.fchmod(stream.fileno(), 0o555)
                stream.flush()
                os.fsync(stream.fileno())
            os.link(temporary, 'pkg-static', src_dir_fd=directory, dst_dir_fd=directory, follow_symlinks=False)
            os.unlink(temporary, dir_fd=directory)
            os.fsync(directory)
            outcome = 'seeded'
        else:
            with os.fdopen(fd, 'rb') as stream:
                meta = os.fstat(stream.fileno())
                if (not stat.S_ISREG(meta.st_mode) or meta.st_uid != os.geteuid()
                        or stat.S_IMODE(meta.st_mode) != 0o555 or stream.read(len(body) + 1) != body):
                    raise ValueError('existing jail bootstrap differs; original preserved')
            outcome = 'already-current'
        return outcome
    finally:
        if directory is not None:
            os.close(directory)
        os.close(rootfd)


def write_new(path, body, mode):
    with path.open('xb') as stream:
        stream.write(body)
        os.fchmod(stream.fileno(), mode)
        stream.flush()
        os.fsync(stream.fileno())


def prepare(args):
    require_native()
    configuration = args.configuration.resolve(strict=True)
    conf = configuration / 'poudriere.conf'
    original = regular_bytes(conf, 1024**2).decode()
    hookdir = configuration / 'poudriere.d/hooks'
    plugin = hookdir / 'plugins/daemonarchy-bootstrap'
    manifest = plugin / 'context.json'
    allowed = (args.data.resolve(strict=True) / '.m').absolute()
    helper = Path(__file__).resolve(strict=True)
    helper_body = regular_bytes(helper)
    if manifest.exists():
        current = json.loads(regular_bytes(manifest, 65536))
        if (current['schema'] != SCHEMA or current['abi'] != args.abi
                or current['allowed_jail_root'] != str(allowed)
                or current['helper_sha256'] != digest(helper_body)):
            raise ValueError('bootstrap selection changed; preserve this configuration and choose a fresh one')
        snapshot = plugin / 'inputs'
        if (digest(regular_bytes(snapshot/'seed.py')) != current['helper_sha256']
                or digest(regular_bytes(snapshot/'pkg-static')) != current['tool_sha256']):
            raise ValueError('captured bootstrap inputs changed')
        if f'PKG_BIN="{RELATIVE_TOOL}"' not in original or f'HOOKDIR={shlex.quote(str(hookdir))}' not in original:
            raise ValueError('bootstrap configuration selection changed')
        return dict(status='already-prepared', abi=current['abi'], tool_sha256=current['tool_sha256'])
    if plugin.exists():
        raise ValueError('incomplete or foreign bootstrap plugin preserved; choose a fresh configuration')
    if re.search(r'^\s*(?:export\s+)?(?:PKG_BIN|HOOKDIR)\s*=', original, re.M):
        raise ValueError('custom PKG_BIN/HOOKDIR requires a separately reviewed owned configuration')
    tool = args.tool.resolve(strict=True)
    body, version = observe_tool(tool, args.abi)
    interpreter = Path(sys.executable).resolve(strict=True)
    # A standalone snapshot stays stable if the installed root tool changes later.
    plugin.mkdir(parents=True, mode=0o755)
    snapshot = plugin/'inputs';snapshot.mkdir(mode=0o755)
    write_new(snapshot/'pkg-static', body, 0o555)
    write_new(snapshot/'seed.py', helper_body, 0o444)
    context = dict(schema=SCHEMA, abi=args.abi, tool_sha256=digest(body), tool_version=version,
        helper_sha256=digest(helper_body), allowed_jail_root=str(allowed),
        evidence=str(args.evidence.resolve()), interpreter=str(interpreter),
        interpreter_sha256=digest(regular_bytes(interpreter)), database_installation=False,
        package_qualified=False, SDK_admitted=False, release_authorized=False)
    script = '#!/bin/sh\n'+MARKER+'[ "$1" = mount ] || exit 0\nexec '+shlex.quote(str(interpreter))+' -I -B '+shlex.quote(str(snapshot/'seed.py'))+' seed --context '+shlex.quote(str(manifest))+' --jail-root "$2"\n'
    write_new(plugin/'jail.sh', script.encode(), 0o755)
    write_new(manifest, (json.dumps(context,sort_keys=True,indent=2)+'\n').encode(), 0o444)
    changed = original+'\n'+MARKER+f'PKG_BIN="{RELATIVE_TOOL}"\nHOOKDIR='+shlex.quote(str(hookdir))+'\n'
    temporary = conf.with_name('poudriere.conf.bootstrap-next')
    write_new(temporary, changed.encode(), stat.S_IMODE(conf.stat().st_mode))
    temporary.replace(conf)
    return dict(status='prepared', abi=args.abi, tool_sha256=context['tool_sha256'],
                tool_version=version, database_installation=False)


def seed(args):
    require_native()
    context_path = args.context.resolve(strict=True)
    context = json.loads(regular_bytes(context_path, 65536))
    snapshot = context_path.parent/'inputs'
    if (context['schema'] != SCHEMA
            or digest(regular_bytes(Path(__file__).resolve())) != context['helper_sha256']
            or digest(regular_bytes(Path(sys.executable).resolve())) != context['interpreter_sha256']):
        raise ValueError('bootstrap execution context changed')
    outcome = place_tool(args.jail_root, Path(context['allowed_jail_root']), snapshot/'pkg-static', context['tool_sha256'])
    values = []
    for request in [('-v',), ('config', 'ABI')]:
        result = subprocess.run(['/usr/sbin/chroot', str(args.jail_root), RELATIVE_TOOL,
            '-C', '/dev/null', '-o', 'PKG_ENABLE_PLUGINS=false', *request],
            env=dict(PATH='/usr/bin:/bin',LC_ALL='C',LANG='C',TZ='UTC'),capture_output=True,timeout=15,check=True)
        values.append(result.stdout.decode().strip())
        if result.stderr:
            raise ValueError('private jail bootstrap probe returned stderr')
    if values != [context['tool_version'],context['abi']]:
        raise ValueError('private jail bootstrap version/ABI differs')
    destination = Path(context['evidence']);destination.mkdir(parents=True,exist_ok=True,mode=0o700)
    record = dict(status=outcome,UTC_ns=time.time_ns(),jail_root=str(args.jail_root),
        tool_sha256=context['tool_sha256'],version=values[0],abi=values[1],
        database_installation=False,package_qualified=False,release_authorized=False)
    write_new(destination/('bootstrap-'+str(time.time_ns())+'-'+str(os.getpid())+'.json'),
              (json.dumps(record,sort_keys=True)+'\n').encode(),0o600)
    return record


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest='operation',required=True)
    command = commands.add_parser('prepare')
    command.add_argument('--configuration',type=Path,required=True)
    command.add_argument('--data',type=Path,required=True)
    command.add_argument('--evidence',type=Path,required=True)
    command.add_argument('--abi',required=True)
    command.add_argument('--tool',type=Path,default=Path('/usr/local/sbin/pkg-static'))
    command = commands.add_parser('seed')
    command.add_argument('--context',type=Path,required=True)
    command.add_argument('--jail-root',type=Path,required=True)
    args = parser.parse_args()
    try:
        print(json.dumps(prepare(args) if args.operation=='prepare' else seed(args)))
    except (OSError,ValueError,subprocess.SubprocessError) as error:
        parser.exit(1,'poudriere bootstrap: '+str(error)+'\n')


if __name__=='__main__':
    main()
