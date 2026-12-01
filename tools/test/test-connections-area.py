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
    failures = []

    def check(*command, **kwargs):
        # Finish independent suites even when one guard fails; still fail the
        # command overall. A dependency failure must not hide unrun tests.
        try:
            run(*command, **kwargs)
        except subprocess.CalledProcessError:
            failures.append(list(map(str, command)))

    cases = {}
    for area in AREAS:
        inventory = json.loads(subprocess.check_output(
            ['ctest', '--test-dir', str(build / area), '--show-only=json-v1'], text=True))
        cases[area] = inventory['tests']
        check('ctest', '--test-dir', build / area, '--output-on-failure', '--no-tests=error')
    check(sys.executable, ROOT / 'test/host/test_native_writers_retired.py')
    check(sys.executable, ROOT / 'tools/test/test-ui-boundary.py')
    # Run these independently too: the UI scanner intentionally stops before
    # its nested rejection/link checks if its production inventory fails.
    check(sys.executable, '-m', 'unittest', 'discover', '-s', 'test/host',
          '-p', 'test_booksync_boundaries.py')
    check(sys.executable, ROOT / 'tools/test/test-library-contract.py')
    check(sys.executable, ROOT / 'tools/test/test-server-boundary.py')
    sdk = ROOT / 'freeink-sdk/libs/network/SecureNet/test/host'
    check('sh', sdk / 'run.sh')
    check(sys.executable, sdk / 'test_hostname_evidence.py')
    check(sys.executable, sdk / 'test_record_reservation.py',
        env=dict(os.environ, WOLFSSL_INTERNAL_SOURCE=str(args.wolfssl_internal.resolve())))
    (build / 'connections-host-results.json').write_text(json.dumps(
        {'targets': targets, 'ctest_cases': cases, 'failures': failures,
         'status': 'FAIL' if failures else 'PASS'}, indent=2) + '\n')
    print(f'Connections complete host suites: {sum(map(len, cases.values()))} '
          f'CTest cases across {len(targets)} executables; {len(failures)} failed commands', flush=True)
    if failures:
        raise SystemExit(1)


if __name__ == '__main__':
    main()
