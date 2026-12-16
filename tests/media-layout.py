#!/usr/bin/env python3
"""The media-layout gate refuses the withdrawn 1.6.0 amd64 ESP and passes 1.5.1.

The aarch64 release also requires the Raspberry Pi 4 firmware ESP
(--require-pi4-esp). A real 16 MiB FAT16 ESP, written with mtools the way
make-efi-iso.sh lays it out (GPT entry 1 at LBA 80), passes the 1.5.1 baseline.
The separate Raspberry Pi 5 image requires the pinned rpi5-uefi files under
their upstream names and no Pi 4 files (--require-pi5-esp). Set
DAEMONARCHY_PI5_FIRMWARE_ZIP to write a real Pi 5 ESP from the pinned ZIP.
"""
import importlib.util, json, os, shutil, zipfile, struct, subprocess, sys, tempfile, unittest, uuid
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
GATE = [sys.executable, str(ROOT / 'scripts/media-layout.py'), 'compare']
BASE = ROOT / 'release/media-baseline'
FIX = ROOT / 'tests/fixtures/media-layout'
_spec = importlib.util.spec_from_file_location('media_layout', ROOT / 'scripts/media-layout.py')
LAYOUT = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(LAYOUT)


def run(*args):
    return subprocess.run([*GATE, *map(str, args)], capture_output=True, text=True)


class MediaLayout(unittest.TestCase):
    def test_baselines_pass_against_themselves(self):
        for arch in ('amd64', 'aarch64'):
            base = BASE / f'daemonarchy-1.5.1-{arch}.json'
            self.assertEqual(run(base, base).returncode, 0, arch)

    def test_baseline_records_every_amd64_boot_path(self):
        m = json.loads((BASE / 'daemonarchy-1.5.1-amd64.json').read_text())
        self.assertEqual(m['boot_paths'],
                         ['el-torito-bios', 'el-torito-efi', 'gpt-efi', 'gpt-freebsd-boot'])

    def test_withdrawn_160_amd64_esp_is_refused(self):
        r = run(BASE / 'daemonarchy-1.5.1-amd64.json', FIX / 'daemonarchy-1.6.0-amd64.json')
        self.assertEqual(r.returncode, 1)
        self.assertIn('esp.bytes', r.stdout)
        self.assertIn('FAT16 to FAT12', r.stdout)

    def test_lost_boot_path_and_file_are_refused(self):
        m = json.loads((BASE / 'daemonarchy-1.5.1-amd64.json').read_text())
        m['boot_paths'].remove('el-torito-bios')
        for esp in m['esps']:
            esp['files'] = {}
        with tempfile.NamedTemporaryFile('w', suffix='.json') as cand:
            json.dump(m, cand)
            cand.flush()
            r = run(BASE / 'daemonarchy-1.5.1-amd64.json', cand.name)
        self.assertEqual(r.returncode, 1)
        self.assertIn('boot_path.el-torito-bios', r.stdout)
        self.assertIn('esp.file.EFI/BOOT/BOOTX64.EFI', r.stdout)

    def test_waiver_needs_a_reason_and_only_covers_named_fields(self):
        base, cand = BASE / 'daemonarchy-1.5.1-amd64.json', FIX / 'daemonarchy-1.6.0-amd64.json'
        with tempfile.NamedTemporaryFile('w', suffix='.json') as w:
            json.dump({'waive': {'esp.bytes': ''}}, w)
            w.flush()
            self.assertNotEqual(run(base, cand, '--waivers', w.name).returncode, 0)
        with tempfile.NamedTemporaryFile('w', suffix='.json') as w:
            json.dump({'waive': {'esp.bytes': 'test'}}, w)
            w.flush()
            r = run(base, cand, '--waivers', w.name)
        self.assertEqual(r.returncode, 1)  # esp.fat_type is still unwaived
        self.assertIn('WAIVED esp.bytes', r.stdout)


