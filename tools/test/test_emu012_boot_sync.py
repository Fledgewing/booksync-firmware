import importlib.util
from pathlib import Path
from types import SimpleNamespace
import unittest
import threading

spec = importlib.util.spec_from_file_location("boot_sync", Path(__file__).resolve().parents[1] / "emu012_boot_sync.py")
boot = importlib.util.module_from_spec(spec)
spec.loader.exec_module(boot)


class BootSyncTests(unittest.TestCase):
    def test_cancel_requires_an_active_job_and_the_existing_two_second_deadline(self):
        self.assertEqual(boot.cancel_latency("[1200] [SYNC] result=2 catalog=0", 1000, 1200), 200)
        for log, reason in (("[900] [SYNC] result=2 catalog=0", "not-active"),
                            ("[3001] [SYNC] result=2 catalog=0", "not-prompt"),
                            ("", "clock-unavailable")):
            with self.assertRaisesRegex(ValueError, reason):
                boot.cancel_latency(log, 1000, int(log.split("]")[0][1:]) if log else None)

    def test_a_fast_failure_or_success_cannot_masquerade_as_cancellation(self):
        for result in (0, 3, 6):
            with self.assertRaisesRegex(ValueError, "wrong-result"):
                boot.cancel_latency(f"[1200] [SYNC] result={result} catalog=0", 1000, 1200)

    def test_usb_sleep_boot_clock_offset_does_not_fake_a_pre_cancel_settlement(self):
        self.assertEqual(boot.cancel_latency("[100] [SYNC] result=2 catalog=0", 3000, 3200), 200)

    def test_cancel_waits_until_the_first_http_request_is_received(self):
        proxy = SimpleNamespace(state=SimpleNamespace(lock=threading.Lock()), guest_dashboard_requests=0)
        calls = []
        def command(*args):
            calls.append(args)
            proxy.guest_dashboard_requests = 1
        session = SimpleNamespace(args=SimpleNamespace(boot_sync_proxy=proxy), command=command)
        self.assertIs(boot.wait_dashboard(session), proxy)
        self.assertEqual(len(calls), 1)

    def test_expected_failure_needs_a_guest_fault_receipt(self):
        result = {"reasons": ["error-line"], "ok": False}
        boot.qualify_failure(result, "[2] [ERR] [CATALOG] stopped=1 site=63", 0)
        self.assertFalse(result["ok"])
        self.assertIn("boot-failure-not-injected", result["reasons"])

    def test_only_the_scoped_catalog_error_can_be_exempted(self):
        expected = "[2] [ERR] [CATALOG] stopped=1 site=63"
        result = {"reasons": ["error-line", "internal-heap-floor"], "ok": False}
        boot.qualify_failure(result, expected, 1)
        self.assertEqual(result["reasons"], ["internal-heap-floor"])
        result = {"reasons": ["error-line"], "ok": False}
        boot.qualify_failure(result, expected + "\n[3] [ERR] [BSC] unexpected", 1)
        self.assertFalse(result["ok"])

    def test_status_exemption_cannot_hide_an_unknown_catalog_site(self):
        result = {"reasons": ["error-line"], "ok": False}
        boot.qualify_failure(result, "[2] [ERR] [CATALOG] stopped=1 site=0", 1)
        self.assertFalse(result["ok"])

    def test_failure_must_settle_as_server_busy_before_home_can_pass(self):
        for text in ("", "[SYNC] result=0 catalog=1", "[SYNC] result=0 catalog=1\n[SYNC] result=6 catalog=0"):
            commands = []
            session = SimpleNamespace(log=lambda: text, command=lambda *args: commands.append(args))
            with self.assertRaisesRegex(ValueError, "boot-sync-not-settled|boot-failure-wrong-result"):
                boot.observe(None, session, None, "failure")
            self.assertLessEqual(len(commands), 12)

    def test_old_checkpoint_read_storm_is_rejected_before_a_home_screenshot(self):
        log = ("[SYNC] result=6 catalog=0\n"
               "[REFRESH] RIO12 phase=1 halUs=1 reads=677962 readBytes=8927399")
        session = SimpleNamespace(log=lambda: log)
        with self.assertRaisesRegex(ValueError, "failed-clock-decoded-checkpoint"):
            boot.observe(None, session, None, "failure")


if __name__ == "__main__":
    unittest.main()
