"""Copied synthetic 10k checkpoint failure/cancel/Home regression scenarios."""
import json
import hashlib
import os
from pathlib import Path
import re
import sys
import struct
import threading


def prepare(m, state):
    native = state / "checkpoint-source"
    native.mkdir()
    image = str(state / "x4pro/sd.img") + "@@1048576"
    m.quiet(["mcopy", "-s", "-i", image, "::/.booksync", str(native)])
    binary = state / "checkpoint-fixture"
    sources = ["storage/ProjectionStore.cpp", "storage/Index.cpp", "storage/Identity.cpp",
               "storage/FilePublish.cpp", "server/bookorbit/SyncScopes.cpp", "storage/RecoveryStore.cpp"]
    command = [os.environ.get("CXX", "c++"), "-std=c++20", "-O2", "-Wno-deprecated-declarations",
               "-I" + str(m.ROOT / "test/host/catalog_jobs/posix"), "-I" + str(m.ROOT / "src"),
               "-I" + str(m.ROOT / "lib/Memory"), str(m.ROOT / "tools/emu012-data/checkpoint_fixture.cpp"),
               *[str(m.ROOT / "src/booksync" / name) for name in sources], "-o", str(binary)]
    if sys.platform != "darwin":
        command += ["-lcrypto"]
    m.quiet(command)
    proof = m.quiet([str(binary), str(native)]).strip()
    if proof != "published=10020 checkpoint=10000 feeds=2":
        raise ValueError("checkpoint-fixture-not-proven")
    # Only disposable projection/checkpoint files change, never account/NVS.
    for path in (native / ".booksync").iterdir():
        if path.name.startswith(("catalog-", "refresh.control", "recovery.v2")):
            m.quiet(["mcopy", "-o", "-i", image, str(path), "::/.booksync/" + path.name])
    # The recovery cases represent a reader returning to ordinary Home after
    # the completed upgrade. Acknowledge only the disposable copy's notice,
    # using Activation.cpp's BSR1 marker (no credential or projection edit).
    marker = b"BSR1"
    checksum = 2166136261
    for byte in marker:
        checksum = ((checksum ^ byte) * 16777619) & 0xffffffff
    notice = native / ".booksync/import/notice-done"
    notice.write_bytes(marker + struct.pack("<I", checksum))
    m.quiet(["mcopy", "-o", "-i", image, str(notice), "::/.booksync/import/notice-done"])
    return {"publishedBooks": 10020, "checkpointRows": 10000, "feeds": 2, "upgradeNoticeAcknowledged": True, "upgradeNewsAcknowledged": True,
            "preparationSHA256": hashlib.sha256(Path(__file__).read_bytes()).hexdigest(),
            "generatorSHA256": hashlib.sha256((m.ROOT / "tools/emu012-data/checkpoint_fixture.cpp").read_bytes()).hexdigest()}


def wait_dashboard(session):
    proxy = session.args.boot_sync_proxy
    for _ in range(60):
        with proxy.state.lock:
            received = proxy.guest_dashboard_requests
        if received:
            return proxy
        session.command("do", "wait:0.25")
    raise ValueError("boot-cancel-http-not-observed")


def observe(m, session, output, mode):
    cancel_at = None
    observed_at = None
    if mode == "cancel":
        # Back is the refresh screen's cancel route. Pro's physical Home key
        # toggles the light, so it cannot prove refresh cancellation.
        session.command("do", r"wait-log:sync selected")
        proxy = wait_dashboard(session)
        if re.search(r"\[SYNC\] result=\d+ catalog=[01]", session.log()):
            raise ValueError("boot-cancel-not-active")
        response = session.command("do", "mark:boot-sync-cancel", "touch:45,30")
        rows = [json.loads(line) for line in response.splitlines() if line.startswith("{")]
        stamps = [row["guest_ms"] for row in rows if type(row.get("guest_ms")) in (int, float)]
        if not stamps:
            raise ValueError("boot-cancel-clock-unavailable")
        cancel_at = min(stamps)
        proxy.dashboard_gate.set()
    elif mode == "home":
        # Leave Home while the boot worker owns storage. ActivityManager must
        # cancel/drain it before opening Library; then return through its result.
        proxy = wait_dashboard(session)
        scenes = len(m.SCENE.findall(session.log()))
        session.command("do", "touch:240,768", "wait:1")
        if not m.landed(session, m.SCENE, scenes, 10):
            raise ValueError("library-not-entered")
        session.command("do", "touch:60,53")
        proxy.dashboard_gate.set()
    if mode == "cancel":
        # Firmware millis resets on the USB-sleep boot; CLI guest_ms does not.
        # Bound observation on the same guest clock as the input mark instead
        # of subtracting timestamps from two different clock origins.
        for _ in range(20):
            response = session.command("do", "wait:0.1", "mark:boot-sync-drain")
            rows = [json.loads(line) for line in response.splitlines() if line.startswith("{")]
            stamps = [row["guest_ms"] for row in rows if type(row.get("guest_ms")) in (int, float)]
            if not stamps:
                raise ValueError("boot-cancel-clock-unavailable")
            observed_at = max(stamps)
            if re.search(r"\[SYNC\] result=\d+ catalog=[01]", session.log()):
                break
            if observed_at - cancel_at > 2000:
                raise ValueError("boot-cancel-not-prompt")
        else:
            raise ValueError("boot-sync-not-settled")
    else:
        for _ in range(12):
            log = session.log()
            if re.search(r"\[SYNC\] result=\d+ catalog=[01]", log):
                break
            session.command("do", "wait:5", "heap:boot-sync")
        else:
            raise ValueError("boot-sync-not-settled")
    terminal = re.search(r"\[SYNC\] result=(\d+) catalog=([01])", session.log())
    if mode == "failure" and terminal.groups() != ("6", "0"):
        raise ValueError("boot-failure-wrong-result")
    latency = cancel_latency(session.log(), cancel_at, observed_at) if mode == "cancel" else None
    reads = [int(n) for n in re.findall(r"\[REFRESH\] RIO12 phase=1 halUs=\d+ reads=(\d+)", session.log())]
    if mode == "failure" and any(n > 2000 for n in reads):
        raise ValueError("failed-clock-decoded-checkpoint")
    # Cancel closes Refresh itself; Home mode already returned from Library.
    # Only a finished failure screen still needs Back. A tap on Home here
    # would open its clock instead of testing card restoration.
    if mode == "failure":
        session.command("do", "touch:45,30", "wait:3")
    else:
        session.command("do", "wait:3")
    text, shot = m.capture_text(session, "boot-sync-home")
    if "Syncing library" in text or "Cards return when sync ends" in text:
        raise ValueError("home-cards-not-restored")
    if not re.search(m.HOME_TABS, text) or not re.search(
            r"Continue Reading|Also reading|Reading streak", text, re.IGNORECASE):
        raise ValueError("boot-sync-home-not-shown")
    m.r.shutil.copyfile(shot, output / "boot-sync-home.png")
    return {"settled": True, "homeRestored": True, "checkpointPhaseReads": reads,
            "cancelToSettlementGuestMsUpperBound": latency}


