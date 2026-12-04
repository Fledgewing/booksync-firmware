"""Real fork/exec, lifetime EOF, crash restart, signal teardown and output isolation."""
import os
from pathlib import Path
import signal
import subprocess
import sys
import tempfile
import time

binary = sys.argv[1]
with tempfile.TemporaryDirectory(prefix='booksync-supervisor-', dir=Path(tempfile.gettempdir()).resolve()) as temporary:
    root = Path(temporary)
    state, bundle = root / 'private', root / 'bundle'
    for directory in (state, state / 'supervision', state / 'tailscale', bundle, bundle / 'bin'):
        directory.mkdir(mode=0o700)
    (state / 'daemon.conf').write_text('synthetic-path-only-configuration\n')
    (state / 'bundle.path').write_text(str(bundle) + '\n')
    for path in (state / 'daemon.conf', state / 'bundle.path'):
        path.chmod(0o600)
    retained = state / 'tailscale' / 'retained.state'
    retained.write_bytes(b'untouched-synthetic-state')
    child = '''#!@PYTHON@
import os,sys,signal,time
from pathlib import Path
root=Path(__file__).resolve().parents[2]
kind=Path(__file__).name
with (root/(kind+'.starts')).open('a') as file:
    file.write(str(os.getpid())+'\\n')
(root/(kind+'.args')).write_text('\\n'.join(sys.argv[1:]))
print('SENSITIVE-FIXTURE-MUST-NOT-BE-LOGGED',flush=True)
signal.signal(signal.SIGTERM,lambda *_:sys.exit(0))
while True: time.sleep(.05)
'''.replace('@PYTHON@', sys.executable)
    for name in ('booksyncd', 'tailscaled'):
        path = bundle / 'bin' / name
        path.write_text(child)
        path.chmod(0o700)
    env = dict(os.environ, BOOKSYNC_PRIVATE_DIR=str(state))

    def wait_for(predicate):
        deadline = time.monotonic() + 8
        while time.monotonic() < deadline:
            if predicate():
                return
            time.sleep(.02)
        raise AssertionError('supervisor checkpoint timeout')

    def pids(name):
        path = root / (name + '.starts')
        return [int(line) for line in path.read_text().splitlines()] if path.exists() else []

    def gone(pid):
        try:
            os.kill(pid, 0)
        except ProcessLookupError:
            return True
        return False

    for shutdown in ('eof', 'term'):
        before = len(pids('tailscaled'))
        process = subprocess.Popen([binary], stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.PIPE, env=env)
        try:
            wait_for(lambda: len(pids('tailscaled')) > before)
            old = pids('tailscaled')[-1]
            args = (root / 'tailscaled.args').read_text().splitlines()
            assert '--tun=userspace-networking' in args
            assert '--socks5-server=127.0.0.1:1055' in args
            assert '--no-logs-no-support' in args
            assert '--statedir=' + str(state / 'tailscale') in args
            if shutdown == 'eof':
                os.kill(old, signal.SIGKILL)
                wait_for(lambda: len(pids('tailscaled')) > before + 1)
                assert retained.read_bytes() == b'untouched-synthetic-state'
                process.stdin.close()
            else:
                process.send_signal(signal.SIGTERM)
            process.wait(timeout=8)
            assert process.returncode == 0
            output = process.stdout.read() + process.stderr.read()
            assert b'SENSITIVE-FIXTURE' not in output
            assert all(gone(pid) for pid in pids('tailscaled') + pids('booksyncd'))
        finally:
            if process.poll() is None:
                process.kill()
                process.wait()
print('supervisor EOF, SIGTERM, owned-child crash restart, private flags, retained state and output isolation passed')
