#!/usr/bin/env python3
"""Complete F36b host, boundary, native-navigation and firmware-reserve gate; no devices."""
import argparse
import json
import os
from pathlib import Path
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[2]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--out', type=Path, default=ROOT / 'reports/f36b-complete')
    parser.add_argument('--build-dir', type=Path, default=ROOT / 'build/host')
    parser.add_argument('--jobs', type=int, default=4)
    parser.add_argument('--pio-core', type=Path)
    parser.add_argument('--cmake-arg', action='append', default=[])
    args = parser.parse_args()
    out, build = args.out.resolve(), args.build_dir.resolve()
    out.mkdir(parents=True, exist_ok=True)
    env = dict(os.environ)
    for key in ('GTEST_FILTER', 'GTEST_TOTAL_SHARDS', 'GTEST_SHARD_INDEX', 'CTEST_TESTS_REGEX',
                'GTEST_FAIL_FAST', 'GTEST_REPEAT'):
        env.pop(key, None)
    if args.pio_core:
        env['PLATFORMIO_CORE_DIR'] = str(args.pio_core.resolve())
    ledger = []

    def run(name, command):
        print(name, flush=True)
        with (out / (name + '.log')).open('w') as log:
            result = subprocess.run([str(c) for c in command], cwd=ROOT, env=env, stdout=log,
                                    stderr=subprocess.STDOUT)
        ledger.append({'check': name, 'command': [str(c) for c in command], 'exit_code': result.returncode})
        (out / 'results.json').write_text(json.dumps(ledger, indent=2) + '\n')
        return result.returncode == 0

    configured = run('host-configure', ['cmake', '-S', ROOT / 'test', '-B', build,
                    '-DPython3_EXECUTABLE=' + sys.executable, *args.cmake_arg])
    if configured and run('host-build', ['cmake', '--build', build, '-j', args.jobs]):
        run('host-ctest', ['ctest', '--test-dir', build, '--output-on-failure', '-j', args.jobs])
    for guard in ('ui-boundary', 'server-boundary', 'library-contract'):
        run(guard, [sys.executable, ROOT / ('tools/test/test-' + guard + '.py')])
    for profile in ('simulator-X3', 'x4-pro-simulator', 'x4-classic-simulator'):
        if run(profile, ['pio', 'run', '-e', profile, '-j', args.jobs]):
            run(profile + '-navigation', [sys.executable, ROOT / 'test/simulator/book_detail.py', profile,
                                         '--out', out / profile])
    for profile in ('default', 'x4-pro', 'x4-classic'):
        if run(profile, ['pio', 'run', '-e', profile, '-j', args.jobs]):
            reserve = run(profile + '-reserve', [sys.executable, ROOT / 'tools/ci/size_report.py',
                          '--environment', profile, '--bin', ROOT / '.pio/build' / profile / 'firmware.bin',
                          '--log', out / (profile + '.log'), '--out', out / profile])
            if profile == 'default' and not reserve:
                print('Stopped: X3 reserve gate failed. No features were cut.', flush=True)
                break
    return int(any(row['exit_code'] for row in ledger))


if __name__ == '__main__':
    raise SystemExit(main())
