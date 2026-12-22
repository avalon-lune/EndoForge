# SPDX-License-Identifier: Apache-2.0
"""The supplied file set must match the manifest exactly."""
from hashlib import sha256
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest

from endoluminal.verify import check_files


class IntegrityTests(unittest.TestCase):
    def test_real_files(self):
        self.assertGreater(check_files(), 0)

    def test_small_manifest_and_faults(self):
        with TemporaryDirectory() as name:
            root = Path(name)
            manifest = root / "SHA256SUMS"
            data = root / "test.csv"
            data.write_bytes(b"sample")
            entry = sha256(data.read_bytes()).hexdigest() + "  test.csv\n"
            manifest.write_text(entry, encoding="ascii")
            self.assertEqual(check_files(root), 1)
            data.write_bytes(b"edited")
            with self.assertRaisesRegex(ValueError, "mismatch"):
                check_files(root)
            data.unlink()
            with self.assertRaisesRegex(ValueError, "missing"):
                check_files(root)
            data.write_bytes(b"sample")
            unexpected = root / "other"
            unexpected.touch()
            with self.assertRaisesRegex(ValueError, "Unexpected"):
                check_files(root)
            unexpected.unlink()
            for bad in ("", entry + entry, entry.replace("test.", "../test."), "bad"):
                manifest.write_text(bad, encoding="ascii")
                with self.assertRaises(ValueError):
                    check_files(root)
