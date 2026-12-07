"""Observe and respect the existing copied-identity isolation controller."""

import json
import os
import re
import select
import subprocess
import tempfile
import time
from pathlib import Path


def observe_exit(process, output, stop_request):
    """Record the first observed exit, before teardown can obscure its cause."""
    poll = process.poll
    recorded = False

    def observed():
        nonlocal recorded
        code = poll()
        if code is not None and not recorded:
            recorded = True
            Path(output).write_text(
                json.dumps(
                    {
                        "code": code,
                        "beforeStopRequest": not Path(stop_request).exists(),
                    }
                )
                + "\n"
            )
        return code

    process.poll = observed
    return process


def control_failures(rows):
    """Project CLI failures without retaining its error text or log tail."""
    failures = []
    for row in rows:
        message = row.get("error")
        if not isinstance(message, str):
            continue
        clock = re.fullmatch(
            r"the guest clock did not advance (\d+(?:\.\d+)?) ms within (\d+) s", message
        )
        if clock:
            failures.append({"kind": "guest-clock-host-timeout",
                             "guestMilliseconds": float(clock[1]), "hostSeconds": int(clock[2])})
        else:
            kind = "unclassified"
            for prefix, label in (
                ("the guest crashed:", "guest-crash"),
                ("the emulator is no longer running:", "emulator-not-running"),
                ("the session closed the connection", "session-closed"),
            ):
                if message.startswith(prefix):
                    kind = label
                    break
            failures.append({"kind": kind})
    return failures


def write_control_probe(monitor, directory):
    """Read status, clock and executable PCs; never retain register contents."""
    output = Path(directory) / "control-probe.json"
    result = {}
    try:
        status = monitor.call("query-status")
        result["running"] = status.get("running") is True
        result["guestNanoseconds"] = monitor.call(
            "qom-get", path="/objects/eink-clock", property="ns"
        )
        result["deepSleep"] = monitor.call(
            "qom-get", path="/machine/soc/rtc_cntl", property="deep-sleep"
        ) is True
        result["codePCs"] = []
        cpus = monitor.call("query-cpus-fast")
        indexes = sorted({row["cpu-index"] for row in cpus
                          if type(row.get("cpu-index")) is int and 0 <= row["cpu-index"] <= 1})
        for cpu in indexes:
            # QMP creates a new HMP context for every call; CPU selection is
            # an argument, not persistent monitor state.
            registers = monitor.call("human-monitor-command", **{
                "command-line": "info registers", "cpu-index": cpu})
            match = re.search(r"\bPC\s*[:=]\s*(?:0x)?([0-9a-fA-F]{8})\b", registers)
            pc = int(match[1], 16) if match else 0
            result["codePCs"].append(pc if 0x40000000 <= pc < 0x43000000 else None)
            saved = {}
            for name in ("EPC1", "EPC2", "EPC3", "EPC4", "EPC5", "EPC6", "EPC7"):
                match = re.search(r"\b" + name + r"\s*[:=]\s*(?:0x)?([0-9a-fA-F]{8})\b", registers)
                value = int(match[1], 16) if match else 0
                if 0x40000000 <= value < 0x43000000:
                    saved[name] = value
            if saved:
                result.setdefault("savedExceptionPCs", []).append({"cpu": cpu, "pcs": saved})
            cause = re.search(r"\bEXCCAUSE\s*[:=]\s*(?:0x)?([0-9a-fA-F]{8})\b", registers)
            if cause and int(cause[1], 16) < 64:
                result.setdefault("exceptionCauses", []).append({"cpu": cpu, "cause": int(cause[1], 16)})
    except (OSError, ValueError, TypeError, KeyError, AttributeError):
        result["monitorFailure"] = True
    temporary = output.with_suffix(".tmp")
    temporary.write_text(json.dumps(result) + "\n")
    temporary.replace(output)


def processes():
    result = subprocess.run(
        ["ps", "-axo", "pid=,ppid=,pgid=,stat="],
        capture_output=True, text=True, check=True, timeout=2,
    )
    rows = {}
    for line in result.stdout.splitlines():
        fields = line.split()
        if len(fields) == 4 and all(x.isdigit() for x in fields[:3]):
            pid, parent, group = map(int, fields[:3])
            rows[pid] = (parent, group, fields[3])
    return rows


