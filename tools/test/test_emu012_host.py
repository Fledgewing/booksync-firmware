"""Real stopped-parent/child recovery and lease-bound supervisor shutdown."""

import json
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path


class HostSupervisorTests(unittest.TestCase):
    def test_stopped_adapter_and_owned_child_recover_and_supervisor_exits(self):
        module = Path(__file__).resolve().parents[1] / "emu012_host.py"
        with tempfile.TemporaryDirectory(prefix="emu012-host-test-") as temporary:
            log = Path(temporary) / "resumes.jsonl"
            program = f"""
import os,signal,subprocess,sys,time,runpy
from pathlib import Path
from types import SimpleNamespace
api=runpy.run_path({str(module)!r})
with api['Supervisor'](Path({str(log)!r})) as supervisor:
    try:
        supervisor.register(SimpleNamespace(pid=os.getpid(),poll=lambda:None))
        raise AssertionError('non-child ownership accepted')
    except ValueError:
        pass
    child=subprocess.Popen([sys.executable,'-c','import time;time.sleep(10)'],start_new_session=True)
    try:
        supervisor.register(child)
        os.kill(child.pid,signal.SIGSTOP)
        os.kill(os.getpid(),signal.SIGSTOP)
        time.sleep(0.6)
        assert not api['processes']()[child.pid][2].startswith('T')
    finally:
        os.killpg(child.pid,signal.SIGCONT)
        os.killpg(child.pid,signal.SIGTERM)
        child.wait(timeout=3)
        supervisor.unregister(child)
print('shutdown acknowledged')
"""
            result = subprocess.run(
                [sys.executable, "-c", program], capture_output=True, text=True,
                start_new_session=True, timeout=15, check=True,
            )
            self.assertEqual(result.stdout.strip(), "shutdown acknowledged")
            records = [json.loads(line) for line in log.read_text().splitlines()]
            self.assertEqual({row["role"] for row in records}, {"adapter", "emulator-group"})
            self.assertTrue(all(set(row) == {"role", "pid", "hostMonotonic"} for row in records))


if __name__ == "__main__":
    unittest.main()
