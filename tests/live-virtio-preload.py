#!/usr/bin/env python3
"""Exercise the real image hook with package archives; native boot is separate."""
import io
import os
from pathlib import Path
import re
import subprocess
import sys
import tarfile
import tempfile
import unittest

HERE = Path(__file__).resolve().parents[1]
HOOK = re.search(r'^live_preload_virtio\(\) \{\n.*?^\}',
                 (HERE / 'live-post.sh').read_text(), re.M | re.S).group()
MODULES = ('dmabuf', 'linuxkpi_video', 'lindebugfs', 'drm', 'virtio_gpu_drm')


class Preload(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.base = Path(self.temp.name)
        self.root = self.base / 'world'
        self.share = self.root / 'usr/local/share/daemonarchy-installer'
        self.modules = self.root / 'boot/modules'
        self.modules.mkdir(parents=True)
        self.share.mkdir(parents=True)
        (self.share / 'repo/All').mkdir(parents=True)
        (self.share / 'ABI').write_text('FreeBSD:16:aarch64\n')
        (self.share / 'gpu-packages').write_text('drm-612-kmod 6.12.110_7\n')
        self.loader = self.root / 'boot/loader.conf'
        self.loader.write_text('autoboot_delay="10"\n')
        self.bin = self.base / 'bin'
        self.bin.mkdir()
        kldxref = self.bin / 'kldxref'
        kldxref.write_text('#!/bin/sh\nprintf hints >"$1/linker.hints"\n')
        kldxref.chmod(0o755)
        self.archive = self.share / 'repo/All/drm-612-kmod-6.12.110_7.pkg'
        self.package()

    def package(self, machine=183, missing='', duplicate='', invalid='', relative=False, base=()):
        self.payloads = {}
        self.base_modules = base
        self.kernel = self.root / 'boot/kernel'
        self.kernel.mkdir(exist_ok=True)
        with tarfile.open(self.archive, 'w') as archive:
            for module in (*MODULES, 'amdgpu', 'i915kms'):
                if module == missing:
                    continue
                data = bytearray(64)
                data[:7] = b'\x7fELF\x02\x01\x01'
                data[18:20] = machine.to_bytes(2, 'little')
                data.extend(module.encode())
                if module == invalid:
                    data[:4] = b'nope'
                self.payloads[module] = bytes(data)
                if module in base:
                    (self.kernel / (module + '.ko')).write_bytes(data)
                    continue
                name = ('' if relative else '/') + 'boot/modules/' + module + '.ko'
                for _ in range(2 if module == duplicate else 1):
                    info = tarfile.TarInfo(name)
                    info.size = len(data)
                    archive.addfile(info, io.BytesIO(data))

    def run_hook(self, success=True):
        env = dict(os.environ, LIVE_PRELOAD_PYTHON=sys.executable,
                   PATH=str(self.bin) + os.pathsep + os.environ['PATH'])
        result = subprocess.run(['sh', '-c', HOOK + '\nlive_preload_virtio "$1"',
                                 'preload-test', str(self.root)], env=env,
                                text=True, capture_output=True)
        if success:
            self.assertEqual(result.returncode, 0, result.stderr)
        else:
            self.assertNotEqual(result.returncode, 0, result.stdout)
            self.assertNotIn('virtio_gpu_drm_load', self.loader.read_text())
        return result

    def assert_staged(self):
        self.run_hook()
        self.assertEqual(sorted(p.name for p in self.modules.iterdir()),
                         sorted([m + '.ko' for m in MODULES if m not in self.base_modules] + ['linker.hints']))
        for module in MODULES:
            directory = self.kernel if module in self.base_modules else self.modules
            path = directory / (module + '.ko')
            self.assertEqual(path.read_bytes(), self.payloads[module])
            if module not in self.base_modules:
                self.assertEqual(path.stat().st_mode & 0o777, 0o555)
        self.assertIn('virtio_gpu_drm_load="YES"', self.loader.read_text())
        self.assertIn('autoboot_delay="10"', self.loader.read_text())

    def test_arm_exact_closure(self):
        self.assert_staged()

    def test_amd64_relative_members(self):
        (self.share / 'ABI').write_text('FreeBSD:16:amd64\n')
        self.package(machine=62, relative=True)
        self.assert_staged()

    def test_selected_kernel_dependencies(self):
        self.package(base=('linuxkpi_video', 'lindebugfs'))
        before = {p: (p.read_bytes(), p.stat().st_mode, p.stat().st_mtime_ns)
                  for p in self.kernel.iterdir()}
        self.assert_staged()
        self.assertEqual(before, {p: (p.read_bytes(), p.stat().st_mode, p.stat().st_mtime_ns)
                                  for p in self.kernel.iterdir()})

    def test_wrong_kernel_module_architecture(self):
        self.package(base=('linuxkpi_video', 'lindebugfs'))
        path = self.kernel / 'linuxkpi_video.ko'
        data = bytearray(path.read_bytes()); data[18:20] = (62).to_bytes(2, 'little')
        path.write_bytes(data)
        self.run_hook(False)

    def test_ambiguous_provider(self):
        (self.kernel / 'drm.ko').write_bytes(self.payloads['drm'])
        self.run_hook(False)

    def test_symlinked_kernel_module_refused(self):
        self.package(base=('linuxkpi_video', 'lindebugfs'))
        path = self.kernel / 'linuxkpi_video.ko'
        target = self.base / 'outside.ko'
        path.rename(target); path.symlink_to(target)
        self.run_hook(False)

    def test_missing_module(self):
        self.package(missing='dmabuf')
        self.run_hook(False)
        self.assertEqual(list(self.modules.iterdir()), [])

    def test_duplicate_module(self):
        self.package(duplicate='virtio_gpu_drm')
        self.run_hook(False)

    def test_wrong_machine(self):
        self.package(machine=62)
        self.run_hook(False)

    def test_invalid_elf(self):
        self.package(invalid='drm')
        self.run_hook(False)

    def test_duplicate_selection(self):
        (self.share / 'gpu-packages').write_text('drm-612-kmod 1\ndrm-612-kmod 2\n')
        self.run_hook(False)

    def test_existing_module_preserved(self):
        target = self.modules / 'virtio_gpu_drm.ko'
        target.write_bytes(b'preserve')
        self.run_hook(False)
        self.assertEqual(target.read_bytes(), b'preserve')

    def test_symlinked_modules_refused(self):
        self.modules.rmdir()
        target = self.base / 'outside'
        target.mkdir()
        self.modules.symlink_to(target, target_is_directory=True)
        self.run_hook(False)
        self.assertEqual(list(target.iterdir()), [])

    def test_symlinked_package_refused(self):
        target = self.base / 'original.pkg'
        self.archive.rename(target)
        self.archive.symlink_to(target)
        self.run_hook(False)


if __name__ == '__main__':
    unittest.main()