def active_isolations(folder=Path("/tmp")):
    """Read only known controller receipts; stale files cannot block."""
    active = []
    for path in folder.glob("booksync-r11-isolation-v2-*.json"):
        match = re.fullmatch(r"booksync-r11-isolation-v2-(\d+)\.json", path.name)
        if not match:
            continue
        pid = int(match[1])
        result = subprocess.run(
            ["ps", "-p", str(pid), "-o", "args="],
            capture_output=True, text=True, check=False, timeout=2,
        )
        if result.returncode or "booksync-r11-isolated-gate" not in result.stdout:
            continue
        try:
            paused = json.loads(path.read_text())
            ids = {int(row[0]) for row in paused if isinstance(row, list) and len(row) == 2}
            active.append((pid, ids))
        except (OSError, ValueError, TypeError):
            continue
    return active


def watch(owner, lease, acknowledgement, registry, log):
    # Observation only. Never counteract another test's intentional isolation.
    observed = set()
    try:
        while True:
            if select.select([lease], [], [], 0.25)[0] and not os.read(lease, 1):
                break
            try:
                ours = {owner, *json.loads(registry.read_text())}
                for controller, paused in active_isolations():
                    key = (controller, tuple(sorted(ours & paused)))
                    if key not in observed and ours & paused:
                        with log.open("a") as stream:
                            stream.write(json.dumps({"controller": controller, "hostMonotonic": time.monotonic()}) + "\n")
                        observed.add(key)
            except (OSError, ValueError, subprocess.SubprocessError):
                continue
    finally:
        os.close(lease)
        os.write(acknowledgement, b"stopped")
        os.close(acknowledgement)


class Supervisor:
    """Independent receipt observer, with no process-resumption capability."""

    def __init__(self, log):
        self.log = Path(log)
        self.log.parent.mkdir(parents=True, exist_ok=True)
        self.directory = tempfile.TemporaryDirectory(prefix="emu012-isolation-")
        self.registry = Path(self.directory.name) / "groups.json"
        self.groups = set()
        self.registry.write_text("[]\n")
        self.owner = os.getpid()

    def wait_available(self):
        announced = False
        while active_isolations():
            if not announced:
                print("[EMU-ISOLATION] waiting for existing signed-identity gate", flush=True)
                announced = True
            time.sleep(1)
        if announced:
            print("[EMU-ISOLATION] existing gate released", flush=True)

    def __enter__(self):
        read_lease, self.write_lease = os.pipe()
        self.read_ack, write_ack = os.pipe()
        first = os.fork()
        if first == 0:
            os.close(self.write_lease)
            os.close(self.read_ack)
            os.setsid()
            if os.fork():
                os._exit(0)
            low = 0
            for keep in sorted((read_lease, write_ack)):
                os.closerange(low, keep)
                low = keep + 1
            os.closerange(low, os.sysconf("SC_OPEN_MAX"))
            null = os.open(os.devnull, os.O_RDWR)
            for fd in (0, 1, 2):
                os.dup2(null, fd)
            try:
                watch(self.owner, read_lease, write_ack, self.registry, self.log)
            finally:
                os._exit(0)
        os.close(read_lease)
        os.close(write_ack)
        os.waitpid(first, 0)
        return self

    def register(self, process):
        leader = processes().get(process.pid)
        if process.poll() is not None or not leader or leader[:2] != (self.owner, process.pid):
            raise ValueError("emulator group ownership unavailable")
        self.groups.add(process.pid)
        self._save()

    def unregister(self, process):
        if process:
            self.groups.discard(process.pid)
            self._save()

    def _save(self):
        temporary = self.registry.with_suffix(".tmp")
        temporary.write_text(json.dumps(sorted(self.groups)) + "\n")
        temporary.replace(self.registry)

    def records_since(self, started):
        if not self.log.exists():
            return []
        return [
            {"controller": row["controller"], "hostSeconds": round(row["hostMonotonic"] - started, 3)}
            for line in self.log.read_text().splitlines()
            if (row := json.loads(line))["hostMonotonic"] >= started
        ]

    def __exit__(self, *unused):
        os.close(self.write_lease)
        if not select.select([self.read_ack], [], [], 5)[0]:
            raise RuntimeError("isolation observer shutdown acknowledgement absent")
        if os.read(self.read_ack, 32) != b"stopped":
            raise RuntimeError("isolation observer shutdown incomplete")
        os.close(self.read_ack)
        self.directory.cleanup()
