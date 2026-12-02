#!/usr/bin/env python3
"""Complete F37c host, boundary and native-navigation gate (no devices)."""
import argparse
import os
from pathlib import Path
import subprocess
import sys
ROOT = Path(__file__).resolve().parents[2]
p = argparse.ArgumentParser(description=__doc__)
p.add_argument('--jobs', type=int, default=4)
p.add_argument('--host-build', type=Path, default=ROOT / 'build/host')
p.add_argument('--native-build', type=Path, default=ROOT / '.pio/build')
p.add_argument('--skip-native-build', action='store_true', help='Use already-built matching native programs')
a = p.parse_args()
def run(cmd, env=None):
    subprocess.run(list(map(str, cmd)), cwd=ROOT, env=env, check=True)
run(['cmake', '-S', 'test', '-B', a.host_build])
run(['cmake', '--build', a.host_build, '--parallel', a.jobs])
run(['ctest', '--test-dir', a.host_build, '--output-on-failure', '--parallel', a.jobs])
for name in ('test-ui-boundary.py', 'test-server-boundary.py', 'test-library-contract.py'):
    run([sys.executable, ROOT / 'tools/test' / name])
profiles = ('x4-pro-simulator', 'x4-classic-simulator', 'simulator-X3')
if not a.skip_native_build:
    run(['pio', 'run', '-j', a.jobs, *[arg for profile in profiles for arg in ('-e', profile)]],
        dict(os.environ, PLATFORMIO_BUILD_DIR=str(a.native_build.resolve())))
for profile in profiles:
    run([sys.executable, 'test/simulator/logins.py', profile, '--program', a.native_build / profile / 'program'])
