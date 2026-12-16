#!/usr/bin/env python3
"""The parity gate refuses open capabilities and 'untested' hardware waivers."""
import importlib.util, json, unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location('parity', ROOT / 'scripts/feature-parity.py')
parity = importlib.util.module_from_spec(spec)
spec.loader.exec_module(parity)


class Parity(unittest.TestCase):
    def check(self, caps):
        return parity.problems({'capabilities': caps}, ROOT)

    def test_open_capability_is_refused(self):
        self.assertTrue(self.check([{'id': 'a', 'area': 'boot'}]))

    def test_untested_is_not_a_waiver(self):
        self.assertTrue(self.check([{'id': 'a', 'area': 'boot', 'waiver': 'Untested on hardware'}]))

    def test_hardware_waiver_needs_operator_decision(self):
        self.assertTrue(self.check([{'id': 'hw', 'area': 'hardware', 'waiver': 'no board available'}]))
        self.assertFalse(self.check([{'id': 'hw', 'area': 'hardware',
                                      'waiver': 'Dropped by operator decision 2026-12-11'}]))

    def test_result_must_exist(self):
        self.assertTrue(self.check([{'id': 'a', 'result': 'verification/does-not-exist.json'}]))
        self.assertFalse(self.check([{'id': 'a', 'result': 'VERSION'}]))

    def test_161_list_is_open_until_evidence_lands(self):
        doc = json.loads((ROOT / 'release/parity-1.5.1.json').read_text())
        found = parity.problems(doc, ROOT)
        self.assertTrue(any(line.startswith('hw.macbookpro16-1:') for line in found))
        self.assertFalse(any(line.startswith('live.desktop:') for line in found))


if __name__ == '__main__':
    unittest.main()