PI4_FILES = {'RPI_EFI.fd': b'fd', 'config.txt': b'armstub=RPI_EFI.fd\n', 'start4.elf': b'elf',
             'fixup4.dat': b'dat', 'bcm2711-rpi-4-b.dtb': b'dtb',
             'overlays/upstream-pi4.dtbo': b'dtbo', 'EFI/BOOT/BOOTAA64.EFI': b'MZ loader'}


def esp_image(path: Path, kib: int, files: dict) -> None:
    """A GPT disk image whose entry 1 is a FAT ESP at LBA 80, as make-efi-iso.sh writes."""
    with tempfile.TemporaryDirectory() as tmp:
        fat, tree = Path(tmp) / 'esp.fat', Path(tmp) / 'tree'
        subprocess.run(['mkfs.fat', '-C', '-s', '1', '-n', 'EFISYS', str(fat), str(kib)],
                       check=True, capture_output=True)
        for name, data in files.items():
            (tree / name).parent.mkdir(parents=True, exist_ok=True)
            (tree / name).write_bytes(data)
        subprocess.run(['mcopy', '-s', '-i', str(fat), *map(str, tree.iterdir()), '::/'], check=True)
        body = fat.read_bytes()
    sectors = len(body) // 512
    entry = uuid.UUID('c12a7328-f81f-11d2-ba4b-00a0c93ec93b').bytes_le + b'\1' * 16
    entry += struct.pack('<QQQ', 80, 80 + sectors - 1, 0) + b'\0' * 72
    header = b'EFI PART' + b'\0' * 64 + struct.pack('<QII', 2, 128, 128)
    image = bytearray(512 * (80 + sectors))
    image[446 + 4] = 0xEE
    image[510:512] = b'\x55\xaa'
    image[512:512 + len(header)] = header
    image[1024:1024 + len(entry)] = entry
    image[80 * 512:] = body
    # ISO 9660 descriptors and an El Torito EFI entry naming the same ESP.
    image[16 * 2048:16 * 2048 + 6] = b'\x01CD001'
    boot = b'\x00CD001\x01' + b'EL TORITO SPECIFICATION'
    image[17 * 2048:17 * 2048 + len(boot)] = boot
    image[17 * 2048 + 0x47:17 * 2048 + 0x4b] = struct.pack('<I', 19)
    image[18 * 2048:18 * 2048 + 6] = b'\xffCD001'
    catalogue = 19 * 2048
    image[catalogue:catalogue + 2] = b'\x01\xef'
    image[catalogue + 32] = 0x88
    image[catalogue + 38:catalogue + 40] = struct.pack('<H', sectors)
    path.write_bytes(bytes(image))


