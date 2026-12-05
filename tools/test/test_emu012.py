#!/usr/bin/env python3
"""Safety and acceptance checks for the emulator-only adapter."""

import importlib.machinery
import importlib.util
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
l = importlib.machinery.SourceFileLoader(
    "emu012_test_target", str(ROOT / "tools/emu012")
)
s = importlib.util.spec_from_loader(l.name, l)
m = importlib.util.module_from_spec(s)
l.exec_module(m)
parser = m.r.module(m.BASE / "wt/device-loop/tools/device-loop", "emu012_test_parser")


class AdapterTests(unittest.TestCase):
    def test_private_prose_is_dropped(self):
        for value in (
            "serverUrl=https://private.invalid/signed?token=secret",
            "username=private-name password=secret",
            "bare-private-name",
            "authurl=https://private.invalid/login",
        ):
            safe = m.sanitize("[123] " + value, parser)
            for secret in ("private.invalid", "private-name", "secret"):
                self.assertNotIn(secret, safe)

    def test_import_projection_is_idempotent(self):
        line = "[123] [INF] [BSA] BookOrbit import: imported"
        safe = m.sanitize(line, parser)
        self.assertEqual("[123] [IMPORT] BookOrbit imported", safe)
        self.assertEqual(safe, m.sanitize(safe, parser))

    def test_only_known_import_outcomes_survive(self):
        self.assertNotIn(
            "private-name",
            m.sanitize("[123] [BSA] BookOrbit import: private-name", parser),
        )

    def test_errors_keep_static_template_only(self):
        safe = m.sanitize("[123] [ERR] [BSP] Publication candidate open failed", parser)
        self.assertIn("[ERR]", safe)
        self.assertIn("Publication candidate open failed", safe)

    def test_canonical_state_is_refused(self):
        from argparse import Namespace

        for path in (m.BASE / "emu", m.BASE / "emu/snapshots/x4pro/signed-in"):
            with self.assertRaises(m.r.LoopFailure):
                m.r.require_disposable_state(Namespace(state=path.resolve()))

    def test_missing_visual_evidence_fails(self):
        with tempfile.TemporaryDirectory() as d:
            result = m.ocr_checks(Path(d), "x3")
            self.assertTrue(result)
            self.assertFalse(any(row["ok"] for row in result.values()))

    def test_home_continue_reading_is_not_book_detail(self):
        from unittest.mock import patch

        with tempfile.TemporaryDirectory() as d:
            (Path(d) / "book-detail.png").touch()
            with patch.object(
                m, "ocr", return_value="Home\nContinue Reading\nNo books in this list"
            ):
                result = m.ocr_checks(Path(d), "x3")
            self.assertFalse(result["book-detail"]["ok"])

    def test_mismatched_elf_is_rejected_before_memory_inspection(self):
        with tempfile.TemporaryDirectory() as d:
            binary = Path(d) / "firmware.bin"
            binary.write_bytes(bytes(256))
            binary.with_suffix(".elf").write_bytes(b"different-build")
            with self.assertRaises(ValueError):
                m.progress_address(binary)

    def test_numeric_settled_marker_is_idempotent(self):
        safe = m.sanitize(
            "[99] [INF] [BSS] Library sync settled: result=3 catalog=0", parser
        )
        self.assertEqual("[99] [SYNC] result=3 catalog=0", safe)
        self.assertEqual(safe, m.sanitize(safe, parser))


if __name__ == "__main__":
    unittest.main()
