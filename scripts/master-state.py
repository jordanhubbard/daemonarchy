#!/usr/bin/env python3
"""Content-bound mastering checkpoints. Diagnostic state, never test admission."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import stat
import sys
import tempfile
import time

SCHEMA = 'daemonarchy/mastering-checkpoint@1'


def canonical(value):
    return json.dumps(value, sort_keys=True, separators=(',', ':')).encode()


class Inventory:
    def __init__(self):
        self.files = 0
        self.bytes = 0
        self.digests = {}
        self.read_bytes = 0

    def read(self, path, ancestors=()):
        path = Path(path)
        try:
            s = path.lstat()
        except FileNotFoundError:
            return {'kind': 'missing'}
        inode = (s.st_dev, s.st_ino)
        if inode in ancestors:
            raise ValueError('cyclic checkpoint input: ' + str(path))
        mode = stat.S_IMODE(s.st_mode)
        if stat.S_ISLNK(s.st_mode):
            target = os.readlink(path)
            return dict(kind='symlink', target=target,
                        content=self.read(path.parent / target, ancestors + (inode,)))
        if stat.S_ISDIR(s.st_mode):
            return dict(kind='directory', entries={
                p.name: self.read(p, ancestors + (inode,))
                for p in sorted(path.iterdir())})
        if not stat.S_ISREG(s.st_mode):
            raise ValueError('non-file checkpoint input: ' + str(path))
        self.files += 1
        self.bytes += s.st_size
        if self.files > 200000 or self.bytes > 2**40:
            raise ValueError('checkpoint inventory exceeds bound')
        cache = (inode, s.st_size, s.st_mtime_ns, s.st_ctime_ns)
        if cache not in self.digests:
            h = hashlib.sha256()
            with path.open('rb') as stream:
                while block := stream.read(8 * 1024**2):
                    self.read_bytes += len(block)
                    h.update(block)
            after = path.lstat()
            if (after.st_dev, after.st_ino, after.st_size, after.st_mtime_ns,
                    after.st_ctime_ns) != (*inode, s.st_size, s.st_mtime_ns, s.st_ctime_ns):
                raise ValueError('checkpoint input changed while reading: ' + str(path))
            self.digests[cache] = h.hexdigest()
        return dict(kind='file', mode=mode, bytes=s.st_size, sha256=self.digests[cache])


def selection(stage, inventory):
    e = os.environ
    common = 'WORK ARCH RELEASE SOURCE_REVISION PORTS_REVISION JAIL PTREE'
    fields = {
        'packages': common + ' POUDRIERE_ETC POUDRIERE_DATA FROM_SET PREVIOUS_BUILT OVERLAY ORIGINS_FILE BUILT_PACKAGES_FILE MAKE_JOBS_NUMBER',
        'secureboot': common + ' SET_CACHE_DIR SECUREBOOT_BUNDLE SECUREBOOT_CERTIFICATE SB_DIR',
        'feed': common + ' POUDRIERE_DATA BUILT_PACKAGES_FILE PACKAGE_REPOSITORY_TAG FEED_OUT',
        'iso': common + ' POUDRIERE_ETC POUDRIERE_DATA SET_CACHE_DIR CHECKOUT_CATALOG PACKAGE_REPOSITORY_TAG PACKAGE_REPOSITORY_PUBLIC_KEY PACKAGE_MIRROR_URLS REQUIRE_PACKAGE_MIRROR SECUREBOOT_BUNDLE SECUREBOOT_SIGNATURE SECUREBOOT_CERTIFICATE SOURCE_DATE_EPOCH ABI SNAPSHOT_URL NAME PREVIEW_LABEL LIVE_EXTRA_OVERLAY TEST_LOADER_BUNDLE',
    }
    product = Path(e['MASTER_PRODUCT'])
    controls = {
        'packages': ['origins.sh', 'scripts/build-release-packages.sh', 'scripts/image-build-origins.sh'],
        'secureboot': ['scripts/resign-boot-bundle.sh', 'secureboot'],
        'feed': ['pkg-repo.sh', 'origins.sh', 'scripts'],
        'iso': ['VERSION', 'build-iso.sh', 'live-post.sh', 'origins.sh', 'overlay', 'scripts', 'keys', 'secureboot'],
    }
    release = e.get('RELEASE', '1.5.0').split('.')
    if stage == 'packages' and tuple(map(int, release[:2])) >= (1, 6):
        controls['packages'].append('scripts/poudriere-bootstrap.py')
    inputs = {name: inventory.read(product / name) for name in controls[stage]}
    required = {'packages': ['origins.sh', 'scripts/build-release-packages.sh'],
                'secureboot': ['scripts/resign-boot-bundle.sh'],
                'feed': ['pkg-repo.sh'], 'iso': ['VERSION', 'build-iso.sh', 'overlay']}[stage]
    if stage == 'packages' and tuple(map(int, release[:2])) >= (1, 6):
        required.append('scripts/poudriere-bootstrap.py')
    if any(inputs[name]['kind'] == 'missing' for name in required):
        raise ValueError('selected product is missing ' + stage + ' controls')
    # The exact selected content, not a documentation-only Git label, keys builds.
    config = {name: e.get(name, '') for name in fields[stage].split()}
    if stage in ('packages', 'iso'):
        config_root = Path(e['POUDRIERE_ETC'])
        inputs['poudriere-configuration'] = {
            str(p.relative_to(config_root)): inventory.read(p)
            for p in sorted(set(config_root.glob('*.conf')) |
                            set(config_root.glob('poudriere.d/*.conf')) |
                            set(config_root.glob('*-options')) |
                            set(config_root.glob('options')) |
                            {config_root / 'poudriere.d/hooks',
                             config_root / 'poudriere.d/options',
                             config_root / 'poudriere.d/jails' / e['JAIL'],
                             config_root / 'poudriere.d/ports' / e['PTREE']})}
    package_root = Path(e['POUDRIERE_DATA']) / 'packages' / (e['JAIL'] + '-' + e['PTREE'])
    if stage in ('secureboot', 'feed', 'iso'):
        inputs['built-package-list'] = inventory.read(e['BUILT_PACKAGES_FILE'])
        for name in ['meta.conf', 'packagesite.pkg', 'packagesite.txz', 'data.pkg']:
            inputs['package-index/' + name] = inventory.read(package_root / name)
    if stage == 'packages':
        previous = Path(e['POUDRIERE_DATA']) / 'packages' / e['FROM_SET']
        for name in ['meta.conf', 'packagesite.pkg', 'packagesite.txz', 'data.pkg']:
            inputs['seed-index/' + name] = inventory.read(previous / name)
        if e.get('PREVIOUS_BUILT'):
            inputs['previous-built-list'] = inventory.read(e['PREVIOUS_BUILT'])
    if stage in ('secureboot', 'iso'):
        inputs['sets-manifest'] = inventory.read(Path(e['SET_CACHE_DIR']) / 'MANIFEST')
    if stage == 'iso':
        inputs['checkout-catalogue'] = inventory.read(e['CHECKOUT_CATALOG'])
        for name in ['SECUREBOOT_BUNDLE', 'SECUREBOOT_CERTIFICATE', 'PACKAGE_REPOSITORY_PUBLIC_KEY']:
            inputs[name] = inventory.read(e[name]) if e.get(name) else {'kind': 'unselected'}
        signature = e.get('SECUREBOOT_SIGNATURE') or (
            e['SECUREBOOT_BUNDLE'] + '.sig' if e.get('SECUREBOOT_BUNDLE') else '')
        inputs['boot-signature'] = inventory.read(signature) if signature else {'kind': 'unselected'}
        for name in ['LIVE_EXTRA_OVERLAY', 'TEST_LOADER_BUNDLE']:
            if e.get(name):
                inputs[name] = inventory.read(e[name])
    controller = {name: hashlib.sha256(Path(__file__).with_name(name).read_bytes()).hexdigest()
                  for name in ['master-state.py', 'master-release.sh']}
    return dict(stage=stage, configuration=config, inputs=inputs, controller_sha256=controller)


def outputs(stage, inventory):
    e = os.environ
    package_root = Path(e['POUDRIERE_DATA']) / 'packages' / (e['JAIL'] + '-' + e['PTREE'])
    paths = {
        'packages': [Path(e['BUILT_PACKAGES_FILE']), package_root / 'All'],
        'secureboot': [Path(e['SECUREBOOT_BUNDLE']), Path(e['SECUREBOOT_BUNDLE'] + '.sig'),
                       Path(e['SECUREBOOT_CERTIFICATE'])],
        'feed': [Path(e['FEED_OUT'])],
        'iso': [Path(e['WORK']) / ('out-' + e['MAIN_COMMIT'][:12])],
    }[stage]
    if stage == 'packages':
        indexes = [p for p in [package_root / 'packagesite.pkg', package_root / 'packagesite.txz'] if p.is_file()]
        if not indexes:
            raise ValueError('missing constructed package catalogue')
        paths += [package_root / 'meta.conf', *indexes]
    result = []
    for path in paths:
        record = inventory.read(path)
        content = record.get('content', record)
        if content['kind'] == 'missing' or (content['kind'] == 'directory' and not content['entries']):
            raise ValueError('missing mastering output: ' + str(path))
        result.append(record)
    if stage == 'iso':
        root = paths[0]
        images = list(root.glob('*.iso.xz'))
        if len(images) != 1 or not all(Path(str(images[0]) + suffix).is_file()
                                       for suffix in ['', '.sha256']):
            raise ValueError('expected one complete compressed ISO output')
        raw = Path(str(images[0])[:-3])
        if not raw.is_file() or not Path(str(raw) + '.sha256').is_file():
            raise ValueError('missing raw ISO or checksum')
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('operation', choices=['key', 'record', 'check'])
    parser.add_argument('stage', choices=['packages', 'secureboot', 'feed', 'iso'])
    parser.add_argument('state', type=Path)
    a = parser.parse_args()
    try:
        started = time.monotonic_ns()
        input_inventory = Inventory()
        inputs = selection(a.stage, input_inventory)
        key = hashlib.sha256(canonical(inputs)).hexdigest()
        label = a.stage + ':inputs-v1:' + key
        if a.operation == 'key':
            print(label)
            return 0
        directory = Path(str(a.state) + '.checkpoints')
        if directory.is_symlink():
            raise ValueError('checkpoint directory must not be a symlink')
        if a.operation == 'check' and not directory.is_dir():
            return 1
        output_inventory = Inventory()
        observed = outputs(a.stage, output_inventory)
        output_key = hashlib.sha256(canonical(observed)).hexdigest()
        path = directory / (a.stage + '.' + key + '.' + output_key + '.json')
        if a.operation == 'check':
            if path.is_symlink() or not path.is_file():
                return 1
            saved = json.loads(path.read_text())
            return 0 if (saved.get('schema') == SCHEMA and saved.get('inputs') == inputs
                         and saved.get('outputs') == observed and saved.get('qualified') is False) else 1
        directory.mkdir(mode=0o700, parents=True, exist_ok=True)
        if directory.is_symlink():
            raise ValueError('checkpoint directory must not be a symlink')
        record = dict(schema=SCHEMA, qualified=False, inputs=inputs, outputs=observed,
                      selected_product_revision=os.environ['MAIN_COMMIT'], recorded_at=time.time(),
                      observation=dict(input_read_bytes=input_inventory.read_bytes,
                                       output_read_bytes=output_inventory.read_bytes,
                                       elapsed_ns=time.monotonic_ns()-started))
        descriptor, temporary = tempfile.mkstemp(prefix='.pending-', dir=directory)
        try:
            with os.fdopen(descriptor, 'w') as stream:
                json.dump(record, stream, sort_keys=True)
                stream.flush()
                os.fsync(stream.fileno())
            try:
                os.link(temporary, path)
            except FileExistsError:
                if path.is_symlink():
                    raise ValueError('checkpoint file must not be a symlink')
                saved = json.loads(path.read_text())
                if saved.get('inputs') != inputs or saved.get('outputs') != observed:
                    raise ValueError('existing checkpoint differs')
        finally:
            os.unlink(temporary)
        print(label)
        return 0
    except (OSError, ValueError, KeyError) as exc:
        print('master-state: ' + str(exc), file=sys.stderr)
        return 1


if __name__ == '__main__':
    sys.exit(main())