class Pi4Esp(unittest.TestCase):
    BASE = BASE / 'daemonarchy-1.5.1-aarch64.json'

    def test_generic_aarch64_esp_lacks_the_pi4_firmware(self):
        r = run(self.BASE, FIX / 'daemonarchy-1.6.0-aarch64.json', '--require-pi4-esp')
        self.assertEqual(r.returncode, 1)
        self.assertIn('REQUIRED pi4.esp.fat_type', r.stdout)
        self.assertIn('REQUIRED pi4.esp.file.START4.ELF', r.stdout)
        self.assertNotIn('REGRESSION', r.stdout)   # nothing regressed against 1.5.1
        self.assertEqual(run(self.BASE, FIX / 'daemonarchy-1.6.0-aarch64.json').returncode, 0)

    def test_pi4_requirement_cannot_be_waived(self):
        with tempfile.NamedTemporaryFile('w', suffix='.json') as w:
            json.dump({'waive': {'pi4.esp.fat_type': 'test', 'pi4.esp.file.START4.ELF': 'test'}}, w)
            w.flush()
            r = run(self.BASE, FIX / 'daemonarchy-1.6.0-aarch64.json', '--waivers', w.name,
                    '--require-pi4-esp')
        self.assertEqual(r.returncode, 1)

    @unittest.skipUnless(all(shutil.which(t) for t in ('mkfs.fat', 'mcopy', 'mdir', 'mtype')),
                         'mtools and mkfs.fat required')
    def test_real_16mib_pi4_esp_passes_the_151_baseline(self):
        with tempfile.TemporaryDirectory() as tmp:
            image, out = Path(tmp) / 'pi4.img', Path(tmp) / 'layout.json'
            esp_image(image, 16384, PI4_FILES)
            subprocess.run([sys.executable, str(ROOT / 'scripts/media-layout.py'), 'manifest',
                            str(image), '--out', str(out)], check=True)
            m = json.loads(out.read_text())
            esp = m['esps'][0]
            self.assertEqual((esp['index'], esp['bytes'], esp['fat_type']), (1, 16 * 1024 * 1024, 'FAT16'))
            self.assertIn('BCM2711-RPI-4-B.DTB', esp['files'])   # long file name preserved
            r = run(self.BASE, out, '--require-pi4-esp')
            self.assertEqual(r.returncode, 0, r.stdout)
            self.assertIn('Raspberry Pi 4', r.stdout)
            # One missing firmware file fails, without any baseline regression.
            esp_image(image, 16384, {k: v for k, v in PI4_FILES.items() if k != 'start4.elf'})
            subprocess.run([sys.executable, str(ROOT / 'scripts/media-layout.py'), 'manifest',
                            str(image), '--out', str(out)], check=True)
            r = run(self.BASE, out, '--require-pi4-esp')
            self.assertEqual(r.returncode, 1)
            self.assertIn('REQUIRED pi4.esp.file.START4.ELF', r.stdout)


PI5_LONG_NAMES = {'RPI_EFI.FD': 'RPI_EFI.fd', 'CONFIG.TXT': 'config.txt',
                  'BCM2712-RPI-5-B.DTB': 'bcm2712-rpi-5-b.dtb'}


def pi5_candidate(files=None, fat_type='FAT16', size=16 * 1024 * 1024) -> dict:
    """A Pi 5 image manifest: the 1.5.1 aarch64 layout with a 16 MiB ESP and these files."""
    m = json.loads((BASE / 'daemonarchy-1.5.1-aarch64.json').read_text())
    esp = m['esps'][0]
    pinned = {name: {'bytes': 1, 'sha256': sha} for name, sha in LAYOUT.PI5_ESP_FILES.items()}
    esp.update(bytes=size, fat_type=fat_type,
               files={**esp['files'], **pinned} if files is None else files)
    return m


def gate(candidate: dict, *extra):
    with tempfile.NamedTemporaryFile('w', suffix='.json') as cand:
        json.dump(candidate, cand)
        cand.flush()
        return run(Pi5Esp.BASE, cand.name, *extra)


