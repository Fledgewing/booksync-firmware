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
    def test_missing_binary_fails_before_scenario_setup(self):
        from types import SimpleNamespace

        with tempfile.TemporaryDirectory() as temporary:
            path = Path(temporary)
            args = SimpleNamespace(binary=path / "absent.bin", device="x4pro")
            with self.assertRaisesRegex(ValueError, "firmware binary absent"):
                m.run_all(args, path / "captures", path / "state")
            self.assertEqual(list(path.iterdir()), [])

    def test_transport_counters_keep_numbers_only(self):
        line = "[TAILNET-RATE] " + " ".join(str(n) for n in range(11))
        self.assertEqual(line, m.sanitize(line, parser))
        self.assertNotIn("private-name", m.sanitize(line + " private-name", parser))
        for code in range(11, 24):
            line = "[TAILNET-EVENT] " + str(code) + " 123"
            self.assertEqual(line, m.sanitize(line, parser))
        line = "[TAILNET-FAULT] 2 64 123"
        self.assertEqual(line, m.sanitize(line, parser))
        self.assertNotIn("private-name", m.sanitize(line + " private-name", parser))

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

    def test_tcp_failure_keeps_only_fixed_reason(self):
        for label in ("auto", "tls1.2"):
            safe = m.sanitize(
                "[12] [SecureClient] TCP connect failed (" + label + ")", parser
            )
            self.assertEqual("[12] [TRANSPORT] tcp-connect-failed", safe)
            self.assertEqual(safe, m.sanitize(safe, parser))
        self.assertNotIn(
            "private-name",
            m.sanitize("[SecureClient] TCP connect failed (private-name)", parser),
        )

    def test_tls_read_failure_keeps_only_numeric_code_and_heap(self):
        safe = m.sanitize(
            "[12] [SecureClient] read failed: -308, free heap 99999, max block 44444",
            parser,
        )
        self.assertEqual("[12] [TRANSPORT] tls-read-failed -308 99999 44444", safe)
        self.assertEqual(safe, m.sanitize(safe, parser))
        self.assertNotIn(
            "private-name",
            m.sanitize("[SecureClient] read failed: private-name", parser),
        )

    def test_failed_step_unknown_clock_does_not_mask_original_error(self):
        self.assertEqual(
            m.elapsed_guest([{"guest_ms": None}, {"guest_ms": 1234}, {"ok": False}]),
            1.234,
        )
        self.assertEqual(m.elapsed_guest([{"guest_ms": None}]), 0)

    def test_initial_usb_sleep_wakes_without_waiting_for_guest_clock(self):
        from types import SimpleNamespace

        class Monitor:
            def __init__(self):
                self.clock = 356000000
                self.sleep = False
                self.presses = []

            def call(self, command, **args):
                if command == "qom-get":
                    return (
                        self.sleep if args["property"] == "deep-sleep" else self.clock
                    )
                self.presses.append(args["value"])

        state = SimpleNamespace(resets=["0x1"])
        monitor = Monitor()
        m.cold_boot_wake(state, monitor, True, 0)
        self.assertEqual(monitor.presses, [])
        monitor.sleep = True
        m.cold_boot_wake(state, monitor, True, 1)
        self.assertEqual(monitor.presses, [False, True])
        m.cold_boot_wake(state, monitor, True, 2)
        self.assertEqual(
            monitor.presses, [False, True]
        )  # Frozen clock does not deadlock wake.
        monitor.clock += 1500000000
        state.resets.append("0x5")
        m.cold_boot_wake(state, monitor, True, 3)
        self.assertEqual(monitor.presses, [False, True, False])
        m.cold_boot_wake(state, monitor, True, 4)
        self.assertEqual(
            monitor.presses, [False, True, False]
        )  # Later sleep is never auto-woken.
        other = SimpleNamespace(resets=["0x1"])
        m.cold_boot_wake(other, monitor, False, 5)
        self.assertFalse(hasattr(other, "cold_wake_done"))
        late = SimpleNamespace(resets=["0x1"])
        monitor.sleep = False
        m.cold_boot_wake(late, monitor, True, 0)
        monitor.sleep = True
        m.cold_boot_wake(late, monitor, True, 31)
        self.assertEqual(monitor.presses, [False, True, False, False, True])
        # A genuinely later guest sleep remains outside initial setup.
        monitor.clock = 31_000_000_000
        later_guest = SimpleNamespace(resets=["0x1"])
        m.cold_boot_wake(later_guest, monitor, True, 100)
        self.assertEqual(monitor.presses, [False, True, False, False, True])

    def test_only_owned_os_stopped_group_is_resumed(self):
        import os
        import signal
        import subprocess
        import sys
        import time

        process = subprocess.Popen(
            [sys.executable, "-c", "import time; time.sleep(10)"],
            start_new_session=True,
        )
        try:
            os.killpg(process.pid, signal.SIGSTOP)
            for _ in range(20):
                if m.resume_owned_group(process):
                    break
                time.sleep(0.05)
            else:
                self.fail("owned stopped process was not resumed")
            time.sleep(0.05)
            self.assertFalse(m.resume_owned_group(process))
            from unittest.mock import patch

            with patch.object(m.os, "getpgid", return_value=process.pid + 1):
                self.assertFalse(m.resume_owned_group(process))
        finally:
            os.killpg(process.pid, signal.SIGCONT)
            os.killpg(process.pid, signal.SIGTERM)
            process.wait(timeout=3)
        self.assertFalse(m.resume_owned_group(process))

    def test_stopped_child_is_resumed_with_running_group_leader(self):
        import os
        import signal
        import subprocess
        import sys
        import time

        program = (
            "import subprocess,sys,time; "
            "child=subprocess.Popen([sys.executable,'-c','import time;time.sleep(10)']); "
            "print(child.pid,flush=True); time.sleep(10)"
        )
        process = subprocess.Popen(
            [sys.executable, "-c", program],
            start_new_session=True,
            stdout=subprocess.PIPE,
            text=True,
        )
        try:
            child = int(process.stdout.readline())
            self.assertEqual(os.getpgid(child), process.pid)
            os.kill(child, signal.SIGSTOP)
            for _ in range(20):
                if m.resume_owned_group(process):
                    break
                time.sleep(0.05)
            else:
                self.fail("owned stopped child was not resumed")
            self.assertIsNone(process.poll())
            time.sleep(0.05)
            self.assertFalse(m.resume_owned_group(process))
        finally:
            os.killpg(process.pid, signal.SIGCONT)
            os.killpg(process.pid, signal.SIGTERM)
            process.wait(timeout=3)
            process.stdout.close()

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

    def test_progress_seqlock_rejects_torn_or_odd_samples(self):
        first = {"output": "3fca0000: 8 6 10020 10020\n3fca0010: 0 100 0"}
        after = {"output": "3fca0000: 8"}
        self.assertEqual(
            m.coherent_progress(first, after), [8, 6, 10020, 10020, 0, 100, 0]
        )
        self.assertIsNone(m.coherent_progress(first, {"output": "3fca0000: 10"}))
        self.assertIsNone(
            m.coherent_progress(
                {"output": "3fca0000: 9 6 1 1 0 100 0"}, {"output": "3fca0000: 9"}
            )
        )

    def test_private_numeric_diagnostics_are_idempotent(self):
        for raw in (
            "[123] Event registration failed err=257 default=80 internal=80 largest=60",
            "[123] [HTTP] Framing status=200 bytes=123 complete=1 aborted=0 callback=0 resource=0",
            "[123] [ERR] [BSC] Catalog stopped: 2",
            "[123] WireGuard session ready",
        ):
            safe = m.sanitize(raw, parser)
            self.assertEqual(safe, m.sanitize(safe, parser))
            self.assertNotEqual(safe, "[suppressed]")

    def test_expected_401_requires_guest_request_and_terminal_auth_failure(self):
        log = "[12] [ERR] [CATALOG] stopped=2\n[13] [SYNC] result=3 catalog=0\n"
        result = {
            "reasons": ["error-line"],
            "syntheticHttp": {"guestRequests": 1, "unauthorized": 1},
        }
        m.qualify_rejected_sign_in(result, log)
        self.assertEqual(result["reasons"], [])
        for extra in ("[14] [ERR] [HTTP] Response incomplete", ""):
            failed = {
                "reasons": ["error-line"],
                "syntheticHttp": {"guestRequests": 0, "unauthorized": 0},
            }
            m.qualify_rejected_sign_in(failed, log + extra)
            self.assertEqual(failed["reasons"], ["error-line"])
        failed = {
            "reasons": ["error-line"],
            "syntheticHttp": {"guestRequests": 1, "unauthorized": 1},
        }
        m.qualify_rejected_sign_in(
            failed, log + "[14] [ERR] [HTTP] Response incomplete"
        )
        self.assertEqual(failed["reasons"], ["error-line"])

    def test_cross_profile_transfer_keeps_c3_boot_and_original_nvs_entries(self):
        import shutil
        from types import SimpleNamespace
        from unittest.mock import patch

        mk = m.r.module(
            m.BASE / "toolchains/eink-qemu/eink-qemu/mkflash.py", "emu012_test_flash"
        )
        nvs = mk.mknvs
        off, size = 0x9000, 0x5000
        original = bytearray(b"\xff" * 0x1000000)
        original[:8] = b"PRO-BOOT"
        original[off : off + size] = nvs.image(size, "fixture", {"value": 37})
        c3 = bytearray(b"\xff" * 0x1000000)
        c3[:8] = b"C3--BOOT"
        fixture = SimpleNamespace(
            make_flash=lambda *args: bytes(c3),
            read_partitions=lambda *args: [(1, 2, off, size)],
            mknvs=nvs,
        )
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            source = root / "untouched"
            source.mkdir()
            (source / "flash.bin").write_bytes(original)
            (source / "sd.img").write_bytes(b"synthetic card")

            def copied(_source, target):
                shutil.copytree(source, target)

            with (
                patch.object(m, "clone", copied),
                patch.object(m.r, "module", return_value=fixture),
            ):
                result = m.transfer_pro_state_to_x3(
                    root / "copy", Path("synthetic.bin")
                )
            self.assertTrue(all(result.values()))
            self.assertEqual((source / "flash.bin").read_bytes(), bytes(original))
            self.assertEqual((root / "copy/x3/sd.img").read_bytes(), b"synthetic card")
            flash = (root / "copy/x3/flash.bin").read_bytes()
            self.assertEqual(flash[:off], bytes(c3[:off]))
            self.assertEqual(flash[off : off + 4096], bytes(original[off : off + 4096]))
            self.assertIn(b"cphw\0", flash[off + 4096 : off + 8192])
            self.assertIn(b"dev_det\0", flash[off + 4096 : off + 8192])
            self.assertEqual(flash[off + size :], bytes(c3[off + size :]))


if __name__ == "__main__":
    unittest.main()