def cancel_latency(log, cancel_at, observed_at):
    terminal = re.search(r"\[(\d+)\] \[SYNC\] result=(\d+) catalog=([01])", log)
    if terminal is None or cancel_at is None or observed_at is None:
        raise ValueError("boot-cancel-clock-unavailable")
    if terminal.groups()[1:] != ("2", "0"):
        raise ValueError("boot-cancel-wrong-result")
    latency = observed_at - cancel_at
    if latency < 0:
        raise ValueError("boot-cancel-not-active")
    # Existing sleep-drain deadline, not an expanded progress/teardown budget.
    if latency > 2000:
        raise ValueError("boot-cancel-not-prompt")
    return latency


def qualify_failure(result, log, hits):
    result["injected503Responses"] = hits
    if not hits:
        result["reasons"].append("boot-failure-not-injected")
    # Only the deliberate dashboard rejection may be exempted. Keep every
    # other error, reset, progress and memory-floor failure from drive().
    errors = [line for line in log.splitlines() if "[ERR]" in line and "[GYR] SDK IMU not found" not in line]
    expected = re.compile(r"(?:\[\d+\] )?\[ERR\] \[CATALOG\] stopped=1 site=63\s*$")
    if hits and errors and all(expected.fullmatch(line) for line in errors):
        result["reasons"] = [reason for reason in result["reasons"] if reason != "error-line"]
    result["ok"] = not result["reasons"]


def run(m, ns, output, states):
    if ns.device != "x4pro" or ns.synthetic_state is None or ns.fixture_state is None:
        raise ValueError("boot-sync-requires-owned-pro-fixture")
    seed = states / "checkpoint"
    port = m.clone_synthetic(ns.synthetic_state, "x4pro", seed)
    proof = prepare(m, seed)
    results = []
    modes = (ns.boot_case,) if ns.boot_case else ("failure", "cancel", "home")
    for mode in modes:
        state = states / mode
        m.clone_synthetic(seed, "x4pro", state)
        if mode == "home":
            m.quiet(["mdel", "-i", str(state / "x4pro/sd.img") + "@@1048576",
                     "::/.booksync/refresh.control*", "::/.booksync/catalog-*.stage*"])
        proxy = m.start_test_proxy(False, m.fixture_ports(ns.fixture_state), port)
        try:
            if mode == "failure":
                proxy.state.set_rules([{"match": {"path": "^/api/v1/koreader/plugin/catalog/dashboard$"},
                                        "action": "status", "status": 503, "body": "{}"}])
            if mode in ("cancel", "home"):
                proxy.dashboard_gate = threading.Event()
            args = m.arguments(state, "x4pro", output, ns.binary.resolve(), True, ns.timeout)
            args.signed_identity = False
            args.boot_sync_mode = mode
            args.boot_sync_proxy = proxy
            result = m.drive(args, ns.binary.resolve(), "boot-sync-" + mode, ["boot-sync-" + mode])
            result["checkpointFixture"] = proof
            if mode == "cancel":
                result["heldDashboardRequests"] = proxy.guest_dashboard_requests
            if mode == "failure":
                with proxy.state.lock:
                    hits = sum(1 for row in proxy.state.entries if row.get("status") == 503)
                qualify_failure(result, (output / ("boot-sync-" + mode) / "firmware.log").read_text(), hits)
            m.write_result(output, "boot-sync-" + mode, result)
            results.append(result)
            if not result["ok"] and not ns.baseline:
                break
        finally:
            if proxy.dashboard_gate is not None:
                proxy.dashboard_gate.set()
            proxy.shutdown()
            proxy.server_close()
    accepted = len(results) == len(modes) and all(r["ok"] for r in results) and not ns.baseline
    (output / "summary.json").write_text(json.dumps({"ok": accepted, "baselineOnly": ns.baseline, "selectedCases": list(modes),
                                                     "scenarios": results}, indent=2) + "\n")
    return 0 if accepted else 1
