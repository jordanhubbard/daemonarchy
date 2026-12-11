#!/usr/bin/env python3
"""The media-layout gate refuses the withdrawn 1.6.0 amd64 ESP and passes 1.5.1."""
import json, subprocess, sys, tempfile, unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
GATE = [sys.executable, str(ROOT / 'scripts/media-layout.py'), 'compare']
BASE = ROOT / 'release/media-baseline'
FIX = ROOT / 'tests/fixtures/media-layout'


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


if __name__ == '__main__':
    unittest.main()
