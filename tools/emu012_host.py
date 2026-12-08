"""Observe and respect the existing copied-identity isolation controller."""

import contextlib
import json
import math
import os
import re
import select
import shlex
import struct
import subprocess
import tempfile
import time
from pathlib import Path


def wait_host_capacity():
    """Queue control work under host pressure; guest limits remain unchanged."""
    cpus = os.cpu_count()
    if not cpus or not hasattr(os, "getloadavg"):
        raise RuntimeError("host capacity cannot be measured")
    ceiling = cpus * 0.75
    waited = False
    below = 0
    samples = 0
    maximum = 0.0
    while True:
        load = os.getloadavg()[0]
        if not math.isfinite(load) or load < 0:
            raise RuntimeError("host capacity measurement invalid")
        samples += 1
        maximum = max(maximum, load)
        if load <= ceiling:
            if not waited or below:
                if waited:
                    print("[EMU-CAPACITY] host headroom available", flush=True)
                return {"waited": waited, "samples": samples, "maximumLoad": maximum, "logicalCPUs": cpus}
            below = 1
        else:
            below = 0
        if not waited:
            print("[EMU-CAPACITY] waiting for host CPU headroom", flush=True)
            waited = True
        time.sleep(2)


# Identity bytes remain in this process only: callers retain PID/bool receipts,
# never keys, origin fields, paths from process arguments, or NVS contents.
def _wireguard_key(path):
    data=path.read_bytes()
    nvs=None
    for at in range(0x8000,0x8c00,32):
        e=data[at:at+32]
        if len(e)<32 or e[:2]!=b'\xaaP':continue
        if e[2:4]==b'\x01\x02':
            off,size=struct.unpack_from('<II',e,4);nvs=data[off:off+size];break
    if nvs is None:return None
    entries=[]; namespaces=set()
    for off in range(0,len(nvs),4096):
        page=nvs[off:off+4096]
        if len(page)!=4096 or struct.unpack_from('<I',page)[0] not in (0xfffffffe,0xfffffffc):continue
        seq=struct.unpack_from('<I',page,4)[0]
        for i in range(126):
            if (page[32+i//4]>>((i%4)*2))&3!=2:continue
            e=page[64+32*i:96+32*i]
            name=e[8:24].split(b'\0')[0]
            if e[0]==0 and e[1]==1 and name==b'microlink':namespaces.add(e[24])
            if name==b'wg_private' and e[1] in (0x41,0x42) and e[2]>=2 and struct.unpack_from('<H',e,24)[0]==32:
                value=page[96+32*i:128+32*i]
                if len(value)==32 and value not in (b'\0'*32,b'\xff'*32):entries.append((seq,i,e[0],value))
    valid=sorted((s,i,value) for s,i,ns,value in entries if ns in namespaces)
    return valid[-1][2] if valid else None

def external_signed_copies(base, own_state=None):
    base = Path(base).resolve()
    try:
        reference = _wireguard_key(base / "emu/snapshots/x4pro/signed-in/flash.bin")
        processes = subprocess.check_output(["ps", "-axo", "pid=,args="], text=True)
    except (OSError, ValueError, struct.error, subprocess.SubprocessError):
        return []
    if reference is None:
        return []
    # A runner can be waiting without a live guest; only a QEMU descendant can
    # move this identity's endpoint. Never wait on an idle copied-state wrapper.
    try:
        tree = subprocess.check_output(["ps", "-axo", "pid=,ppid=,comm="], text=True)
    except (OSError, subprocess.SubprocessError):
        return []
    parents = {}
    guests = []
    for line in tree.splitlines():
        fields = line.strip().split(None, 2)
        if len(fields) != 3:
            continue
        try:
            pid, parent = int(fields[0]), int(fields[1])
        except ValueError:
            continue
        parents[pid] = parent
        if "qemu-system" in fields[2]:
            guests.append(pid)
    active = set()
    for guest in guests:
        seen = set()
        while guest in parents and guest not in seen:
            seen.add(guest)
            active.add(guest)
            guest = parents[guest]
    conflicts = []
    for line in processes.splitlines():
        fields = line.strip().split(None, 1)
        if len(fields) != 2:
            continue
        try:
            if int(fields[0]) not in active:
                continue
            args = shlex.split(fields[1])
            if "--state" not in args:
                continue
            state = Path(args[args.index("--state") + 1]).resolve()
            if not state.is_relative_to(base / "emu-runs") or (own_state is not None and state == Path(own_state).resolve()):
                continue
            for image in (state / "x4pro/flash.bin", state / "flash.bin"):
                if image.is_file():
                    peer = _wireguard_key(image)
                    if peer is not None and reference == peer:
                        conflicts.append({"pid": int(fields[0]), "sameSignedIdentity": True})
                    break
        except (OSError, ValueError, IndexError, struct.error):
            continue
    return conflicts


def acquire_legacy_identity(runner, args):
    """Queue only lock acquisition; never retry or replay a guest scenario."""
    lease = contextlib.ExitStack()
    announced = False
    try:
        while True:
            try:
                lease.enter_context(runner.identity_lock(args))
                return lease
            except runner.LoopFailure as error:
                if str(error) not in ("emulator state is already in use", "emulator identity is already in use"):
                    raise
                if not announced:
                    print("[EMU-IDENTITY] waiting for legacy runner lease", flush=True)
                    announced = True
                time.sleep(1)
    except BaseException:
        lease.close()
        raise


def wait_signed_identity(base):
    announced = False
    while external_signed_copies(base):
        if not announced:
            print("[EMU-IDENTITY] waiting for another live copy of the signed node", flush=True)
            announced = True
        time.sleep(2)
    if announced:
        print("[EMU-IDENTITY] other signed copy released", flush=True)


class _QueuedKeyFlock:
    """Wait on upstream key locks without duplicating identity/NVS derivation."""

    def __init__(self, original, base):
        self.original = original
        self.directory = (Path(base) / "emu/private/identity-locks").resolve()
        self.waited = False

    def __getattr__(self, name):
        return getattr(self.original, name)

    def flock(self, descriptor, flags):
        try:
            return self.original.flock(descriptor, flags)
        except BlockingIOError:
            name = getattr(descriptor, "name", None)
            if not isinstance(name, (str, os.PathLike)):
                raise
            # A busy state copy remains an error. Only the runner's shared key
            # files become blocking; names and identity material are never logged.
            if not (flags & self.LOCK_EX and flags & self.LOCK_NB):
                raise
            if Path(name).resolve().parent != self.directory:
                raise
            if not self.waited:
                print("[EMU-IDENTITY] waiting for shared runner identity lease", flush=True)
            self.waited = True
            return self.original.flock(descriptor, flags & ~self.LOCK_NB)


@contextlib.contextmanager
def _queued_key_locks(runner, base):
    original = getattr(runner, "fcntl", None)
    if original is None or not callable(getattr(original, "flock", None)):
        yield None  # Older/opaque runners retain the existing safe retry path.
        return
    proxy = _QueuedKeyFlock(original, base)
    # Adapter-local module binding, not a stdlib/global monkeypatch or runner
    # checkout edit. Restore before any guest starts, including on interruption.
    runner.fcntl = proxy
    try:
        yield proxy
    finally:
        runner.fcntl = original


def acquire_identity(runner, args, base):
    """Use the runner's shared key lease; keep the old lock only as fallback."""
    stack = contextlib.ExitStack()
    shared = getattr(runner, "identity_lock", None)
    try:
        if not callable(shared):
            import fcntl
            path = Path(base) / "emu-runs/emu012-signed-identity.lock"
            path.parent.mkdir(parents=True, exist_ok=True)
            lease = stack.enter_context(path.open("a"))
            print("[EMU-IDENTITY] acquiring legacy signed-identity lease", flush=True)
            fcntl.flock(lease.fileno(), fcntl.LOCK_EX)
            return stack
        announced = False
        while True:
            try:
                with _queued_key_locks(runner, base) as waiter:
                    stack.enter_context(shared(args))
            except runner.LoopFailure as error:
                if str(error) != "emulator identity is already in use":
                    raise
                if not announced:
                    print("[EMU-IDENTITY] waiting for shared runner identity lease", flush=True)
                    announced = True
                time.sleep(2)
            else:
                if announced or (waiter is not None and waiter.waited):
                    print("[EMU-IDENTITY] shared runner identity lease acquired", flush=True)
                return stack
    except BaseException:
        stack.close()
        raise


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
