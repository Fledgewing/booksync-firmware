#!/usr/bin/env python3
"""Run complete host suites touched by Connections, including boundary contracts.

No case-name filters: every registered test in each listed CMake directory runs.
Simulator scenarios and QR decoding are documented separately because they need
the three firmware simulator binaries and a generated gallery.
"""
import argparse
import json
import os
from pathlib import Path
import re
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[2]
AREAS = (
    'host/connections', 'host/admission', 'host/device_index',
    'host/live_adapter', 'host/tailnet', 'host/version', 'language_cache',
)


def run(*command, **kwargs):
    print('+ ' + ' '.join(map(str, command)), flush=True)
    subprocess.run(list(map(str, command)), cwd=ROOT, check=True, **kwargs)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--build-dir', type=Path, default=ROOT / 'build/host')
    parser.add_argument('--jobs', type=int, default=4)
    parser.add_argument('--cmake-arg', action='append', default=[])
    parser.add_argument('--wolfssl-internal', type=Path, required=True,
                        help='patched Arduino-wolfSSL src/internal.c from a firmware build')
    args = parser.parse_args()
    build = args.build_dir.resolve()
    run('cmake', '-S', ROOT / 'test', '-B', build, *args.cmake_arg)
    targets = []
    for area in AREAS:
        source = (ROOT / 'test' / area / 'CMakeLists.txt').read_text()
        targets.extend(re.findall(r'add_executable\(\s*(\w+)', source))
    run('cmake', '--build', build, '--parallel', args.jobs, '--target', *targets)
    cases = {}
    for area in AREAS:
        inventory = json.loads(subprocess.check_output(
            ['ctest', '--test-dir', str(build / area), '--show-only=json-v1'], text=True))
        cases[area] = inventory['tests']
        run('ctest', '--test-dir', build / area, '--output-on-failure', '--no-tests=error')
    run(sys.executable, ROOT / 'test/host/test_native_writers_retired.py')
    # Includes the rejection fixtures and isolated public/UI compile/link gate.
    run(sys.executable, ROOT / 'tools/test/test-booksync-boundaries.py')
    sdk = ROOT / 'freeink-sdk/libs/network/SecureNet/test/host'
    run('sh', sdk / 'run.sh')
    run(sys.executable, sdk / 'test_hostname_evidence.py')
    run(sys.executable, sdk / 'test_record_reservation.py',
        env=dict(os.environ, WOLFSSL_INTERNAL_SOURCE=str(args.wolfssl_internal.resolve())))
    (build / 'connections-host-results.json').write_text(json.dumps(
        {'targets': targets, 'ctest_cases': cases, 'status': 'PASS'}, indent=2) + '\n')
    print(f'Connections complete host suites PASS: {sum(map(len, cases.values()))} '
          f'CTest cases across {len(targets)} executables; boundary and SecureNet gates PASS', flush=True)


if __name__ == '__main__':
    main()
