"""Shared-key waiting uses the upstream lock and leaves state rejection intact."""

import concurrent.futures
import contextlib
import fcntl
import importlib.util
import subprocess
import sys
import tempfile
import threading
import unittest
from pathlib import Path
from types import SimpleNamespace
from unittest.mock import Mock, patch

MODULE = Path(__file__).resolve().parents[1] / "emu012_host.py"
spec = importlib.util.spec_from_file_location("emu012_queued_identity_test", MODULE)
host = importlib.util.module_from_spec(spec)
spec.loader.exec_module(host)

HOLDER = """import fcntl, sys
with open(sys.argv[1], 'a') as lock:
    fcntl.flock(lock, fcntl.LOCK_EX)
    print('held', flush=True)
    sys.stdin.buffer.read(1)
"""
PROBE = """import fcntl, sys
with open(sys.argv[1], 'a') as lock:
    try:
        fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
    except BlockingIOError:
        sys.exit(9)
"""


@contextlib.contextmanager
def held_elsewhere(path):
    with subprocess.Popen(
        [sys.executable, "-c", HOLDER, str(path)],
        stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
    ) as child:
        try:
            if child.stdout.readline() != b"held\n":
                raise AssertionError("test lock holder failed")
            yield child
        finally:
            if child.poll() is None:
                child.stdin.write(b"x")
                child.stdin.flush()
            child.wait(timeout=3)


def runner_fixture(base, observed):
    """Public runner contract: state first, opaque shared-key file second."""
    state = base / "emu-runs/test-copy/x4pro.lock"
    key = base / "emu/private/identity-locks/public-test-key.lock"
    state.parent.mkdir(parents=True)
    key.parent.mkdir(parents=True)
    runner = SimpleNamespace(
        fcntl=SimpleNamespace(flock=observed, LOCK_EX=fcntl.LOCK_EX, LOCK_NB=fcntl.LOCK_NB),
        LoopFailure=type("LoopFailure", (Exception,), {}),
    )

    @contextlib.contextmanager
    def identity_lock(_args):
        with contextlib.ExitStack() as stack:
            for path, reason in (
                (state, "emulator state is already in use"),
                (key, "emulator identity is already in use"),
            ):
                descriptor = stack.enter_context(path.open("a"))
                try:
                    runner.fcntl.flock(descriptor, runner.fcntl.LOCK_EX | runner.fcntl.LOCK_NB)
                except BlockingIOError:
                    raise runner.LoopFailure(reason) from None
            yield

    runner.identity_lock = identity_lock
    return runner, state, key


def probe(path):
    return subprocess.run(
        [sys.executable, "-c", PROBE, str(path)], capture_output=True, timeout=3, check=False,
    ).returncode


class QueuedIdentityTests(unittest.TestCase):
    def test_waits_on_real_shared_lock_without_polling_and_keeps_it_until_close(self):
        busy = threading.Event()
        original_flock = fcntl.flock

        def observed(descriptor, flags):
            try:
                return original_flock(descriptor, flags)
            except BlockingIOError:
                busy.set()
                raise

        with tempfile.TemporaryDirectory() as temporary:
            base = Path(temporary)
            runner, state, key = runner_fixture(base, observed)
            binding = runner.fcntl
            with (
                held_elsewhere(key) as holder,
                concurrent.futures.ThreadPoolExecutor(1) as pool,
                patch.object(host, "time", SimpleNamespace(sleep=Mock(side_effect=AssertionError("polling instead of waiting")))),
            ):
                future = pool.submit(host.acquire_identity, runner, SimpleNamespace(), base)
                self.assertTrue(busy.wait(3))
                self.assertIs(fcntl.flock, original_flock)
                with self.assertRaises(concurrent.futures.TimeoutError):
                    future.result(timeout=0.05)
                holder.stdin.write(b"x")
                holder.stdin.flush()
                holder.wait(timeout=3)
                lease = future.result(timeout=3)
            self.assertIs(runner.fcntl, binding)
            self.assertEqual(probe(key), 9)
            self.assertEqual(probe(state), 9)
            lease.close()
            self.assertEqual(probe(key), 0)
            self.assertEqual(probe(state), 0)
            self.assertIs(fcntl.flock, original_flock)

    def test_busy_state_is_rejected_without_waiting_or_touching_shared_key(self):
        def observed(descriptor, flags):
            if Path(descriptor.name).name == "x4pro.lock" and not flags & fcntl.LOCK_NB:
                raise AssertionError("must not wait on a mutable state copy")
            return fcntl.flock(descriptor, flags)

        with tempfile.TemporaryDirectory() as temporary:
            base = Path(temporary)
            runner, state, key = runner_fixture(base, observed)
            binding = runner.fcntl
            with held_elsewhere(state), patch.object(host.time, "sleep") as sleep:
                with self.assertRaisesRegex(runner.LoopFailure, "emulator state is already in use"):
                    host.acquire_identity(runner, SimpleNamespace(), base)
                sleep.assert_not_called()
            self.assertIs(runner.fcntl, binding)
            self.assertFalse(key.exists())

    def test_interruption_closes_partial_lease_and_restores_runner_binding(self):
        descriptors = []

        def observed(descriptor, flags):
            descriptors.append(descriptor)
            if Path(descriptor.name).name == "public-test-key.lock":
                if flags & fcntl.LOCK_NB:
                    raise BlockingIOError()
                raise KeyboardInterrupt()
            return fcntl.flock(descriptor, flags)

        with tempfile.TemporaryDirectory() as temporary:
            base = Path(temporary)
            runner, state, key = runner_fixture(base, observed)
            binding = runner.fcntl
            with self.assertRaises(KeyboardInterrupt):
                host.acquire_identity(runner, SimpleNamespace(), base)
            self.assertIs(runner.fcntl, binding)
            self.assertTrue(descriptors)
            self.assertTrue(all(descriptor.closed for descriptor in descriptors))
            self.assertEqual(probe(state), 0)
            self.assertEqual(probe(key), 0)


if __name__ == "__main__":
    unittest.main()
