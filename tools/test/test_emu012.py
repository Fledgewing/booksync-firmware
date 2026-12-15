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



def upgrade_log(scenario):
    outcome = "saved snapshot" if scenario == "upgrade-reboot" else "imported"
    return (
        "[IMPORT] BookOrbit " + outcome + "\n[IMPORT] Wi-Fi " + outcome + "\n"
        "[IMPORT] activation restored\n[IMPORT] service selected\n"
    )

class AdapterTests(unittest.TestCase):
    def setUp(self):
        # Scenario tests use stand-in binaries; the ELF preflight has its own test.
        from unittest.mock import patch

        if self._testMethodName not in ("test_missing_elf_fails_preflight_before_any_emulator",
                                        "test_mismatched_elf_is_rejected_before_memory_inspection"):
            guard = patch.object(m, "require_matching_elf")
            guard.start()
            self.addCleanup(guard.stop)

    def test_boot_failure_regression_consumes_the_sanitized_settlement_marker(self):
        from types import SimpleNamespace
        boot = m.r.module(m.ROOT / "tools/emu012_boot_sync.py", "boot_sync_observation_test")
        log = "\n".join(m.sanitize(line, parser) for line in (
            "[99] [INF] [BSS] Library sync settled: result=6 catalog=0",
            "[98] [INF] [BSS] RIO12 phase=1 halUs=1 reads=677962 readBytes=8927399 writes=0 writeBytes=0"))
        self.assertIn("[SYNC] result=6 catalog=0", log)
        with self.assertRaisesRegex(ValueError, "failed-clock-decoded-checkpoint"):
            boot.observe(m, SimpleNamespace(log=lambda: log), None, "failure")

    def test_query_progress_and_membership_telemetry_allow_only_fixed_numeric_fields(self):
        for body in ('[BSLIST] Scene panel=1 root=0',
                     '[BSLIST] Request panel=3 root=7 offset=0',
                     '[BSLIST] Series scene=0 state=2 rows=0 offset=0 ms=1500',
                     '[BSQI] Ready books=10020 textBytes=1000',
                     '[BSQI] Start books=10020',
                     '[BSQI] Progress done=32 total=10020 phase=3',
                     '[BSQI] Stats slices=350 maxSliceMs=80 restored=0',
                     '[BSQI] Input preparing=1 action=1',
                     '[BSQI] Plan gatherMs=177 sortMs=364 pageMs=0',
                     '[BSLIST] Meta matched=10020 total=10020 known=1 more=1 entry=0 source=0 scoped=0 loading=0'):
            self.assertEqual(m.sanitize(body,parser),body)
            self.assertNotIn('PRIVATE',m.sanitize(body+' PRIVATE',parser))

    def test_lent_framebuffer_split_keeps_survivor_address_size_and_pointer_words(self):
        split = "[150880] [ERR] [HEAP] Lent framebuffer 0x3fcc0374+52272 is split by 1 live block(s)"
        self.assertEqual(m.sanitize(split, parser), split)
        survivor = ("[150880] [ERR] [HEAP] Survivor in lent framebuffer 0x3fcc8a10 size=104 "
                    "words=00000000 3fcc8a18 4209ab3c c0a80117")
        kept = m.sanitize(survivor, parser)
        self.assertEqual(kept, "[150880] [ERR] [HEAP] Survivor in lent framebuffer 0x3fcc8a10 size=104 "
                               "words=00000000 3fcc8a18 4209ab3c --------")
        # The telemetry pass sanitizes the sanitized console again.
        self.assertEqual(m.sanitize(kept, parser), kept)
        for body in (split + " PRIVATE", survivor + " PRIVATE",
                     survivor.replace("words=", "words=PRIVATE ")):
            self.assertNotIn("PRIVATE", m.sanitize(body, parser))

    def test_browse_preparation_requires_bounded_numeric_work_and_finishes(self):
        prefix = "[12] [INF] [BSGI] Stage stage=0 done=256 total=10020"
        self.assertEqual(m.browse_preparation(prefix), {"active": True, "token": (0, 256, 10020)})
        self.assertFalse(m.browse_preparation(prefix + " PRIVATE")["active"])
        self.assertFalse(m.browse_preparation(prefix.replace("256", "20000"))["active"])
        self.assertFalse(m.browse_preparation(prefix.replace("total=10020", "total=100001"))["active"])
        self.assertFalse(m.browse_preparation(prefix + "\n[30] [INF] [BSGI] Prepared books=10020 ms=18000")["active"])

    def test_query_directory_progress_uses_real_bounded_source_work_and_terminal(self):
        line='[BSQI] Progress done=2048 total=10020 phase=3'
        self.assertEqual(m.browse_preparation(line),{'active':True,'token':(6,2048,10020)})
        self.assertFalse(m.browse_preparation(line+' PRIVATE')['active'])
        self.assertFalse(m.browse_preparation(line.replace('2048','20000'))['active'])
        self.assertFalse(m.browse_preparation(line+'\n[BSQI] Ready books=10020 textBytes=1000')['active'])

    def test_actual_sync_handshake_ledger_fails_connection_per_response(self):
        def trace(n):
            return f"[REFRESH] R012 phase=1 us=1 cpuUs=1 httpUs=1 requests=156 received=1\n[REFRESH] RHT12 phase=1 connections={n} handshakes={n}\n"
        self.assertFalse(m.qualify_transport_ledger(trace(156))["ok"])
        self.assertTrue(m.qualify_transport_ledger(trace(1))["ok"])
        self.assertTrue(m.qualify_transport_ledger(trace(3))["ok"])
        self.assertFalse(m.qualify_transport_ledger(trace(4))["ok"])
        self.assertFalse(m.qualify_transport_ledger("")["ok"])

    def test_whole_sync_handshake_budget_includes_non_catalog_phases(self):
        catalog = "[REFRESH] R012 phase=1 us=1 cpuUs=1 httpUs=1 requests=156 received=1\n[REFRESH] RHT12 phase=1 connections=1 handshakes=1\n"
        allowed = m.qualify_transport_ledger(catalog + "[REFRESH] RHT12 phase=4 connections=3 handshakes=3\n")
        self.assertTrue(allowed["ok"])
        self.assertEqual(allowed["handshakes"], 4)
        rejected = m.qualify_transport_ledger(catalog + "[REFRESH] RHT12 phase=4 connections=4 handshakes=4\n")
        self.assertFalse(rejected["ok"])
        self.assertEqual(rejected["reason"], "sync-handshake-budget")

    def test_control_capacity_admission_precedes_execution_and_never_delays_cleanup(self):
        from types import SimpleNamespace
        from unittest.mock import patch
        events = []
        session = SimpleNamespace(identity_stopping=False, host_admissions=[])
        admission = {"waited": True, "samples": 3, "maximumLoad": 63.48, "logicalCPUs": 18}
        def capacity():
            events.append("capacity")
            return admission
        def command(*args):
            events.append("execute")
            return "done"
        with patch.object(m, "check_identity", side_effect=lambda _: events.append("identity")), patch.object(
            m.host_diag, "wait_host_capacity", side_effect=capacity
        ) as gate, patch.object(m, "original_command", side_effect=command):
            self.assertEqual(m.audited_command(session, "do", "wait:5"), "done")
            self.assertEqual(events, ["identity", "capacity", "identity", "execute", "identity"])
            self.assertEqual(session.host_admissions, [admission])
            session.identity_stopping = True
            gate.reset_mock()
            self.assertEqual(m.audited_command(session, "stop"), "done")
            gate.assert_not_called()

    def test_normal_match_marker_is_numeric_idempotent_and_cannot_hide_an_error(self):
        raw = "[42] [BSM] Match deferred reason=1; captured evidence retained"
        safe = m.sanitize(raw, parser)
        self.assertEqual(safe, "[42] [MATCH] deferred reason=1")
        self.assertEqual(m.sanitize(safe, parser), safe)
        self.assertNotEqual(m.sanitize(raw.replace("[BSM]", "[ERR] [BSM]"), parser), safe)
        self.assertNotIn("PRIVATE", m.sanitize(raw + " PRIVATE", parser))

    def test_loaded_synthetic_copy_restores_capture_marker_only_after_validation(self):
        from unittest.mock import patch
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            source = root / "emu-runs/source"
            target = root / "emu-runs/copy"
            def clone(src, dst):
                self.assertEqual(src, source / "x4pro")
                dst.mkdir(parents=True)
            with (patch.object(m, "BASE", root), patch.object(m, "synthetic_copy_port", return_value=18081) as guard,
                  patch.object(m, "clone", side_effect=clone) as copy):
                self.assertEqual(m.clone_synthetic(source, "x4pro", target), 18081)
                guard.assert_called_once_with(source, "x4pro")
                copy.assert_called_once()
                self.assertTrue((target / "x4pro/test-only").is_file())
                with self.assertRaisesRegex(ValueError, "fresh synthetic copy target required"):
                    m.clone_synthetic(source, "x4pro", target)
            rejected = root / "emu-runs/rejected"
            with (patch.object(m, "BASE", root), patch.object(m, "synthetic_copy_port", side_effect=ValueError("rejected")),
                  patch.object(m, "clone") as copy, self.assertRaises(ValueError)):
                m.clone_synthetic(source, "x4pro", rejected)
            copy.assert_not_called()
            self.assertFalse(rejected.exists())

    def test_interrupted_case_cannot_inherit_a_previous_pass_during_proxy_cleanup(self):
        import json
        import threading
        from types import SimpleNamespace
        from unittest.mock import Mock, patch
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            binary = root / "firmware.bin"
            binary.write_bytes(b"test")
            output = root / "captures"
            folder = output / "settings-wifi"
            folder.mkdir(parents=True)
            (folder / "result.json").write_text(json.dumps({"ok": True, "scenario": "previous"}))
            proxy = SimpleNamespace(server_address=("unused", 18081),
                state=SimpleNamespace(lock=threading.Lock(), entries=[]),
                guest_requests=0, guest_401=0, shutdown=Mock(), server_close=Mock())
            ns = SimpleNamespace(binary=binary, device="x3", x3_baseline="e2e", only="settings-wifi",
                                 fixture_state=None, trace=False, timeout=1)
            with (patch.object(m, "fresh"), patch.object(m, "seed"),
                  patch.object(m, "start_test_proxy", return_value=proxy),
                  patch.object(m, "drive", side_effect=KeyboardInterrupt), self.assertRaises(KeyboardInterrupt)):
                m.run_all(ns, output, root / "states")
            result = json.loads((folder / "result.json").read_text())
            self.assertFalse(result["ok"])
            self.assertEqual(result["scenario"], "settings-wifi")
            self.assertEqual(result["reasons"], ["scenario-interrupted"])
            proxy.shutdown.assert_called_once()
            proxy.server_close.assert_called_once()

    def test_loaded_tour_rejects_private_or_unmarked_state_before_reading_account(self):
        from unittest.mock import patch
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            state = root / "emu-runs/synthetic"
            (state / "x4pro").mkdir(parents=True)
            with patch.object(m, "BASE", root), patch.object(m, "quiet") as read:
                for path, device in ((root / "snapshots/signed-in", "x4pro"), (state, "x3"), (state, "x4pro")):
                    with self.assertRaisesRegex(ValueError, "^owned synthetic state required$"):
                        m.synthetic_copy_port(path, device)
                read.assert_not_called()
            (state / "x4pro/test-only").touch()
            with (patch.object(m, "BASE", root), patch.object(m.host_diag, "_wireguard_key", return_value=b"x" * 32),
                  patch.object(m, "quiet") as read):
                with self.assertRaisesRegex(ValueError, "^owned synthetic state required$"):
                    m.synthetic_copy_port(state, "x4pro")
                read.assert_not_called()

    def test_loaded_tour_origin_guard_returns_only_a_port_and_redacts_errors(self):
        import json
        from unittest.mock import patch
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            state = root / "emu-runs/synthetic"
            (state / "x4pro").mkdir(parents=True)
            (state / "x4pro/test-only").touch()
            with (patch.object(m, "BASE", root), patch.object(m.host_diag, "_wireguard_key", return_value=None)):
                with patch.object(m, "quiet", return_value=json.dumps({"serverUrl": "http://10.0.2.2:18081"})):
                    self.assertEqual(m.synthetic_copy_port(state, "x4pro"), 18081)
                for origin in ("https://PRIVATE", "http://PRIVATE@10.0.2.2:18081", "http://10.0.2.2:18081/PRIVATE",
                               "http://10.0.2.2:PRIVATE", "http://10.0.2.2:80"):
                    with (patch.object(m, "quiet", return_value=json.dumps({"serverUrl": origin})),
                          self.assertRaisesRegex(ValueError, "^owned synthetic state required$")):
                        m.synthetic_copy_port(state, "x4pro")

    def test_ensure_home_accepts_home_parked_behind_a_running_sync(self):
        from types import SimpleNamespace
        from unittest.mock import patch
        commands = []
        session = SimpleNamespace(args=SimpleNamespace(device="x4pro"), log=lambda: "",
                                  command=lambda *a: commands.append(a) or "")
        for status in ("Cards return when sync ends", "This step: 1200 / 10020 books"):
            commands.clear()
            home = "16:03 80%\nSyncing library...\n" + status + "\nHome  Library  Settings"
            with patch.object(m, "capture_text", return_value=(home, Path("unused"))), \
                    patch.object(m.r.shutil, "copyfile"):
                m.ensure_home(session, Path("unused"))
            self.assertEqual(commands, [("do", "heap:screen-home")])

    def test_loaded_tour_never_taps_a_row_while_its_list_is_loading(self):
        from types import SimpleNamespace
        from unittest.mock import patch
        session = SimpleNamespace(capture=True, args=SimpleNamespace(device="x4pro"), command=lambda *a: None)
        screens = []
        calls = 0
        def text(*args):
            nonlocal calls
            calls += 1
            return ("Home  Library  Settings" if calls == 1 else "All books\nLoading saved data", Path("unused"))
        with (patch.object(m, "capture_text", side_effect=text), patch.object(m, "ensure_home"),
              patch.object(m, "screen", side_effect=lambda s, o, n, p: screens.append(n)),
              self.assertRaisesRegex(ValueError, "catalog rows unavailable")):
            m.loaded_tour(session, Path("unused"))
        self.assertNotIn("loaded-book-detail", screens)
        # One Home check (the Library tab needs no page search), then the row polls.
        self.assertEqual(calls, 241)

    def test_drive_records_executed_runner_bytes_when_shared_file_changes(self):
        import hashlib
        from types import SimpleNamespace
        from unittest.mock import patch
        class Session:
            capture = False
            def __init__(self, args, directory): self.out = directory / "run"
            def start(self): pass
            def stop(self): pass
            def log(self): return ""
            def command(self, *args): return ""
        def changed_source():
            raise AssertionError("later file bytes must not replace executed provenance")
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            binary = root / "firmware.bin"
            binary.write_bytes(b"test")
            with (patch.object(m, "Session", Session), patch.object(m, "SUPERVISOR", None),
                  patch.object(m.r, "compose"), patch.object(m.r, "telemetry", return_value={"reasons": []}),
                  patch.object(m, "RUNNER", SimpleNamespace(read_bytes=changed_source))):
                result = m.drive(SimpleNamespace(reports=root, min_internal=32768, min_block=16384), binary, "probe", [])
            self.assertEqual(result["runnerSHA256"], hashlib.sha256(m.RUNNER_SOURCE).hexdigest())

    def test_numeric_heap_timeline_discards_payload_addresses_and_bad_names(self):
        import json
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            (root / "heaps").mkdir()
            (root / "run.jsonl").write_text(json.dumps({"step": "heap", "ok": True,
                "name": "screen-library", "guest_ms": 10, "secret": "PRIVATE"}) + "\n" +
                json.dumps({"step": "heap", "ok": True, "name": "../PRIVATE"}) + "\n")
            (root / "heaps/screen-library.json").write_text(json.dumps({"heaps": [
                {"caps": ["INTERNAL"], "infoMinFree": 40000, "largest": 20000, "address": "PRIVATE"},
                {"caps": ["SPIRAM"], "infoMinFree": 8000000, "largest": 4000000}]}))
            receipt = m.numeric_heap_timeline(root)
            self.assertEqual(receipt, [{"name": "screen-library", "guestMs": 10,
                                       "internalMin": 40000, "internalLargest": 20000}])
            self.assertNotIn("PRIVATE", json.dumps(receipt))

    def test_psram_floor_uses_lowest_spiram_watermark(self):
        import json
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            (root / "heaps").mkdir()
            (root / "run.jsonl").write_text("".join(json.dumps(x) + "\n" for x in (
                {"step": "heap", "ok": True, "name": "refresh-0"},
                {"step": "heap", "ok": True, "name": "refresh-1"},
                {"step": "heap", "ok": True, "name": "partial"})))
            internal = {"caps": ["INTERNAL"], "infoMinFree": 40000, "largest": 20000}
            (root / "heaps/refresh-0.json").write_text(json.dumps({"heaps": [internal,
                {"caps": ["SPIRAM"], "infoMinFree": 3000000, "largest": 2000000}]}))
            (root / "heaps/refresh-1.json").write_text(json.dumps({"heaps": [internal,
                {"caps": ["SPIRAM"], "infoMinFree": 1000000, "largest": 600000},
                {"caps": ["SPIRAM"], "infoMinFree": 300000, "largest": 200000}]}))
            (root / "heaps/partial.json").write_text(json.dumps({"missing": 1, "heaps": [
                {"caps": ["SPIRAM"], "infoMinFree": 1, "largest": 1}]}))
            evidence = m.psram_evidence(root)
            self.assertEqual(evidence, {"psramMin": 1300000, "psramLargest": 600000, "psramSamples": 2})
            # 1.3 MB free is below the 1.5 MiB Pro floor (build 1142 paused near 1.26 MB).
            self.assertEqual(m.psram_floor_reasons("x4pro", evidence), ["psram-floor"])
            self.assertEqual(m.psram_floor_reasons("x4pro", {"psramMin": None}), ["psram-floor"])
            self.assertEqual(m.psram_floor_reasons("x4pro", {"psramMin": 1536 * 1024}), [])
            self.assertEqual(m.psram_floor_reasons("x3", evidence), [])

    def test_repeat_full_refresh_runs_over_the_first_pass_catalog(self):
        import json
        from types import SimpleNamespace
        from unittest.mock import patch

        for device, delta, reasons in (
            ("x4pro", False, []),
            ("x3", False, []),
            ("x4pro", True, ["repeat-was-not-full-refresh"]),
        ):
            with self.subTest(device=device, delta=delta), tempfile.TemporaryDirectory() as temporary:
                root = Path(temporary)
                binary = root / "firmware.bin"
                binary.write_bytes(b"test")
                output = root / "captures"
                output.mkdir()
                ns = SimpleNamespace(binary=binary, device=device, only="full-refresh-repeat",
                                     x3_baseline="signed", timeout=30, trace=False)
                steps = []

                def drive(_args, _binary, scenario, command, *_rest):
                    steps.append((scenario, command))
                    folder = output / scenario
                    folder.mkdir(exist_ok=True)
                    log = "[100] [BSC] Delta committed: books=1\n"
                    if scenario == "full-refresh-repeat" and delta:
                        log += "[900000] [BSC] Delta committed: books=1\n"
                    (folder / "firmware.log").write_text(log)
                    return {"ok": True, "reasons": [], "identityInterruptions": [], "scenario": scenario,
                            "internalMin": 50000, "internalLargest": 30000,
                            "psramMin": 5000000, "psramLargest": 4000000,
                            "evidence": {"terminal": {"jobStartedGuestSeconds": 800.0}},
                            "diagnostics": {"networkEvents": [{"events": ["wireguard-ready", "wifi-joined"]}]}}

                copies = []
                (root / "emu/snapshots" / device / "signed-in").mkdir(parents=True)

                def clone(source, target):
                    copies.append((source, target))
                    target.mkdir(parents=True)

                with (
                    patch.object(m, "BASE", root),
                    patch.object(m.host_diag, "acquire_identity", return_value=SimpleNamespace(close=lambda: None)),
                    patch.object(m.host_diag, "wait_signed_identity"),
                    patch.object(m, "SUPERVISOR", None),
                    patch.object(m, "clone", side_effect=clone),
                    patch.object(m, "arguments", return_value=SimpleNamespace()),
                    patch.object(m.r, "provision_emulator_wifi", return_value={}),
                    patch.object(m, "seed_011_saved_networks"),
                    patch.object(m, "written_by_011", return_value=True),
                    patch.object(m.host_diag, "acquire_legacy_identity", return_value=__import__("contextlib").ExitStack()),
                    patch.object(m, "drive", side_effect=drive),
                ):
                    m.run_all(ns, output, root / "states")
                summary = json.loads((output / "summary.json").read_text())
                names = [x["scenario"] for x in summary["scenarios"]]
                self.assertEqual(names, ["full-refresh", "full-refresh-repeat"])
                self.assertIn(("full-refresh-repeat", ["full-refresh-request"]), steps)
                # The repeat starts from the state the first pass published.
                self.assertEqual(copies[-1], (root / "states/full-refresh" / device,
                                              root / "states/full-refresh-repeat" / device))
                repeat = summary["scenarios"][1]
                self.assertEqual(repeat["reasons"], reasons)
                self.assertEqual(repeat["ok"], not reasons)
                self.assertEqual(repeat["firstPass"]["psramMin"], 5000000)

    def test_synthetic_x3_repeat_reuses_the_first_pass_server_port(self):
        import json
        import threading
        from types import SimpleNamespace
        from unittest.mock import patch

        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            binary = root / "firmware.bin"
            binary.write_bytes(b"test")
            output = root / "captures"
            output.mkdir()
            ns = SimpleNamespace(binary=binary, device="x3", only="full-refresh-repeat",
                                 x3_baseline="e2e", timeout=30, trace=False)
            ports = []

            def proxy(_wrong, _ports=None, listen_port=0):
                ports.append(listen_port)
                return SimpleNamespace(server_address=("127.0.0.1", listen_port or 41000),
                                       state=SimpleNamespace(lock=threading.Lock(), entries=[]),
                                       guest_requests=0, guest_401=0,
                                       shutdown=lambda: None, server_close=lambda: None)

            def drive(_args, _binary, scenario, _command, *_rest):
                folder = output / scenario
                folder.mkdir(exist_ok=True)
                (folder / "firmware.log").write_text("[100] [BSC] Delta committed: books=1\n")
                return {"ok": True, "reasons": [], "identityInterruptions": [], "scenario": scenario,
                        "internalMin": 50000, "internalLargest": 30000, "psramMin": None,
                        "psramLargest": None,
                        "evidence": {"terminal": {"jobStartedGuestSeconds": 800.0}},
                        "diagnostics": {"networkEvents": [{"events": ["wifi-joined"]}]}}

            with (
                patch.object(m, "BASE", root),
                patch.object(m, "SUPERVISOR", None),
                patch.object(m, "fresh", side_effect=lambda state, device: (state / device).mkdir(parents=True)),
                patch.object(m, "clone", side_effect=lambda _s, target: target.mkdir(parents=True)),
                patch.object(m, "arguments", side_effect=lambda state, device, *_a: SimpleNamespace(state=state, device=device)),
                patch.object(m, "start_test_proxy", side_effect=proxy),
                patch.object(m, "seed"),
                patch.object(m.r, "provision_emulator_wifi", return_value={}),
                patch.object(m, "seed_011_saved_networks"),
                patch.object(m, "written_by_011", return_value=True),
                patch.object(m, "drive", side_effect=drive),
            ):
                m.run_all(ns, output, root / "states")
            summary = json.loads((output / "summary.json").read_text())
            self.assertEqual([x["scenario"] for x in summary["scenarios"]],
                             ["full-refresh", "full-refresh-repeat"])
            # No tailnet on the loopback fixture; the repeat answers on the
            # port the first pass saved in the reader's account.
            self.assertEqual(summary["scenarios"][1]["reasons"], [])
            self.assertEqual(ports, [0, 41000])

    def test_library_after_sync_opens_the_hub_on_the_first_pass_catalog(self):
        import json
        import threading
        from types import SimpleNamespace
        from unittest.mock import patch

        good = "[100] [BSC] Delta committed: books=1\n"
        failed = good + m.sanitize("[200] [ERR] [BSC] Cannot allocate saved catalog shelf workspace", parser) + "\n"
        hub = {"libraryEntered": True, "hubShelves": 0, "hubRowsShown": list(m.HUB_ROWS)}
        for only, log, evidence, reasons in (
            ("library-after-sync", good, hub, []),
            ("library-no-sync", good, hub, []),
            # Base 8108d6bbb on X3 after a 10,020-book sync: the hub could not
            # take its shelf workspace and the heap fell below the floors.
            ("library-after-sync", failed, {**hub, "hubShelves": None}, ["library-allocation-failed",
                                                                          "library-hub-not-shown"]),
            ("library-after-sync", good, {**hub, "hubRowsShown": ["Catalog"]}, ["library-hub-rows-missing"]),
        ):
            with self.subTest(only=only, reasons=reasons), tempfile.TemporaryDirectory() as temporary:
                root = Path(temporary)
                binary = root / "firmware.bin"
                binary.write_bytes(b"test")
                output = root / "captures"
                output.mkdir()
                ns = SimpleNamespace(binary=binary, device="x3", only=only,
                                     x3_baseline="e2e", timeout=30, trace=False)
                ports, steps, copies = [], [], []

                def proxy(_wrong, _ports=None, listen_port=0):
                    ports.append(listen_port)
                    return SimpleNamespace(server_address=("127.0.0.1", listen_port or 41000),
                                           state=SimpleNamespace(lock=threading.Lock(), entries=[]),
                                           guest_requests=0, guest_401=0,
                                           shutdown=lambda: None, server_close=lambda: None)

                def drive(_args, _binary, scenario, command, *_rest):
                    steps.append((scenario, command))
                    folder = output / scenario
                    folder.mkdir(exist_ok=True)
                    (folder / "firmware.log").write_text(log if scenario == only else good)
                    return {"ok": True, "reasons": [], "identityInterruptions": [], "scenario": scenario,
                            "internalMin": 50000, "internalLargest": 30000, "psramMin": None,
                            "psramLargest": None,
                            "evidence": evidence if scenario == only else {},
                            "diagnostics": {"networkEvents": [{"events": ["wifi-joined"]}]}}

                def clone(source, target):
                    copies.append((source, target))
                    target.mkdir(parents=True)

                with (
                    patch.object(m, "BASE", root),
                    patch.object(m, "SUPERVISOR", None),
                    patch.object(m, "fresh", side_effect=lambda state, device: (state / device).mkdir(parents=True)),
                    patch.object(m, "clone", side_effect=clone),
                    patch.object(m, "arguments", side_effect=lambda state, device, *_a: SimpleNamespace(state=state, device=device)),
                    patch.object(m, "start_test_proxy", side_effect=proxy),
                    patch.object(m, "seed"),
                    patch.object(m.r, "provision_emulator_wifi", return_value={}),
                    patch.object(m, "seed_011_saved_networks"),
                    patch.object(m, "written_by_011", return_value=True),
                    patch.object(m, "drive", side_effect=drive),
                    patch.object(m, "replace_saved_wifi_with_missing_ap") as no_wifi,
                    patch.object(m, "synthetic_copy_port", return_value=41000) as synthetic,
                ):
                    m.run_all(ns, output, root / "states")
                # The cloned synthetic state passes the origin/key checks before
                # it regains the marker that lets the hub be screenshotted.
                synthetic.assert_called_once_with(root / "states" / only, "x3", allow_x3=True,
                                                  require_marker=False)
                self.assertTrue((root / "states" / only / "x3" / "test-only").is_file())
                summary = json.loads((output / "summary.json").read_text())
                self.assertEqual([x["scenario"] for x in summary["scenarios"]], ["full-refresh", only])
                self.assertIn((only, [only]), steps)
                self.assertEqual(no_wifi.called, only == "library-no-sync")
                self.assertEqual(copies[-1], (root / "states/full-refresh/x3", root / "states" / only / "x3"))
                self.assertEqual(ports, [0, 41000])
                hub = summary["scenarios"][1]
                self.assertEqual(hub["reasons"], reasons)
                self.assertEqual(hub["ok"], not reasons)

    def test_library_after_sync_waits_for_boot_work_then_proves_scene_and_shelves(self):
        from types import SimpleNamespace

        for device, library, forbidden in (("x3", "press:up", "touch:"), ("x4pro", "touch:240,768", "press:back")):
            with self.subTest(device=device):
                sent = []
                log = ["[100] [ADMISSION] sync selected: x\n"]

                def command(_verb, *steps):
                    sent.extend(steps)
                    if "wait:30" in steps:  # The boot sync settles while we wait.
                        log[0] += "[900] [SYNC] result=0 catalog=1\n"
                    if library in steps:
                        log[0] += m.sanitize("[940] [INF] [BSLIST] Scene panel=1 root=0", parser) + "\n"
                        if device == "x3":
                            log[0] += m.sanitize("[941] [INF] [BSC] Library hub rows=4 shelves=0", parser) + "\n"
                    elif device == "x4pro" and any(x.startswith("wait:") for x in steps) and "Scene panel" in log[0] \
                            and "Library shelves" not in log[0]:
                        log[0] += m.sanitize("[990] [INF] [BSC] Library shelves discover=4/1 recent=4/1", parser) + "\n"
                    return ""

                session = SimpleNamespace(args=SimpleNamespace(device=device), command=command, log=lambda: log[0],
                                          capture=False)
                evidence = m.open_library_after_sync(session)
                # The X3 hub has no shelves (no PSRAM); the X4 Pro keeps both.
                self.assertEqual(evidence, {"libraryEntered": True, "attempts": 1, "hubShelves": 0} if device == "x3"
                                 else {"libraryEntered": True, "attempts": 1, "discover": 4, "discoverState": 1,
                                       "recent": 4, "recentState": 1})
                self.assertLess(sent.index("wait:30"), sent.index(library))
                self.assertFalse([x for x in sent if x.startswith(forbidden)])
                self.assertIn("heap:library-hub", sent)

    def test_library_after_sync_fails_without_a_scene_or_settled_shelves(self):
        from types import SimpleNamespace

        log = ["[100] [ADMISSION] sync selected: x\n[900] [SYNC] result=0 catalog=1\n"]
        session = SimpleNamespace(args=SimpleNamespace(device="x3"), command=lambda *_a: "", log=lambda: log[0],
                                  capture=False)
        with self.assertRaisesRegex(ValueError, "^library-not-entered$"):
            m.open_library_after_sync(session)
        log[0] += "[940] [INF] [BSLIST] Scene panel=1 root=0\n"

        for device, library, failure in (("x3", "press:up", "library-hub-not-shown"),
                                         ("x4pro", "touch:240,768", "library-shelves-not-settled")):
            def command(_verb, *steps, library=library):
                if library in steps:
                    log[0] += "[950] [INF] [BSLIST] Scene panel=1 root=0\n"
                return ""

            session.args.device = device
            session.command = command
            with self.subTest(device=device), self.assertRaisesRegex(ValueError, f"^{failure}$"):
                m.open_library_after_sync(session)
        self.assertEqual(set(m.LIBRARY_FAILURES),
                         {"library-not-entered", "library-shelves-not-settled", "library-hub-not-shown"})

    def test_library_qualification_per_model_and_expected_no_sync_error(self):
        shelves = {"libraryEntered": True, "discover": 4, "discoverState": 1, "recent": 4, "recentState": 1}
        good = "[100] [BSC] Delta committed: books=1\n"
        shelf_failure = "[200] [ERR] [BSC] Cannot allocate saved catalog shelf workspace\n"
        wifi = f"[300] [ERR] [BSS] {m.VISIBLE_SYNC_FAILURE}\n"
        for device, log, evidence, start, no_sync, reasons in (
            ("x4pro", good, shelves, [], False, []),
            ("x4pro", good + shelf_failure, shelves, [], False, ["library-shelf-allocation-failed"]),
            ("x4pro", good, {**shelves, "recent": 0, "recentState": 3}, [], False, ["library-shelves-not-ready"]),
            # The no-sync boot's one expected error line; any other still fails.
            ("x3", good + wifi, {"libraryEntered": True, "hubShelves": 0}, ["error-line"], True, []),
            ("x3", good + wifi + shelf_failure, {"libraryEntered": True, "hubShelves": 0}, ["error-line"], True,
             ["error-line", "library-allocation-failed"]),
            ("x3", good + wifi, {"libraryEntered": True, "hubShelves": 0}, ["error-line"], False, ["error-line"]),
        ):
            with self.subTest(device=device, reasons=reasons):
                result = {"reasons": list(start), "evidence": evidence}
                m.qualify_library_after_sync(result, log, device, no_sync)
                self.assertEqual(result["reasons"], reasons)
                self.assertEqual(result["ok"], not reasons)

    def test_repeat_request_waits_for_boot_sync_and_directory_preparation(self):
        synced = "[100] [ADMISSION] sync selected: x\n[900] [SYNC] result=0 catalog=1\n"
        self.assertFalse(m.boot_work_quiet("[100] [ADMISSION] sync selected: x\n"))
        self.assertTrue(m.boot_work_quiet(synced))
        # Build r12 starts directory preparation right after publication; the
        # first Settings tap then raced the preparation and the upgrade notice.
        started = synced + "[950] [INF] [BSQI] Start books=10020\n"
        self.assertFalse(m.boot_work_quiet(started))
        self.assertFalse(m.boot_work_quiet(started + "[960] [INF] [BSQI] Progress done=32 total=10020 phase=3\n"))
        self.assertTrue(m.boot_work_quiet(started + "[990] [INF] [BSQI] Stats slices=9 maxSliceMs=40 restored=0\n"))

    def test_repeat_request_uses_only_keys_each_model_has(self):
        from types import SimpleNamespace

        for device, forbidden in (("x4pro", "press:back"), ("x3", "touch:")):
            with self.subTest(device=device):
                sent = []
                log = ["[100] [ADMISSION] sync selected: x\n[900] [SYNC] result=0 catalog=1\n"]

                def command(_verb, *steps):
                    sent.extend(steps)
                    if any(x in ("touch:385,40", "press:down") for x in steps):
                        log[0] += m.sanitize("[940] [INF] [BSS] Home settings open", parser) + "\n"
                    if any(x in ("touch:180,381", "press:confirm") for x in steps):
                        log[0] += m.sanitize("[950] [INF] [BSS] Home settings sync row", parser) + "\n[950] [ADMISSION] sync selected: x\n"
                    return ""

                session = SimpleNamespace(args=SimpleNamespace(device=device), command=command,
                                          log=lambda: log[0])
                self.assertEqual(m.request_full_refresh(session)["priorJobs"], 1)
                self.assertFalse([x for x in sent if x.startswith(forbidden)])
                # Settings > Full refresh is the fourth row on both models.
                self.assertIn("touch:180,381" if device == "x4pro" else "press:confirm", sent)
                # Two upgrade screens (News, then the notice) each take a Back
                # before Settings; one Back left the notice eating the taps.
                back = "touch:45,30" if device == "x4pro" else "press:back"
                first_settings = sent.index("touch:385,40" if device == "x4pro" else "press:right")
                self.assertEqual(sent[:first_settings].count(back), 2)

    def _blind_request(self, lose):
        """Drive request_full_refresh on X4 Pro; lose(steps, log) may drop a tap."""
        from types import SimpleNamespace

        sent, log = [], ["[100] [ADMISSION] sync selected: x\n[900] [SYNC] result=0 catalog=1\n"]

        def command(_verb, *steps):
            sent.extend(steps)
            if lose(steps, sent):
                return ""
            if "touch:385,40" in steps:
                log[0] += m.sanitize("[940] [INF] [BSS] Home settings open", parser) + "\n"
            if "touch:180,381" in steps:
                log[0] += m.sanitize("[950] [INF] [BSS] Home settings sync row", parser) + "\n"
                if lose(("job",), sent) is not True:
                    log[0] += "[960] [ADMISSION] sync selected: x\n"
            return ""

        session = SimpleNamespace(args=SimpleNamespace(device="x4pro"), command=command, log=lambda: log[0])
        return m.request_full_refresh(session), sent

    def test_repeat_request_retries_a_blind_step_that_did_not_land(self):
        # Build r12: the menu opened (Home logged its tap) but the Sync row tap
        # left no trace and the case failed as not observed. Signed states
        # cannot capture screens; the route now proves each step from the log.
        lost = []

        def lose(steps, sent):
            if "touch:180,381" in steps and not lost:
                lost.append(steps)
                return True
            return False

        result, sent = self._blind_request(lose)
        self.assertEqual(result["attempts"], 2)
        self.assertEqual(sent.count("touch:180,381"), 2)
        # The retry starts from Home again, never taps the row blind.
        self.assertEqual(sent.count("press:home"), 2)

    def test_repeat_request_fails_when_menu_never_opens(self):
        with self.assertRaisesRegex(ValueError, "^full-refresh-request-not-observed$"):
            self._blind_request(lambda steps, _sent: "touch:385,40" in steps)

    def test_repeat_request_row_without_a_job_is_its_own_failure(self):
        # The row took the input, so a missing job is firmware, not navigation.
        with self.assertRaisesRegex(ValueError, "^full-refresh-request-not-admitted$"):
            self._blind_request(lambda steps, _sent: steps == ("job",))
        self.assertIn("full-refresh-request-not-admitted", m.REQUEST_FAILURES)

    def test_repeat_request_markers_pass_the_privacy_filter(self):
        # The markers are exact Bootstrap.cpp literals, the only INF prose kept.
        self.assertIn("Home settings open", m.LITERALS)
        self.assertIn("Home settings sync row", m.LITERALS)

    def test_repeat_full_refresh_needs_a_passing_first_pass(self):
        import json
        from types import SimpleNamespace
        from unittest.mock import patch

        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            binary = root / "firmware.bin"
            binary.write_bytes(b"test")
            output = root / "captures"
            output.mkdir()
            (root / "emu/snapshots/x4pro/signed-in").mkdir(parents=True)
            ns = SimpleNamespace(binary=binary, device="x4pro", only="full-refresh-repeat",
                                 x3_baseline="signed", timeout=30, trace=False)
            failed = {"ok": False, "reasons": ["psram-floor"], "identityInterruptions": [],
                      "scenario": "full-refresh",
                      "diagnostics": {"networkEvents": [{"events": ["wireguard-ready", "wifi-joined"]}]}}
            with (
                patch.object(m, "BASE", root),
                patch.object(m.host_diag, "acquire_identity", return_value=SimpleNamespace(close=lambda: None)),
                patch.object(m.host_diag, "wait_signed_identity"),
                patch.object(m, "SUPERVISOR", None),
                patch.object(m, "clone"),
                patch.object(m, "arguments", return_value=SimpleNamespace()),
                patch.object(m.r, "provision_emulator_wifi", return_value={}),
                patch.object(m, "seed_011_saved_networks"),
                patch.object(m, "written_by_011", return_value=True),
                patch.object(m.host_diag, "acquire_legacy_identity", return_value=__import__("contextlib").ExitStack()),
                patch.object(m, "drive", return_value=failed),
            ):
                self.assertEqual(m.run_all(ns, output, root / "states"), 1)
            summary = json.loads((output / "summary.json").read_text())
            self.assertFalse(summary["ok"])
            self.assertEqual([x["scenario"] for x in summary["scenarios"]], ["full-refresh"])

    def test_incomplete_heap_is_not_a_floor_measurement(self):
        import json
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            (root / "heaps").mkdir()
            (root / "run.jsonl").write_text(json.dumps({"step": "heap", "ok": True,
                "name": "terminal", "guest_ms": 42}) + "\n")
            (root / "heaps/terminal.json").write_text(json.dumps({"missing": 1, "heaps": [
                {"caps": ["INTERNAL"], "infoMinFree": 4, "largest": 2}]}))
            self.assertEqual(m.numeric_heap_timeline(root), [{"name": "terminal", "guestMs": 42,
                             "complete": False, "missingRegions": 1}])

    def test_sdk_heap_proof_is_numeric_and_rejects_private_suffix(self):
        line = "[12] [INF] [ADMISSION] Heap proof: internalMin=33180 integrity=1"
        safe = m.sanitize(line, parser)
        self.assertIn("internalMin=33180 integrity=1", safe)
        self.assertEqual(m.sanitize(safe, parser), safe)
        self.assertNotIn("PRIVATE", m.sanitize(line + " PRIVATE", parser) or "")

    def test_tunnel_state_is_numeric_and_rejects_private_suffix(self):
        line = "[12] tailnet: Session state=3 internal=70000 largest=31000"
        safe = m.sanitize(line, parser)
        self.assertIn("[TAILNET-STATE] 3 70000 31000", safe)
        self.assertEqual(m.sanitize(safe, parser), safe)
        self.assertNotIn("TAILNET-STATE", m.sanitize(line + " PRIVATE", parser) or "")

    def test_sdk_publication_fragmentation_cannot_hide_behind_heap_walk(self):
        log = ("[ADMISSION] Heap proof: internalMin=33180 integrity=1\n"
               "[ADMISSION] sync published: internal free=35000 largest=13300 psram free=0 stack never-used=2048 bytes")
        evidence, reasons = m.sdk_heap_evidence(log, 32768, 16384)
        self.assertEqual(evidence['internalLargest'], 13300)
        self.assertEqual(reasons, ['largest-block-floor'])
        self.assertEqual(m.sdk_heap_evidence(log.replace('13300', '17396'), 32768, 16384)[1], [])

    def test_hard_guest_time_budget_stops_a_live_refresh_despite_progress(self):
        result = self.monitor_samples([(1801000, 5, 9000, 80, 1, "")])
        self.assertFalse(result["complete"])
        self.assertEqual(result["reason"], "refresh-hard-time-budget")
        missing = self.monitor_samples([(1801000, 5, 9000, 80, 1, "")], anchored=False)
        self.assertEqual(missing["reason"], "refresh-hard-time-budget")

    def test_fixture_preflight_rejects_inconsistent_database_without_saving_rows(self):
        class Device:
            calls = 0
            inconsistent = False
            def call(self, method, path):
                self.calls += 1
                page = int(path.rsplit("=", 1)[1])
                total = 0 if self.inconsistent and page == 51 else 10020
                return {"total": total, "page": page, "size": 100,
                        "items": [{"private": "PRIVATE"}] * (20 if page == 101 else 100)}
        import json
        device = Device()
        proof = m.fixture_catalog_shape(device)
        self.assertEqual(proof, {"books": 10020, "samples": [
            {"page": 1, "items": 100}, {"page": 51, "items": 100}, {"page": 101, "items": 20}]})
        self.assertNotIn("PRIVATE", json.dumps(proof))
        self.assertEqual(device.calls, 3)
        device.inconsistent = True
        with self.assertRaisesRegex(ValueError, "^synthetic catalog preflight failed$"):
            m.fixture_catalog_shape(device)

    def test_guest_time_gate_bounds_first_job_and_rejects_missing_clock(self):
        for device, limit in (("x4pro", 900), ("x3", 1800)):
            for elapsed, expected in ((limit, True), (limit + .001, False)):
                evidence = {"terminal": {"jobStartedGuestSeconds": 10,
                                        "guestSeconds": elapsed}}
                timing = m.qualify_refresh_time(evidence, device)
                self.assertEqual(timing["ok"], expected)
                self.assertEqual(timing["elapsedGuestSeconds"], elapsed)
                self.assertEqual(timing["selectedToTerminalGuestSeconds"], elapsed - 10)
            # A late selection marker must not hide recovery or startup time.
            evidence = {"terminal": {"jobStartedGuestSeconds": 100, "guestSeconds": limit + 5}}
            self.assertFalse(m.qualify_refresh_time(evidence, device)["ok"])
            for end in (None, True, float("nan"), float("inf"), 9):
                evidence = {"terminal": {"jobStartedGuestSeconds": 10, "guestSeconds": end}}
                self.assertFalse(m.qualify_refresh_time(evidence, device)["ok"])
            self.assertFalse(m.qualify_refresh_time({}, device)["ok"])

    def test_fixture_requires_disposable_completed_large_shape(self):
        import json
        from unittest.mock import patch
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            state = root / "emu-runs" / "shape"
            state.mkdir(parents=True)
            (state / "ready").touch()
            (state / "numeric-summary.json").write_text(json.dumps({"books": 10020}))
            ports = {"app": 12345, "proxy": 12346}
            (state / "ports.json").write_text(json.dumps(ports))
            with patch.object(m, "BASE", root):
                self.assertEqual(m.fixture_ports(state), ports)
                for count in (10019, True, "10020"):
                    (state / "numeric-summary.json").write_text(json.dumps({"books": count}))
                    with self.assertRaises(ValueError): m.fixture_ports(state)
                with self.assertRaises(ValueError): m.fixture_ports(root / "emu")

    def test_refresh_ledger_is_numeric_only_and_idempotent(self):
        groups = {
            "RHT12": ["phase", "connections", "handshakes"],
            "R012": ["phase", "us", "cpuUs", "httpUs", "requests", "received"],
            "RIO12": ["phase", "halUs", "reads", "readBytes", "writes", "writeBytes"],
            "RFS12": ["phase", "opens", "metadata", "seeks", "closes", "syncs"],
        }
        for marker, fields in groups.items():
            body = marker + " " + " ".join(field + "=1" for field in fields)
            safe = "[123] [REFRESH] " + body
            self.assertEqual(m.sanitize("[123] [BSS] " + body, parser), safe)
            self.assertEqual(m.sanitize(safe, parser), safe)
            self.assertNotIn("PRIVATE", m.sanitize(safe + " PRIVATE", parser))
            self.assertNotIn(
                "PRIVATE",
                m.sanitize(safe.replace("phase=1", "phase=PRIVATE", 1), parser),
            )

    def test_long_host_wait_keeps_sixty_second_guest_stall_deadline(self):
        import json
        from types import SimpleNamespace
        from unittest.mock import patch

        class Session:
            args = SimpleNamespace(timeout=14400)
            calls = 0

            def log(self):
                return ""

            def command(self, *args):
                guest = 0 if self.calls == 0 else 61000
                self.calls += 1
                return "\n".join(
                    json.dumps({"step": "hmp", "guest_ms": guest, "output": output})
                    for output in ("0x1000: 2 2 0 0 0 0 1", "0x1000: 2")
                )

        with tempfile.TemporaryDirectory() as temporary:
            session = Session()
            with patch.object(m, "progress_address", return_value=0x1000):
                result = m.refresh_monitor(session, Path("unused.bin"), Path(temporary))
            self.assertFalse(result["complete"])
            self.assertEqual(result["reason"], "progress-stalled")
            self.assertEqual(session.calls, 2)

    def monitor_samples(self, frames, anchored=True):
        import json
        from types import SimpleNamespace
        from unittest.mock import patch

        class Session:
            args = SimpleNamespace(timeout=14400)
            position = -1

            def command(self, *args):
                self.position += 1
                guest, phase, done, percent, running, _log = frames[self.position]
                return "\n".join(
                    json.dumps({"step": "hmp", "guest_ms": guest, "output": value})
                    for value in (
                        f"0x1000: 2 {phase} {done} 10020 0 {percent} {running}",
                        "0x1000: 2",
                    )
                )

            def log(self):
                entry = "[2000] [ADMISSION] sync selected: internal free=60000 largest=30000 psram free=7000000 stack never-used=1000 bytes\n"
                return (entry if anchored else "") + (
                    frames[self.position][-1] if self.position >= 0 else ""
                )

        with (
            tempfile.TemporaryDirectory() as temporary,
            patch.object(m, "progress_address", return_value=0x1000),
        ):
            return m.refresh_monitor(Session(), Path("unused.bin"), Path(temporary))

    def test_main_loop_completion_survives_cleared_terminal_view(self):
        result = self.monitor_samples(
            [
                (5000, 5, 49980, 97, 1, ""),
                (10000, 0, 0, 0, 0, "[8000] [SYNC] result=0 catalog=1"),
            ]
        )
        self.assertTrue(result["complete"])
        self.assertTrue(result["terminal"]["progressCleared"])
        self.assertEqual(
            result["samples"][-1]["phase"], 0
        )  # Do not fabricate Complete.

    def test_worker_complete_waits_for_main_loop_adoption(self):
        result = self.monitor_samples(
            [
                (5000, 5, 49980, 97, 1, ""),
                (10000, 6, 10020, 100, 0, ""),
                (15000, 0, 0, 0, 0, "[12000] [SYNC] result=0 catalog=1"),
            ]
        )
        self.assertTrue(result["complete"])
        self.assertEqual(len(result["samples"]), 3)

    def test_stale_success_cannot_qualify_unsettled_worker(self):
        old = "[1000] [SYNC] result=0 catalog=1"
        result = self.monitor_samples(
            [
                (5000, 5, 49980, 97, 1, old),
                (10000, 6, 10020, 100, 0, old),
                (71000, 6, 10020, 100, 0, old),
            ]
        )
        self.assertFalse(result["complete"])
        self.assertEqual(result["reason"], "progress-stalled")

    def test_latest_main_loop_failure_or_missing_catalog_rejects_success(self):
        for terminal in (
            "[8000] [SYNC] result=5 catalog=0",
            "[8000] [SYNC] result=0 catalog=0",
        ):
            with self.subTest(terminal=terminal):
                result = self.monitor_samples(
                    [
                        (5000, 5, 49980, 97, 1, "[1000] [SYNC] result=0 catalog=1"),
                        (
                            10000,
                            0,
                            0,
                            0,
                            0,
                            "[1000] [SYNC] result=0 catalog=1\n" + terminal,
                        ),
                    ]
                )
                self.assertFalse(result["complete"])
                self.assertEqual(result["reason"], "refresh-terminal-failed")

    def test_target_completion_survives_next_periodic_job_start(self):
        result = self.monitor_samples(
            [
                (5000, 5, 49980, 97, 1, ""),
                (
                    10000,
                    2,
                    200,
                    0,
                    1,
                    "[8000] [SYNC] result=0 catalog=1\n[9000] [ADMISSION] sync selected: internal free=60000",
                ),
            ]
        )
        self.assertTrue(result["complete"])
        self.assertTrue(result["terminal"]["sampleRunning"])
        self.assertEqual(result["terminal"]["jobStartedGuestSeconds"], 2)

    def test_later_success_cannot_hide_target_failure(self):
        result = self.monitor_samples(
            [
                (5000, 5, 49980, 97, 1, ""),
                (
                    15000,
                    0,
                    0,
                    0,
                    0,
                    "[8000] [SYNC] result=5 catalog=0\n[9000] [ADMISSION] sync selected: internal free=60000\n[12000] [SYNC] result=0 catalog=1",
                ),
            ]
        )
        self.assertFalse(result["complete"])
        self.assertEqual(result["terminal"]["result"], 5)

    def test_unanchored_success_cannot_qualify_a_refresh(self):
        result = self.monitor_samples(
            [
                (5000, 0, 0, 0, 0, "[3000] [SYNC] result=0 catalog=1"),
                (66000, 0, 0, 0, 0, "[3000] [SYNC] result=0 catalog=1"),
            ],
            anchored=False,
        )
        self.assertFalse(result["complete"])
        self.assertEqual(result["reason"], "progress-stalled")

    def test_fast_boot_completion_has_no_required_active_sample(self):
        result = self.monitor_samples(
            [
                (5000, 0, 0, 0, 0, "[3000] [SYNC] result=0 catalog=1"),
            ]
        )
        self.assertTrue(result["complete"])

    def test_interrupted_old_boot_retries_fresh_before_updated_app(self):
        import json
        from types import SimpleNamespace
        from unittest.mock import patch

        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            binary = root / "firmware.bin"
            binary.write_bytes(b"test")
            output = root / "captures"
            output.mkdir()
            (root / "emu/snapshots/x4pro/signed-in").mkdir(parents=True)
            ns = SimpleNamespace(
                binary=binary,
                device="x4pro",
                only="upgrade",
                x3_baseline="signed",
                timeout=30,
                trace=False,
            )
            args = SimpleNamespace()
            interrupted = {
                "ok": False,
                "reasons": ["shared-identity-interference"],
                "identityInterruptions": [{"controller": 123}],
            }

            def clean():
                return {
                    "ok": True,
                    "reasons": [],
                    "identityInterruptions": [],
                    "diagnostics": {"networkEvents": [{"events": ["wireguard-ready", "wifi-joined"]}]},
                }

            outcomes = [interrupted, clean(), clean(), clean()]

            def drive(*call):
                scenario = call[2]
                folder = output / scenario
                folder.mkdir(exist_ok=True)
                (folder / "firmware.log").write_text(upgrade_log(scenario))
                return dict(outcomes.pop(0), scenario=scenario)

            def clone(_source, target):
                target.mkdir(parents=True)

            with (
                patch.object(m, "BASE", root),
                patch.object(m.host_diag, "acquire_identity", return_value=SimpleNamespace(close=lambda: None)),
                patch.object(m, "SUPERVISOR", None),
                patch.object(m, "clone", side_effect=clone) as copies,
                patch.object(m, "arguments", return_value=args),
                patch.object(m.r, "provision_emulator_wifi", return_value={}),
                patch.object(m, "seed_011_saved_networks"),
                patch.object(m, "written_by_011", return_value=True),
                patch.object(m.host_diag, "acquire_legacy_identity", return_value=__import__("contextlib").ExitStack()),
                patch.object(m, "drive", side_effect=drive) as drives,
            ):
                self.assertEqual(m.run_all(ns, output, root / "states"), 1)
            self.assertEqual(
                [call.args[2] for call in drives.call_args_list],
                ["upgrade-old", "upgrade-old", "upgrade", "upgrade-reboot"],
            )
            self.assertEqual(copies.call_count, 2)
            summary = json.loads((output / "summary.json").read_text())
            self.assertTrue(summary["ok"])
            self.assertTrue(summary["scenarios"][0]["signedInAfterReboot"])
            self.assertEqual(len(summary["scenarios"]), 1)
            self.assertTrue(summary["scenarios"][0]["oldBootOk"])
            rejected = summary["inconclusiveAttempts"][0]
            self.assertEqual(
                rejected["identityInterruptions"], interrupted["identityInterruptions"]
            )
            self.assertFalse(rejected["oldBootOk"])
            self.assertTrue((output / rejected["artifact"] / "result.json").is_file())
            self.assertTrue((root / "states" / rejected["artifact"] / "x4pro").is_dir())

    def run_upgrade(self, device, reboot_log, written=True, events=("wireguard-ready", "wifi-joined")):
        import json
        from types import SimpleNamespace
        from unittest.mock import patch

        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            binary = root / "firmware.bin"
            binary.write_bytes(b"test")
            output = root / "captures"
            output.mkdir()
            (root / "emu/snapshots" / device / "signed-in").mkdir(parents=True)
            ns = SimpleNamespace(binary=binary, device=device, only="upgrade",
                                 x3_baseline="signed", timeout=30, trace=False)
            olds = []

            def drive(args, firmware, scenario, *_rest, **_kw):
                if scenario.endswith("-old"):
                    olds.append(Path(firmware).relative_to(root).as_posix())
                folder = output / scenario
                folder.mkdir(exist_ok=True)
                log = reboot_log if scenario == "upgrade-reboot" else upgrade_log(scenario)
                (folder / "firmware.log").write_text(log)
                return {"ok": True, "reasons": [], "identityInterruptions": [], "scenario": scenario,
                        "diagnostics": {"networkEvents": [{"events": list(events)}]}}

            with (
                patch.object(m, "BASE", root),
                patch.object(m.host_diag, "acquire_identity", return_value=SimpleNamespace(close=lambda: None)),
                patch.object(m, "SUPERVISOR", None),
                patch.object(m, "clone", side_effect=lambda _s, t: t.mkdir(parents=True)),
                patch.object(m, "arguments", return_value=SimpleNamespace()),
                patch.object(m.r, "provision_emulator_wifi", return_value={}),
                patch.object(m, "seed_011_saved_networks"),
                patch.object(m, "written_by_011", return_value=written),
                patch.object(m, "drive", side_effect=drive),
            ):
                code = m.run_all(ns, output, root / "states")
            return code, json.loads((output / "summary.json").read_text()), olds

    def test_upgrade_starts_from_stable_0114_firmware_on_both_models(self):
        for device, name in (("x4pro", "firmware-x4-pro-v2.0.0.1166"), ("x3", "firmware-x3-x4-v2.0.0.1166")):
            code, summary, olds = self.run_upgrade(device, upgrade_log("upgrade-reboot"))
            self.assertTrue(summary["ok"], device)  # --only always exits 1
            self.assertTrue(summary["scenarios"][0]["signedInAfterReboot"], device)
            self.assertEqual(len(olds), 1)
            self.assertIn("dl/xteink-1166/", olds[0])
            self.assertIn(name, olds[0])

    def test_upgrade_requires_011_written_wifi_that_joins(self):
        # #147's scenario started from 1142 state holding only the open AP, so
        # the 0.11 saved-network shapes (octet password, retained unreadable
        # profile) never reached the import and Wi-Fi was never required.
        for device in ("x4pro", "x3"):
            _, summary, _ = self.run_upgrade(device, upgrade_log("upgrade-reboot"), written=False)
            self.assertFalse(summary["ok"], device)
            self.assertIn("011-saved-networks-not-seeded", summary["scenarios"][0]["reasons"])
            _, summary, _ = self.run_upgrade(device, upgrade_log("upgrade-reboot"), events=("wireguard-ready",))
            self.assertFalse(summary["ok"], device)
            self.assertIn("retained-wifi-not-connected", summary["scenarios"][0]["reasons"])

    def test_011_saved_networks_survive_old_boot(self):
        import json
        from types import SimpleNamespace
        from unittest.mock import patch

        args = SimpleNamespace(state=Path("/state"), device="x4pro")
        rows = m.saved_011_rows()
        self.assertFalse(any(row["password_obf"] == "not-base64!" for row in rows))
        self.assertTrue(any(row["ssid"] == "synthetic-octets" for row in rows))
        self.assertTrue(any(row["ssid"] == "PICSimLabWifi" for row in rows))
        for state, expected in (({"credentials": rows}, True),
                                ({"credentials": rows[1:]}, False),
                                ({"credentials": rows + [{"ssid": "x", "password": "y"}]}, False)):
            with patch.object(m, "quiet", return_value=json.dumps(state)):
                self.assertEqual(m.written_by_011(args), expected)

    def test_upgrade_that_signs_out_on_next_boot_fails(self):
        # The device log after flashing 0.12 over 0.11.4: snapshots listed,
        # then activation refused and the reader came up signed out.
        signed_out = (
            "[552] [IMPORT] BookOrbit saved snapshot\n[552] [IMPORT] Wi-Fi saved snapshot\n"
            "[557] [ERR] [BSP] Publication candidate validation/close failed\n"
            "[560] [ERR] [BSA] Upgrade activation unavailable; sources retained and saved reading available\n"
        )
        _, summary, _ = self.run_upgrade("x4pro", signed_out)
        self.assertFalse(summary["ok"])
        scenario = summary["scenarios"][0]
        self.assertFalse(scenario["signedInAfterReboot"])
        self.assertIn("signed-out-after-reboot", scenario["reasons"])

    def test_saved_snapshot_outcome_survives_sanitization(self):
        safe = "[552] [IMPORT] BookOrbit saved snapshot"
        self.assertEqual(m.sanitize("[552] [INF] [BSA] BookOrbit import: saved snapshot", parser), safe)
        self.assertEqual(m.sanitize(safe, parser), safe)

    def test_genuine_firmware_failure_is_not_retried(self):
        import json
        from types import SimpleNamespace
        from unittest.mock import patch

        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            binary = root / "firmware.bin"
            binary.write_bytes(b"test")
            output = root / "captures"
            output.mkdir()
            (root / "emu/snapshots/x4pro/signed-in").mkdir(parents=True)
            ns = SimpleNamespace(
                binary=binary,
                device="x4pro",
                only="full-refresh",
                x3_baseline="signed",
                timeout=30,
                trace=False,
            )
            failed = {
                "ok": False,
                "reasons": ["internal-heap-floor"],
                "identityInterruptions": [],
                "scenario": "full-refresh",
                "diagnostics": {
                    "networkEvents": [{"events": ["wireguard-ready", "wifi-joined"]}]
                },
            }
            with (
                patch.object(m, "BASE", root),
                patch.object(m.host_diag, "acquire_identity", return_value=SimpleNamespace(close=lambda: None)),
                patch.object(m, "SUPERVISOR", None),
                patch.object(m, "clone"),
                patch.object(m, "arguments", return_value=SimpleNamespace()),
                patch.object(m.r, "provision_emulator_wifi", return_value={}),
                patch.object(m, "seed_011_saved_networks"),
                patch.object(m, "written_by_011", return_value=True),
                patch.object(m.host_diag, "acquire_legacy_identity", return_value=__import__("contextlib").ExitStack()),
                patch.object(m, "drive", return_value=failed) as drive,
            ):
                self.assertEqual(m.run_all(ns, output, root / "states"), 1)
            self.assertEqual(drive.call_count, 1)
            summary = json.loads((output / "summary.json").read_text())
            self.assertFalse(summary["ok"])
            self.assertEqual(summary["inconclusiveAttempts"], [])
            self.assertEqual(
                summary["scenarios"][0]["reasons"], ["internal-heap-floor"]
            )

    def test_interrupted_session_cannot_continue_but_cleanup_is_allowed(self):
        from types import SimpleNamespace
        from unittest.mock import patch

        owner = SimpleNamespace(identity_started=10)
        supervisor = SimpleNamespace(
            records_since=lambda _started: [{"controller": 123}]
        )
        with patch.object(m, "SUPERVISOR", supervisor):
            with self.assertRaises(m.r.LoopFailure):
                m.check_identity(owner)
            owner.identity_stopping = True
            m.check_identity(owner)

    def test_late_external_identity_invalidates_signed_session_with_numeric_receipt(self):
        from types import SimpleNamespace
        from unittest.mock import patch

        owner = SimpleNamespace(args=SimpleNamespace(signed_identity=True, state=Path("synthetic")),
                                identity_conflicts=[])
        with patch.object(m.host_diag, "external_signed_copies", return_value=[{"pid": 456, "sameSignedIdentity": True}]):
            with self.assertRaises(m.r.LoopFailure):
                m.check_identity(owner)
            self.assertEqual(owner.identity_conflicts[0]["peers"], [{"pid": 456, "sameSignedIdentity": True}])
            owner.identity_stopping = True
            m.check_identity(owner)

    def test_missing_binary_fails_before_scenario_setup(self):
        from types import SimpleNamespace

        with tempfile.TemporaryDirectory() as temporary:
            path = Path(temporary)
            args = SimpleNamespace(binary=path / "absent.bin", device="x4pro")
            with self.assertRaisesRegex(ValueError, "firmware binary absent"):
                m.run_all(args, path / "captures", path / "state")
            self.assertEqual(list(path.iterdir()), [])

    def test_delta_numbers_survive_real_log_prefix_and_second_sanitization(self):
        safe = "[123] [BSC] Delta committed: elapsedMs=102000 changed=0 removed=0 rows=10020"
        raw = safe.replace("[BSC]", "[INF] [BSC]")
        self.assertEqual(m.sanitize(raw, parser), safe)
        self.assertEqual(m.sanitize(safe, parser), safe)
        self.assertNotIn("private-name", m.sanitize(raw + " private-name", parser))
        self.assertNotIn("PRIVATE", m.sanitize(raw.replace("changed=0", "changed=PRIVATE"), parser))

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

    def test_wifi_rx_errors_preserve_only_exact_fixed_reasons(self):
        for reason in (
            "invalid Wi-Fi software packet length",
            "Wi-Fi software packet allocation refused",
            "Wi-Fi software packet copy refused",
        ):
            raw = "[123] E tailnet: " + reason
            safe = "[123] [ERR] [WIFI-RX] " + reason
            self.assertEqual(safe, m.sanitize(raw, parser))
            self.assertEqual(safe, m.sanitize(safe, parser))
            self.assertNotIn("private-name", m.sanitize(raw + " private-name", parser))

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
            with self.assertRaisesRegex(ValueError, "matching progress ELF required"):
                m.progress_address(binary)

    def test_missing_elf_fails_preflight_before_any_emulator(self):
        from types import SimpleNamespace

        with tempfile.TemporaryDirectory() as d:
            binary = Path(d) / "firmware.bin"
            binary.write_bytes(bytes(256))
            with self.assertRaisesRegex(ValueError, "matching progress ELF required"):
                m.progress_address(binary)
            from unittest.mock import patch

            with patch.object(m, "drive", side_effect=AssertionError("emulator started")):
                with self.assertRaisesRegex(ValueError, "matching progress ELF required"):
                    m.run_all(SimpleNamespace(binary=binary, device="x4pro"), Path(d), Path(d))

    def test_upgrade_sync_requires_a_visible_failure(self):
        # X4 Pro 0.12 after the 0.11 upgrade: the first sync joined no Wi-Fi,
        # made no request and settled without telling the reader anything.
        old = {"ok": True}
        base = "[IMPORT] BookOrbit imported\n[IMPORT] activation restored\n[IMPORT] service selected\n"
        silent = m.qualify_upgrade_sync({"reasons": []}, base, old)
        self.assertFalse(silent["ok"])
        self.assertIn("sync-failure-not-visible", silent["reasons"])
        line = "[24700] [ERR] " + m.VISIBLE_SYNC_FAILURE + "\n"
        shown = m.qualify_upgrade_sync({"reasons": ["error-line"]}, base + line, old)
        self.assertTrue(shown["ok"])
        other = m.qualify_upgrade_sync({"reasons": ["error-line"]}, base + line + "[9] [ERR] [X] other\n", old)
        self.assertEqual(other["reasons"], ["error-line"])
        self.assertFalse(m.qualify_upgrade_sync({"reasons": []}, m.VISIBLE_SYNC_FAILURE, old)["ok"])
        # The scenario never lets the firmware reach the user's server.
        self.assertNotIn("upgrade-sync", ("upgrade", "full-refresh", "full-refresh-repeat"))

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

    def test_each_model_runs_on_its_own_signed_state(self):
        """An X3 on the Pro's copy shared its tailnet node key and never
        connected (tcp-connect-failed from 12-09). Never clone another model."""
        import json
        from types import SimpleNamespace
        from unittest.mock import patch

        for device, present in (("x3", True), ("x3", False), ("x4pro", True)):
            with self.subTest(device=device, present=present), tempfile.TemporaryDirectory() as temporary:
                root = Path(temporary)
                binary = root / "firmware.bin"
                binary.write_bytes(b"test")
                output = root / "captures"
                output.mkdir()
                (root / "emu/snapshots/x4pro/signed-in").mkdir(parents=True)
                if present:
                    (root / "emu/snapshots" / device / "signed-in").mkdir(parents=True, exist_ok=True)
                copies = []

                def clone(source, target):
                    copies.append(source)
                    target.mkdir(parents=True)

                def drive(_args, _binary, scenario, *_rest):
                    (output / scenario).mkdir(exist_ok=True)
                    (output / scenario / "firmware.log").write_text("")
                    return {"ok": True, "reasons": [], "identityInterruptions": [], "scenario": scenario,
                            "evidence": {}, "internalMin": 50000, "internalLargest": 30000,
                            "psramMin": 5000000, "psramLargest": 4000000,
                            "diagnostics": {"networkEvents": [{"events": ["wireguard-ready", "wifi-joined"]}]}}

                ns = SimpleNamespace(binary=binary, device=device, only="full-refresh",
                                     x3_baseline="signed", timeout=30, trace=False)
                with (
                    patch.object(m, "BASE", root),
                    patch.object(m.host_diag, "acquire_identity", return_value=SimpleNamespace(close=lambda: None)),
                    patch.object(m.host_diag, "wait_signed_identity"),
                    patch.object(m, "SUPERVISOR", None),
                    patch.object(m, "clone", side_effect=clone),
                    patch.object(m, "arguments", return_value=SimpleNamespace()),
                    patch.object(m.r, "provision_emulator_wifi", return_value={}),
                    patch.object(m, "seed_011_saved_networks"),
                    patch.object(m, "written_by_011", return_value=True),
                    patch.object(m.host_diag, "acquire_legacy_identity", return_value=__import__("contextlib").ExitStack()),
                    patch.object(m, "drive", side_effect=drive),
                ):
                    m.run_all(ns, output, root / "states")
                summary = json.loads((output / "summary.json").read_text())
                self.assertEqual(copies, [root / "emu/snapshots" / device / "signed-in"] if present else [])
                first = summary["scenarios"][0]
                if not present:
                    self.assertFalse(first["ok"])
                    self.assertIn("matching-signed-in-baseline-unavailable", first["reasons"])


    def test_every_device_tour_reaches_book_details_through_on_card(self):
        # The tour opens the Library hub, then its On card tile, then a book;
        # each device's nav file must carry every step it uses.
        import json, re
        used = set(re.findall(r'nav\["(\w+)"\]', (ROOT / "tools/emu012").read_text()))
        self.assertIn("on_card", used)
        for device in ("x4pro", "x3"):
            nav = json.loads((ROOT / "tools/emu012-data" / (device + ".json")).read_text())
            self.assertEqual(used - set(nav), set(), device)
            self.assertTrue(nav["on_card"], device)

if __name__ == "__main__":
    unittest.main()
