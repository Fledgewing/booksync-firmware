"""Lease-bound supervision of this adapter and its isolated emulator groups."""

import json
import os
import select
import signal
import subprocess
import tempfile
import time
from pathlib import Path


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


def watch(owner, lease, acknowledgement, registry, log):
    # The inherited lease, not a reusable PID, bounds this supervisor's lifetime.
    # It contains no input or credentials; EOF means the adapter has exited.
    try:
        while True:
            if select.select([lease], [], [], 0.25)[0] and not os.read(lease, 1):
                break
            try:
                rows = processes()
                resumes = []
                if owner in rows and rows[owner][2].startswith("T"):
                    os.kill(owner, signal.SIGCONT)  # Only the adapter PID, never its terminal group.
                    resumes.append(("adapter", owner))
                groups = json.loads(registry.read_text())
                for group in groups:
                    leader = rows.get(group)
                    # Isolated child leader must still belong to this live owner.
                    if not leader or leader[:2] != (owner, group):
                        continue
                    if any(row[1] == group and row[2].startswith("T") for row in rows.values()):
                        os.killpg(group, signal.SIGCONT)
                        resumes.append(("emulator-group", group))
                if resumes:
                    with log.open("a") as stream:
                        for role, pid in resumes:
                            stream.write(json.dumps({"role": role, "pid": pid, "hostMonotonic": time.monotonic()}) + "\n")
            except (OSError, ValueError, subprocess.SubprocessError):
                # A disappearing process/atomic registry replacement is retried;
                # no arbitrary exception text or process arguments are retained.
                continue
    finally:
        os.close(lease)
        os.write(acknowledgement, b"stopped")
        os.close(acknowledgement)


class Supervisor:
    def __init__(self, log):
        self.log = Path(log)
        self.log.parent.mkdir(parents=True, exist_ok=True)
        self.directory = tempfile.TemporaryDirectory(prefix="emu012-host-")
        self.registry = Path(self.directory.name) / "groups.json"
        self.groups = set()
        self.registry.write_text("[]\n")
        self.owner = os.getpid()

    def __enter__(self):
        read_lease, self.write_lease = os.pipe()
        self.read_ack, write_ack = os.pipe()
        first = os.fork()
        if first == 0:
            os.close(self.write_lease)
            os.close(self.read_ack)
            os.setsid()
            second = os.fork()
            if second:
                os._exit(0)
            # The independent watcher must not hold a tool's pipes or copied
            # reader images open. launchd/init reaps it after lease EOF.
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
            {"role": row["role"], "hostSeconds": round(row["hostMonotonic"] - started, 3)}
            for line in self.log.read_text().splitlines()
            if (row := json.loads(line))["hostMonotonic"] >= started
        ]

    def __exit__(self, *unused):
        os.close(self.write_lease)
        # An acknowledgement proves the independent child closed its lease and
        # stopped; it cannot survive as an unattended state writer.
        if not select.select([self.read_ack], [], [], 5)[0]:
            raise RuntimeError("host supervisor shutdown acknowledgement absent")
        if os.read(self.read_ack, 32) != b"stopped":
            raise RuntimeError("host supervisor shutdown incomplete")
        os.close(self.read_ack)
        self.directory.cleanup()
