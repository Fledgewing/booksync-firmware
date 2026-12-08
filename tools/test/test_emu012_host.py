"""Cooperative waiting, interruption receipts and acknowledged observer exit."""

import importlib.util
import json
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

MODULE = Path(__file__).resolve().parents[1] / "emu012_host.py"
spec = importlib.util.spec_from_file_location("emu012_isolation_test", MODULE)
host = importlib.util.module_from_spec(spec)
spec.loader.exec_module(host)


class IsolationTests(unittest.TestCase):
    def test_host_pressure_queues_until_two_clear_samples_without_guest_work(self):
        with patch.object(host.os, 'cpu_count', return_value=18), patch.object(
            host.os, 'getloadavg', side_effect=[(63.48, 0, 0), (12, 0, 0), (20, 0, 0), (12, 0, 0), (11, 0, 0)]
        ), patch.object(host.time, 'sleep') as pause:
            result = host.wait_host_capacity()
        self.assertEqual(pause.call_count, 4)
        self.assertEqual(result, {'waited': True, 'samples': 5, 'maximumLoad': 63.48, 'logicalCPUs': 18})

    def test_host_headroom_admits_immediately_and_invalid_measurements_fail_closed(self):
        with patch.object(host.os, 'cpu_count', return_value=18), patch.object(
            host.os, 'getloadavg', return_value=(0.5, 0, 0)
        ), patch.object(host.time, 'sleep') as pause:
            self.assertFalse(host.wait_host_capacity()['waited'])
            pause.assert_not_called()
        for load in [float('nan'), float('inf'), -1]:
            with patch.object(host.os, 'cpu_count', return_value=18), patch.object(
                host.os, 'getloadavg', return_value=(load, 0, 0)
            ), self.assertRaisesRegex(RuntimeError, 'invalid'):
                host.wait_host_capacity()
        with patch.object(host.os, 'cpu_count', return_value=None), self.assertRaisesRegex(RuntimeError, 'cannot'):
            host.wait_host_capacity()

    def test_legacy_lease_queues_before_guest_and_releases(self):
        import contextlib
        from types import SimpleNamespace
        events = []
        class Busy(Exception): pass
        @contextlib.contextmanager
        def lock(args):
            self.assertEqual(args, 'copy')
            events.append('acquire')
            if len(events) == 1: raise Busy('emulator identity is already in use')
            try: yield
            finally: events.append('release')
        runner = SimpleNamespace(LoopFailure=Busy, identity_lock=lock)
        with patch.object(host.time, 'sleep') as pause:
            with host.acquire_legacy_identity(runner, 'copy'):
                events.append('guest')
        self.assertEqual(events, ['acquire', 'acquire', 'guest', 'release'])
        pause.assert_called_once_with(1)
        @contextlib.contextmanager
        def invalid(args):
            raise Busy('invalid state')
            yield
        runner.identity_lock = invalid
        with patch.object(host.time, 'sleep') as pause, self.assertRaisesRegex(Busy, 'invalid state'):
            host.acquire_legacy_identity(runner, 'copy')
        pause.assert_not_called()

    def test_nvs_identity_is_read_only_and_missing_or_foreign_namespace_is_not_a_match(self):
        import struct
        def flash(key, namespace=b"microlink"):
            data = bytearray(b"\xff" * 0xe000)
            data[0x8000:0x8004] = b"\xaaP\x01\x02"
            struct.pack_into("<II", data, 0x8004, 0x9000, 0x5000)
            page = memoryview(data)[0x9000:0xa000]
            struct.pack_into("<II", page, 0, 0xfffffffe, 1)
            for i in range(3): page[32 + i//4] &= ~(1 << ((i%4)*2))
            entry = bytearray(32); entry[1] = 1; entry[2] = 1
            entry[8:24] = namespace.ljust(16, b"\0"); entry[24] = 1
            page[64:96] = entry
            entry = bytearray(32); entry[0] = 1; entry[1] = 0x42; entry[2] = 2
            entry[8:24] = b"wg_private".ljust(16, b"\0")
            struct.pack_into("<H", entry, 24, 32)
            page[96:128] = entry; page[128:160] = key
            return bytes(data)
        with tempfile.TemporaryDirectory() as temporary:
            path = Path(temporary) / "flash.bin"
            original = flash(bytes(range(32)))
            path.write_bytes(original)
            self.assertEqual(host._wireguard_key(path), bytes(range(32)))
            self.assertEqual(path.read_bytes(), original)
            path.write_bytes(flash(bytes(range(32)), b"unrelated"))
            self.assertIsNone(host._wireguard_key(path))
            path.write_bytes(b"\xff" * 0xe000)
            self.assertIsNone(host._wireguard_key(path))

    def test_external_identity_receipts_keep_only_pids_and_match_booleans(self):
        with tempfile.TemporaryDirectory() as temporary:
            base = Path(temporary).resolve(); peer = base / "emu-runs/PRIVATE-peer"
            own = base / "emu-runs/our-copy"; other = base / "emu-runs/other-key"
            for path in (peer, own, other):
                (path / "x4pro").mkdir(parents=True); (path / "x4pro/flash.bin").touch()
            reference = base / "emu/snapshots/x4pro/signed-in/flash.bin"
            def key(path): return b"different" if path == other / "x4pro/flash.bin" else b"synthetic"
            processes = f"123 python runner --state {peer} --secret PRIVATE\n124 python runner --state {own}\n125 python runner --state {other}\n"
            with patch.object(host, "_wireguard_key", side_effect=key), patch.object(host.subprocess, "check_output", side_effect=[processes, "123 1 Python\n124 1 Python\n125 1 Python\n126 123 qemu-system-xtensa\n127 124 qemu-system-xtensa\n128 125 qemu-system-xtensa\n"]):
                result = host.external_signed_copies(base, own)
            self.assertEqual(result, [{"pid": 123, "sameSignedIdentity": True}])
            with patch.object(host, "_wireguard_key", side_effect=key), patch.object(host.subprocess, "check_output", side_effect=[processes, "123 1 Python\n"]):
                self.assertEqual(host.external_signed_copies(base, own), [])
            self.assertNotIn("PRIVATE", json.dumps(result))
            self.assertNotIn("synthetic", json.dumps(result))
            self.assertNotIn(str(reference), json.dumps(result))

    def test_shared_runner_identity_busy_waits_and_closes_without_legacy_lock(self):
        import contextlib
        from types import SimpleNamespace
        class Runner:
            class LoopFailure(Exception): pass
            attempts = 0
            closed = False
            @classmethod
            @contextlib.contextmanager
            def identity_lock(cls, _args):
                cls.attempts += 1
                if cls.attempts == 1:
                    raise cls.LoopFailure("emulator identity is already in use")
                try: yield
                finally: cls.closed = True
        with tempfile.TemporaryDirectory() as temporary, patch.object(host.time, "sleep") as sleep:
            lease = host.acquire_identity(Runner, SimpleNamespace(), Path(temporary))
            self.assertEqual(Runner.attempts, 2)
            self.assertFalse(Runner.closed)
            self.assertFalse((Path(temporary) / "emu-runs").exists())
            sleep.assert_called_once_with(2)
            lease.close()
            self.assertTrue(Runner.closed)

    def test_shared_runner_identity_errors_fail_without_fallback(self):
        import contextlib
        from types import SimpleNamespace
        class Runner:
            class LoopFailure(Exception): pass
            @staticmethod
            @contextlib.contextmanager
            def identity_lock(_args):
                raise Runner.LoopFailure("cannot determine emulator identity from NVS")
                yield
        with tempfile.TemporaryDirectory() as temporary, patch.object(host.time, "sleep") as sleep:
            with self.assertRaises(Runner.LoopFailure):
                host.acquire_identity(Runner, SimpleNamespace(), Path(temporary))
            sleep.assert_not_called()
            self.assertFalse((Path(temporary) / "emu-runs").exists())

    def test_old_runner_uses_legacy_lease_and_releases_file(self):
        import fcntl
        import os
        from types import SimpleNamespace
        with tempfile.TemporaryDirectory() as temporary, patch.object(fcntl, "flock") as lock:
            lease = host.acquire_identity(SimpleNamespace(), SimpleNamespace(), Path(temporary))
            descriptor = lock.call_args.args[0]
            os.fstat(descriptor)
            self.assertTrue((Path(temporary) / "emu-runs/emu012-signed-identity.lock").is_file())
            lease.close()
            with self.assertRaises(OSError): os.fstat(descriptor)

    def test_control_failure_projection_drops_private_error_text(self):
        rows = [{"error": "the guest clock did not advance 5000 ms within 55 s"},
                {"error": "the guest crashed: PRIVATE"}, {"error": "PRIVATE"}]
        projected = host.control_failures(rows)
        self.assertEqual(projected[0], {"kind": "guest-clock-host-timeout",
                                       "guestMilliseconds": 5000.0, "hostSeconds": 55})
        self.assertNotIn("PRIVATE", json.dumps(projected))
        self.assertEqual(projected[-1], {"kind": "unclassified"})

    def test_control_probe_keeps_only_executable_pcs(self):
        class Monitor:
            def __init__(self):
                self.inspected = []

            def call(self, command, **arguments):
                if command == "query-status":
                    return {"running": True, "private": "PRIVATE"}
                if command == "query-cpus-fast":
                    return [{"cpu-index": 0}, {"cpu-index": 1}]
                if command == "qom-get":
                    return 123000000 if arguments["property"] == "ns" else False
                # Real QMP HMP calls do not retain CPU selection.
                assert arguments["command-line"] == "info registers"
                cpu = arguments.get("cpu-index", 0)
                self.inspected.append(cpu)
                return "PC=42000100 A0=PRIVATE" if cpu == 0 else "PC=12345678 A0=PRIVATE"

        with tempfile.TemporaryDirectory() as temporary:
            monitor = Monitor()
            host.write_control_probe(monitor, temporary)
            encoded = (Path(temporary) / "control-probe.json").read_text()
            self.assertNotIn("PRIVATE", encoded)
            self.assertEqual(json.loads(encoded), {"running": True,
                             "guestNanoseconds": 123000000, "deepSleep": False,
                             "codePCs": [0x42000100, None]})
            self.assertEqual(monitor.inspected, [0, 1])

    def test_control_probe_projects_exception_code_and_cause_without_data_registers(self):
        class Monitor:
            def call(self, command, **arguments):
                if command == "query-status": return {"running": True}
                if command == "query-cpus-fast": return [{"cpu-index": 0}]
                if command == "qom-get": return 100 if arguments["property"] == "ns" else False
                return "PC=40370000 EPC1=42001234 EPC2=12345678 EXCCAUSE=0000001c A01=PRIVATE EXCVADDR=PRIVATE"
        with tempfile.TemporaryDirectory() as temporary:
            host.write_control_probe(Monitor(), temporary)
            encoded = (Path(temporary) / "control-probe.json").read_text()
            self.assertNotIn("PRIVATE", encoded)
            value = json.loads(encoded)
            self.assertEqual(value["savedExceptionPCs"], [{"cpu": 0, "pcs": {"EPC1": 0x42001234}}])
            self.assertEqual(value["exceptionCauses"], [{"cpu": 0, "cause": 28}])

    def test_control_probe_queries_only_single_cpu_on_x3(self):
        class Monitor:
            def call(self, command, **arguments):
                if command == "query-status": return {"running": True}
                if command == "query-cpus-fast": return [{"cpu-index": 0}]
                if command == "qom-get": return 100 if arguments["property"] == "ns" else False
                assert arguments["cpu-index"] == 0
                return "PC=42000100"
        with tempfile.TemporaryDirectory() as temporary:
            host.write_control_probe(Monitor(), temporary)
            value = json.loads((Path(temporary) / "control-probe.json").read_text())
            self.assertEqual(value["codePCs"], [0x42000100])
            self.assertNotIn("monitorFailure", value)

    def test_exit_before_teardown_is_retained_without_private_output(self):
        from types import SimpleNamespace
        from unittest.mock import Mock

        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            output, stop = root / "exit.json", root / "stop"
            process = SimpleNamespace(poll=Mock(side_effect=[None, -15, -15]))
            host.observe_exit(process, output, stop)
            self.assertIsNone(process.poll())
            self.assertFalse(output.exists())
            self.assertEqual(process.poll(), -15)
            stop.touch()
            process.poll()
            self.assertEqual(
                json.loads(output.read_text()),
                {
                    "code": -15,
                    "beforeStopRequest": True,
                },
            )

    def test_requested_teardown_is_distinguished_from_unexpected_exit(self):
        from types import SimpleNamespace

        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            stop = root / "stop"
            stop.touch()
            process = SimpleNamespace(poll=lambda: -15)
            host.observe_exit(process, root / "exit.json", stop)
            process.poll()
            self.assertEqual(
                json.loads((root / "exit.json").read_text()),
                {
                    "code": -15,
                    "beforeStopRequest": False,
                },
            )

    def test_waits_for_controller_without_resuming_it(self):
        with patch.object(host, "active_isolations", side_effect=[[(42, set())], []]), patch.object(host.time, "sleep") as sleep:
            host.Supervisor.__new__(host.Supervisor).wait_available()
            sleep.assert_called_once_with(1)

    def test_live_controller_receipt_and_stale_file(self):
        with tempfile.TemporaryDirectory() as temporary:
            folder = Path(temporary)
            (folder / "booksync-r11-isolation-v2-42.json").write_text(json.dumps([[123, "test-start"]]))
            result = subprocess.CompletedProcess([], 0, "python /tmp/booksync-r11-isolated-gate-v7.py", "")
            with patch.object(host.subprocess, "run", return_value=result):
                self.assertEqual(host.active_isolations(folder), [(42, {123})])
                result.stdout = "unrelated process"
                self.assertEqual(host.active_isolations(folder), [])

    def test_observer_records_only_and_acknowledges_shutdown(self):
        with tempfile.TemporaryDirectory() as temporary:
            log = Path(temporary) / "receipts.jsonl"
            program = f"""
import os,runpy,subprocess,sys,time
from pathlib import Path
from types import SimpleNamespace
api=runpy.run_path({str(MODULE)!r})
owner=os.getpid()
api['watch'].__globals__['active_isolations']=lambda:[(42,{{owner}})]
def forbidden(*args):raise AssertionError('observer must not signal processes')
os.kill=os.killpg=forbidden
with api['Supervisor'](Path({str(log)!r})) as observer:
    try:
        observer.register(SimpleNamespace(pid=owner,poll=lambda:None))
        raise AssertionError('non-child ownership accepted')
    except ValueError:pass
    child=subprocess.Popen([sys.executable,'-c','import sys;sys.stdin.buffer.read(1)'],stdin=subprocess.PIPE,start_new_session=True)
    observer.register(child)
    deadline=time.monotonic()+5
    while not Path({str(log)!r}).exists():
        if time.monotonic() >= deadline:raise AssertionError('observer receipt absent')
        time.sleep(0.01)
    child.stdin.write(b'x');child.stdin.flush()
    child.wait(timeout=3)
    observer.unregister(child)
print('shutdown acknowledged')
"""
            result = subprocess.run([sys.executable, "-c", program], capture_output=True, text=True, start_new_session=True, timeout=15, check=True)
            self.assertEqual(result.stdout.strip(), "shutdown acknowledged")
            records = [json.loads(line) for line in log.read_text().splitlines()]
            self.assertEqual(len(records), 1)
            self.assertEqual(records[0]["controller"], 42)
            self.assertEqual(set(records[0]), {"controller", "hostMonotonic"})


if __name__ == "__main__":
    unittest.main()