class Pi5Esp(unittest.TestCase):
    """The Pi 5 image has no 1.5.1 counterpart; the 1.5.1 aarch64 baseline is its generic floor."""
    BASE = BASE / 'daemonarchy-1.5.1-aarch64.json'

    def test_pinned_pi5_esp_passes(self):
        r = gate(pi5_candidate(), '--require-pi5-esp')
        self.assertEqual(r.returncode, 0, r.stdout)
        self.assertIn('Raspberry Pi 5', r.stdout)
        # The Pi 4 requirement does not accept the Pi 5 ESP, and the two flags are exclusive.
        self.assertIn('REQUIRED pi4.esp.file.START4.ELF', gate(pi5_candidate(), '--require-pi4-esp').stdout)
        self.assertEqual(gate(pi5_candidate(), '--require-pi4-esp', '--require-pi5-esp').returncode, 2)

    def test_generic_aarch64_esp_lacks_the_pi5_firmware(self):
        r = run(self.BASE, FIX / 'daemonarchy-1.6.0-aarch64.json', '--require-pi5-esp')
        self.assertEqual(r.returncode, 1)
        self.assertIn('REQUIRED pi5.esp.fat_type', r.stdout)
        self.assertIn('REQUIRED pi5.esp.file.RPI_EFI.FD', r.stdout)
        self.assertNotIn('REGRESSION', r.stdout)

    def test_changed_renamed_or_mixed_files_are_refused(self):
        m = pi5_candidate()
        m['esps'][0]['files']['RPI_EFI.FD']['sha256'] = '0' * 64   # e.g. variables written back by a boot
        self.assertIn('REQUIRED pi5.esp.sha256.RPI_EFI.FD', gate(m, '--require-pi5-esp').stdout)
        m = pi5_candidate()
        m['esps'][0]['files']['RPI5_EFI.FD'] = m['esps'][0]['files'].pop('RPI_EFI.FD')
        self.assertIn('REQUIRED pi5.esp.file.RPI_EFI.FD', gate(m, '--require-pi5-esp').stdout)
        m = pi5_candidate()
        m['esps'][0]['files']['START4.ELF'] = {'bytes': 1, 'sha256': '1' * 64}
        r = gate(m, '--require-pi5-esp')
        self.assertEqual(r.returncode, 1)
        self.assertIn('REQUIRED pi5.esp.foreign.START4.ELF', r.stdout)
        m = pi5_candidate()
        del m['esps'][0]['files']['EFI/BOOT/BOOTAA64.EFI']
        r = gate(m, '--require-pi5-esp')
        self.assertIn('REQUIRED pi5.esp.file.EFI/BOOT/BOOTAA64.EFI', r.stdout)
        self.assertIn('REGRESSION esp.file.EFI/BOOT/BOOTAA64.EFI', r.stdout)

    def test_pi5_requirement_cannot_be_waived(self):
        m = pi5_candidate(fat_type='FAT12', size=16 * 1024 * 1024)
        with tempfile.NamedTemporaryFile('w', suffix='.json') as w:
            json.dump({'waive': {'pi5.esp.fat_type': 'test'}}, w)
            w.flush()
            self.assertEqual(gate(m, '--waivers', w.name, '--require-pi5-esp').returncode, 1)

    @unittest.skipUnless(all(shutil.which(t) for t in ('mkfs.fat', 'mcopy', 'mdir', 'mtype')),
                         'mtools and mkfs.fat required')
    def test_real_16mib_pi5_esp(self):
        firmware = os.environ.get('DAEMONARCHY_PI5_FIRMWARE_ZIP')
        if firmware:
            with zipfile.ZipFile(firmware) as archive:
                files = {name: archive.read(name) for name in archive.namelist()}
        else:   # stand-ins: the layout passes, the pinned digests do not
            files = {name: name.encode() for name in PI5_LONG_NAMES.values()}
        files['EFI/BOOT/BOOTAA64.EFI'] = b'MZ loader'
        with tempfile.TemporaryDirectory() as tmp:
            image, out = Path(tmp) / 'pi5.img', Path(tmp) / 'layout.json'
            esp_image(image, 16384, files)
            subprocess.run([sys.executable, str(ROOT / 'scripts/media-layout.py'), 'manifest',
                            str(image), '--out', str(out)], check=True)
            esp = json.loads(out.read_text())['esps'][0]
            self.assertEqual((esp['bytes'], esp['fat_type']), (16 * 1024 * 1024, 'FAT16'))
            self.assertLessEqual(set(PI5_LONG_NAMES), set(esp['files']))   # long names preserved
            r = run(self.BASE, out, '--require-pi5-esp')
            self.assertNotIn('REGRESSION', r.stdout)
            if firmware:
                self.assertEqual(r.returncode, 0, r.stdout)
            else:
                self.assertEqual(r.returncode, 1)
                self.assertIn('REQUIRED pi5.esp.sha256.RPI_EFI.FD', r.stdout)
                self.assertNotIn('pi5.esp.file.', r.stdout)


if __name__ == '__main__':
    unittest.main()
