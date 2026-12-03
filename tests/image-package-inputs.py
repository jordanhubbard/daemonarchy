#!/usr/bin/env python3
"""Construction-root and actual ISO collector controls; no native pkg claim."""
from pathlib import Path
import os
import re
import shlex
import subprocess
import tempfile
import unittest

HERE = Path(__file__).resolve().parents[1]


def roots(arch):
    return subprocess.check_output(
        ['sh', str(HERE / 'scripts/image-build-origins.sh'), arch], text=True
    ).splitlines()


class ImagePackageInputs(unittest.TestCase):
    def test_complete_consumers_and_architecture(self):
        installer = (HERE / 'overlay/usr/local/libexec/daemonarchy-installer/install').read_text()
        line = next(line for line in installer.splitlines() if line.startswith('packages=('))
        fixed_names = shlex.split(line[len('packages=('):].split('"${', 1)[0])
        self.assertTrue(fixed_names)
        for arch, browser in [('amd64', 'www/chromium'), ('aarch64', 'www/epiphany')]:
            with self.subTest(arch=arch):
                selected = roots(arch)
                self.assertEqual(selected, sorted(set(selected)))
                declarations = subprocess.check_output(
                    ['sh', '-c', '. "$1"; printf "%s\\n" $ISO_ORIGINS $LIVE_ORIGINS',
                     'declared-origins', str(HERE / 'origins.sh')], text=True).splitlines()
                excluded = subprocess.check_output(
                    ['sh', '-c', '. "$1"; printf "%s\\n" $ISO_ORIGINS_AMD64_ONLY',
                     'declared-origins', str(HERE / 'origins.sh')], text=True).splitlines()
                required = set(declarations) - (set(excluded) if arch == 'aarch64' else set())
                self.assertTrue(required <= set(selected))
                names = {origin.split('/')[-1].split('@')[0] for origin in selected}
                self.assertTrue(set(fixed_names) <= names)
                self.assertIn(browser, selected)
                self.assertIn('graphics/mesa-dri', selected)
                self.assertIn('graphics/vulkan-loader', selected)
                self.assertIn('x11-wm/hyprland', selected)
                self.assertIn('x11-toolkits/aquamarine', selected)
                self.assertIn('databases/py-sqlite3@py312', selected)
                self.assertIn('graphics/drm-612-kmod', selected)
                self.assertTrue(all(re.fullmatch(r'[\w+.-]+/[\w+.-]+(?:@[\w+.-]+)?', x) for x in selected))
        self.assertIn('x11-servers/xwayland', roots('amd64'))
        self.assertNotIn('x11-servers/xwayland', roots('aarch64'))
        self.assertNotIn('www/chromium', roots('aarch64'))
        self.assertNotIn('www/epiphany', roots('amd64'))
        for origin in ['net/if_brcmfmac-kmod', 'x11/nvidia-driver', 'x11/nvidia-kmod',
                       'graphics/nvidia-drm-612-kmod', 'x11/linux-nvidia-libs']:
            self.assertIn(origin, roots('amd64'))
            self.assertNotIn(origin, roots('aarch64'))

    def test_unknown_architecture_refused_without_output(self):
        r = subprocess.run(['sh', str(HERE / 'scripts/image-build-origins.sh'), 'arm64'],
                           capture_output=True, text=True)
        self.assertNotEqual(r.returncode, 0)
        self.assertEqual(r.stdout, '')

    def collector_fixture(self, arch, missing=False, foreign=False):
        with tempfile.TemporaryDirectory(prefix='image packages ') as directory:
            work = Path(directory)
            source = work / 'input/All'
            source.mkdir(parents=True)
            bindir = work / 'bin'
            bindir.mkdir()
            stub = bindir / 'pkg'
            stub.write_text('''#!/bin/sh
set -eu
[ "$#" = 4 ] && [ "$1" = query ] && [ "$2" = -F ]
read -r origin name version abi <"$3"
case "$4" in
  %o) printf '%s\\n' "$origin" ;;
  '%n %v %q') printf '%s %s %s\\n' "$name" "$version" "$abi" ;;
  *) exit 1 ;;
esac
''')
            stub.chmod(0o755)
            abi = 'FreeBSD:16:' + arch
            records = [
                ('x11-wm/hyprland', 'hyprland', '0.56.2_3', abi),
                ('x11-toolkits/aquamarine', 'aquamarine', '0.15.1_4',
                 'FreeBSD:16:amd64' if foreign else abi),
                ('x11/hyprland-preview-share-picker', 'hyprland-preview-share-picker', '0.2.1', abi),
                ('graphics/gpu-firmware-amd-kmod', 'gpu-firmware-amd-kmod-navi14', '1', abi),
                ('net/wifi-firmware-kmod', 'wifi-firmware-kmod', '1', abi),
                ('net/wifi-firmware-example-kmod', 'wifi-firmware-example-kmod', '1', abi),
                ('local/apple-board-fixture', 'apple-board-fixture', '1', abi),
                ('www/epiphany', 'epiphany', '49', abi),
            ]
            for origin, name, version, package_abi in records:
                if missing and name == 'aquamarine':
                    continue
                (source / f'{name}-{version}.pkg').write_text(
                    f'{origin} {name} {version} {package_abi}\n')
            output = work / 'output'
            r = subprocess.run(['bash', str(HERE / 'scripts/collect-iso-packages.sh'),
                                str(source.parent), str(output), abi], capture_output=True,
                               text=True, env={**os.environ, 'PATH': str(bindir) + ':' + os.environ['PATH']})
            if missing or foreign:
                self.assertNotEqual(r.returncode, 0, r.stdout + r.stderr)
            else:
                self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
                self.assertTrue((output / 'All/hyprland-0.56.2_3.pkg').is_file())
                self.assertTrue((output / 'All/aquamarine-0.15.1_4.pkg').is_file())
                self.assertTrue((output / 'All/gpu-firmware-amd-kmod-navi14-1.pkg').is_file())
                self.assertTrue((output / 'All/wifi-firmware-kmod-1.pkg').is_file())
                self.assertTrue((output / 'All/wifi-firmware-example-kmod-1.pkg').is_file())
                self.assertFalse((output / 'All/apple-board-fixture-1.pkg').exists())
                self.assertFalse((output / 'All/epiphany-49.pkg').exists())
                before = (output / 'All/hyprland-0.56.2_3.pkg').read_bytes()
                repeated = subprocess.run(['bash', str(HERE / 'scripts/collect-iso-packages.sh'),
                                           str(source.parent), str(output), abi], capture_output=True,
                                          env={**os.environ, 'PATH': str(bindir) + ':' + os.environ['PATH']})
                self.assertNotEqual(repeated.returncode, 0)
                self.assertEqual((output / 'All/hyprland-0.56.2_3.pkg').read_bytes(), before)

    def test_collector_retains_desktop_pair(self):
        for arch in ['amd64', 'aarch64']:
            with self.subTest(arch=arch):
                self.collector_fixture(arch)

    def test_collector_refuses_missing_pair(self):
        self.collector_fixture('aarch64', missing=True)

    def test_collector_refuses_foreign_pair(self):
        self.collector_fixture('aarch64', foreign=True)

    def test_mastering_admits_pair_before_catalogue(self):
        script = (HERE / 'build-iso.sh').read_text()
        self.assertLess(script.index('scripts/collect-iso-packages.sh'),
                        script.index('pkg repo -q "$share/repo"'))


if __name__ == '__main__':
    unittest.main()
