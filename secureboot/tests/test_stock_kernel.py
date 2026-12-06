"""Frozen kernel identity and legacy source-stamp refusal controls."""
import hashlib
import importlib.util
import json
from pathlib import Path
import tempfile
import unittest


ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location("stock_kernel", ROOT / "verify-stock-kernel.py")
stock = importlib.util.module_from_spec(spec)
spec.loader.exec_module(stock)
SOURCE = "6cbe1e6a71567c05f7ec119775a60a51a9968f18"
LEGACY = "cb38d6498a24606aba3b3ca22fceedc61b31f9bf"


class StockKernel(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.kernel = Path(self.temp.name) / "kernel"

    def test_frozen_identity_does_not_require_vcs_text(self):
        body = b"native snapshot kernel without a Git stamp"
        self.kernel.write_bytes(body)
        result = stock.verify(self.kernel, SOURCE, {SOURCE: hashlib.sha256(body).hexdigest()})
        self.assertEqual(result["verification_method"], "frozen-native-kernel-sha256")
        self.assertFalse(result["source_stamp_present"])

    def test_wrong_frozen_kernel_refuses_even_with_matching_source_text(self):
        self.kernel.write_bytes(b"changed kernel " + SOURCE[:12].encode())
        with self.assertRaisesRegex(ValueError, "frozen native source artifact"):
            stock.verify(self.kernel, SOURCE, {SOURCE: hashlib.sha256(b"original kernel").hexdigest()})
        with self.assertRaisesRegex(ValueError, "frozen native source artifact"):
            stock.verify(self.kernel, SOURCE)

    def test_legacy_stamp_still_required_including_across_read_boundary(self):
        self.kernel.write_bytes(b"x" * (stock.CHUNK - 5) + LEGACY[:12].encode())
        self.assertEqual(stock.verify(self.kernel, LEGACY)["verification_method"],
                         "embedded-source-abbreviation")
        self.kernel.write_bytes(b"wrong kernel")
        with self.assertRaisesRegex(ValueError, "qualified source snapshot"):
            stock.verify(self.kernel, LEGACY)

    def test_invalid_source_and_nonregular_inputs_refuse(self):
        self.kernel.write_bytes(LEGACY[:12].encode())
        for source in ("", LEGACY[:12], "x" * 40):
            with self.subTest(source=source), self.assertRaisesRegex(ValueError, "exact source"):
                stock.verify(self.kernel, source)
        link = self.kernel.with_name("link")
        link.symlink_to(self.kernel)
        for path in (link, self.kernel.parent):
            with self.subTest(path=path), self.assertRaisesRegex(ValueError, "bounded regular"):
                stock.verify(path, LEGACY)

    def test_empty_and_oversized_files_refuse_before_reading(self):
        self.kernel.touch()
        with self.assertRaisesRegex(ValueError, "bounded regular"):
            stock.verify(self.kernel, LEGACY)
        with self.kernel.open("wb") as stream:
            stream.truncate(stock.MAX_KERNEL + 1)
        with self.assertRaisesRegex(ValueError, "bounded regular"):
            stock.verify(self.kernel, LEGACY)

    def test_default_pin_matches_retained_native_source_evidence(self):
        record = json.loads((ROOT.parent / "verification/stock-kernel-current6cbe-revisioned-binding-20261206.json").read_text())
        self.assertEqual(record["source_commit"], SOURCE)
        self.assertEqual(stock.FROZEN_STOCK_KERNELS[SOURCE], record["stock_kernel_SHA256"])


if __name__ == "__main__":
    unittest.main()
