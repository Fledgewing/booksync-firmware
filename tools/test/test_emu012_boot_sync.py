import importlib.util
from pathlib import Path
from types import SimpleNamespace
import unittest

spec = importlib.util.spec_from_file_location("boot_sync", Path(__file__).resolve().parents[1] / "emu012_boot_sync.py")
boot = importlib.util.module_from_spec(spec)
spec.loader.exec_module(boot)


class BootSyncTests(unittest.TestCase):
    def test_cancel_requires_an_active_job_and_the_existing_two_second_deadline(self):
        self.assertEqual(boot.cancel_latency("[1200] [SYNC] result=2 catalog=0", 1000), 200)
        for log, reason in (("[900] [SYNC] result=2 catalog=0", "not-active"),
                            ("[3001] [SYNC] result=2 catalog=0", "not-prompt"),
                            ("", "clock-unavailable")):
            with self.assertRaisesRegex(ValueError, reason):
                boot.cancel_latency(log, 1000)

    def test_expected_failure_needs_a_guest_fault_receipt(self):
        result = {"reasons": ["error-line"], "ok": False}
        boot.qualify_failure(result, "[2] [ERR] [CATALOG] stopped=1 site=0", 0)
        self.assertFalse(result["ok"])
        self.assertIn("boot-failure-not-injected", result["reasons"])

    def test_only_the_scoped_catalog_error_can_be_exempted(self):
        expected = "[2] [ERR] [CATALOG] stopped=1 site=0"
        result = {"reasons": ["error-line", "internal-heap-floor"], "ok": False}
        boot.qualify_failure(result, expected, 1)
        self.assertEqual(result["reasons"], ["internal-heap-floor"])
        result = {"reasons": ["error-line"], "ok": False}
        boot.qualify_failure(result, expected + "\n[3] [ERR] [BSC] unexpected", 1)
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
