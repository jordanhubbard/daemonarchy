#!/usr/bin/env python3
"""Installer resolver invocation controls; the pkg spy does not solve a feed."""
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

HERE = Path(os.environ.get('DAEMONARCHY_TEST_SOURCE', Path(__file__).resolve().parents[1]))


class Resolution(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name)
        self.repo = self.root / 'input'
        (self.repo / 'All').mkdir(parents=True)
        self.bin = self.root / 'bin'
        self.bin.mkdir()
        self.log = self.root / 'calls.jsonl'
        self.env = dict(os.environ, PATH=str(self.bin) + os.pathsep + os.environ['PATH'],
                        RESOLUTION_LOG=str(self.log))
        self.env.pop('ABI', None)
        self.env.pop('ARCH', None)
        spy = self.bin / 'pkg'
        spy.write_text('#!' + sys.executable + '\n' + '''import json,os,sys
from pathlib import Path
a=sys.argv[1:]
row={'args':a}
for token in a:
 if token.startswith('REPOS_DIR='):
  row['repos']=(Path(token.split('=',1)[1])/'repos.conf').read_text()
with open(os.environ['RESOLUTION_LOG'],'a') as f:f.write(json.dumps(row)+'\\n')
if a[0]=='query':
 data=json.loads(Path(a[a.index('-F')+1]).read_text());fmt=a[-1]
 for key,name in [('%n','name'),('%v','version'),('%q','abi'),('%o','origin')]:fmt=fmt.replace(key,data[name])
 assert '%' not in fmt,fmt
 print(fmt)
elif 'update' in a:
 if os.environ.get('RESOLUTION_FAIL_UPDATE')=='1':
  print('catalogue unavailable');sys.exit(1)
elif 'install' in a:
 print('Number of packages to be installed: 9')
 print('fixture [Daemonarchy]')
elif a[0]!='repo':raise SystemExit('Unexpected pkg invocation: '+repr(a))
''')
        spy.chmod(0o755)

    def packages(self, arch='aarch64'):
        records = [('daemonarchy', '1.6', 'x11-wm/daemonarchy'),
                   ('hyprland', '0.55.1_4', 'x11-wm/hyprland'),
                   ('aquamarine', '0.15.1', 'x11-toolkits/aquamarine'),
                   ('drm-612-kmod', '6.12.110.1600032', 'graphics/drm-612-kmod'),
                   ('gpu-firmware-kmod', '20260519', 'graphics/gpu-firmware-kmod'),
                   ('gpu-firmware-amd-kmod-navi14', '20260519', 'graphics/gpu-firmware-amd-kmod'),
                   ('nvidia-driver', '620.73.04', 'x11/nvidia-driver'),
                   ('nvidia-kmod', '620.73.04', 'x11/nvidia-kmod'),
                   ('nvidia-drm-612-kmod', '620.73.04', 'graphics/nvidia-drm-612-kmod'),
                   ('linux-nvidia-libs', '620.73.04', 'x11/linux-nvidia-libs')]
        for name, version, origin in records:
            (self.repo / 'All' / (name + '-' + version + '.pkg')).write_text(json.dumps(
                dict(name=name, version=version, origin=origin, abi='FreeBSD:16:' + arch)))

    def run_resolver(self, arch, profile='all', abi=None):
        env = dict(self.env, ARCH=arch)
        if abi is not None:
            env['ABI'] = abi
        return subprocess.run(['bash', str(HERE / 'scripts/check-install-resolution.sh'),
                               str(self.repo), str(self.root / 'app'),
                               str(self.root / 'closure'), profile], env=env,
                              capture_output=True, text=True, timeout=30)

    def calls(self):
        return [json.loads(x) for x in self.log.read_text().splitlines()] if self.log.exists() else []

    def test_arm_abi_browser_and_exact_desktop_pair(self):
        self.packages()
        result = self.run_resolver('aarch64')
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        installs = [x for x in self.calls() if 'install' in x['args']]
        self.assertTrue(installs)
        for row in installs:
            self.assertIn('ABI=FreeBSD:16:aarch64', row['args'])
            self.assertIn('epiphany', row['args'])
            self.assertNotIn('chromium', row['args'])
            self.assertFalse(any(x.startswith(('nvidia-', 'linux-nvidia', 'if_brcmfmac')) for x in row['args']))
            self.assertIn('hyprland-0.55.1_4', row['args'])
            self.assertIn('aquamarine-0.15.1', row['args'])
            self.assertNotIn('pkg.FreeBSD.org', row['repos'])

    def test_unknown_profile_refused_before_pkg(self):
        self.packages()
        self.assertNotEqual(self.run_resolver('aarch64', 'typo').returncode, 0)
        self.assertEqual(self.calls(), [])

    def test_foreign_hardware_profile_refused_before_pkg(self):
        self.packages()
        self.assertNotEqual(self.run_resolver('aarch64', 'msi').returncode, 0)
        self.assertEqual(self.calls(), [])

    def test_conflicting_abi_refused_before_pkg(self):
        self.packages()
        self.assertNotEqual(self.run_resolver('aarch64', abi='FreeBSD:16:amd64').returncode, 0)
        self.assertEqual(self.calls(), [])

    def test_missing_desktop_pair_refused(self):
        self.packages()
        (self.repo / 'All/aquamarine-0.15.1.pkg').unlink()
        self.assertNotEqual(self.run_resolver('aarch64').returncode, 0)
        self.assertFalse(any('install' in x['args'] for x in self.calls()))

    def test_catalogue_failure_is_not_a_resolution_pass(self):
        self.packages()
        self.env['RESOLUTION_FAIL_UPDATE'] = '1'
        self.assertNotEqual(self.run_resolver('aarch64').returncode, 0)
        self.assertFalse(any('install' in x['args'] for x in self.calls()))

    def test_amd64_profiles_preserved(self):
        self.packages('amd64')
        result = self.run_resolver('amd64')
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        rows = [x['args'] for x in self.calls() if 'install' in x['args']]
        self.assertEqual(len(rows), 2)
        for args in rows:
            self.assertIn('chromium', args)
            self.assertNotIn('epiphany', args)
            self.assertIn('ABI=FreeBSD:16:amd64', args)
        self.assertTrue(any('nvidia-driver-620.73.04' in x for x in rows))
        self.assertTrue(any('if_brcmfmac-kmod' in x for x in rows))

    def test_master_passes_configured_architecture_and_abi(self):
        env = dict(self.env, WORK=str(self.root / 'master'), ARCH='aarch64',
                   RELEASE='1.6.0', MAIN_COMMIT='0123456789abcdef' * 2 + '01234567',
                   ABI='FreeBSD:16:aarch64')
        r = subprocess.run(['bash', str(HERE / 'scripts/master-release.sh'), '--dry-run', 'resolve'],
                           env=env, capture_output=True, text=True, timeout=30)
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
        self.assertIn('ARCH=aarch64', r.stdout)
        self.assertIn('ABI=FreeBSD:16:aarch64', r.stdout)
        self.assertFalse((self.root / 'master').exists())


if __name__ == '__main__':
    unittest.main()
