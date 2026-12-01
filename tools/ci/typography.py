#!/usr/bin/env python3
"""Complete #130 gate: boundaries, rejection controls, host, fonts and reserve.

Run independent checks after failures; never turn a skipped dependency into PASS.
No devices, upload, release, test filters, rejection changes or budget overrides.
"""
import argparse
import json
import os
from pathlib import Path
import subprocess
import sys
import time

ROOT = Path(__file__).resolve().parents[2]
PHYSICAL = ('default', 'x4-pro', 'x4-classic')
NATIVE = ('simulator-X3', 'x4-pro-simulator', 'x4-classic-simulator')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--jobs', type=int, default=2)
    parser.add_argument('--out', type=Path, default=ROOT / 'reports/typography-complete')
    parser.add_argument('--pio-core', type=Path)
    parser.add_argument('--cmake-arg', action='append', default=[],
                        help='Optional CMake dependency-cache argument, recorded verbatim')
    args = parser.parse_args()
    if args.jobs < 1:
        parser.error('--jobs must be positive')
    out = args.out.resolve()
    out.mkdir(parents=True, exist_ok=True)
    environment = dict(os.environ)
    if args.pio_core:
        environment['PLATFORMIO_CORE_DIR'] = str(args.pio_core.resolve())
    results = []
    head = subprocess.check_output(['git', 'rev-parse', 'HEAD'], cwd=ROOT, text=True).strip()

    def save(complete=False):
        (out / 'results.json').write_text(json.dumps({
            'head': head, 'command': sys.argv, 'steps': results,
            'complete': complete,
            'passed': complete and all(row['status'] == 'PASS' for row in results),
        }, indent=2) + '\n')

    def run(name, command, dependencies=True, log=None):
        destination = log or out / (name + '.log')
        destination.parent.mkdir(parents=True, exist_ok=True)
        start = time.monotonic()
        print(name + ': RUN', flush=True)
        if not dependencies:
            code, status = None, 'BLOCKED'
            destination.write_text('Required configure/build failed; stale tests are not run.\n')
        else:
            try:
                with destination.open('w') as output:
                    code = subprocess.run(list(map(str, command)), cwd=ROOT, env=environment,
                                          stdout=output, stderr=subprocess.STDOUT).returncode
            except OSError as error:
                destination.write_text(str(error) + '\n')
                code = 127
            status = 'PASS' if code == 0 else 'FAIL'
        results.append({'name': name, 'command': list(map(str, command)), 'exit': code,
                        'status': status, 'seconds': round(time.monotonic() - start, 3),
                        'log': str(destination)})
        save()
        print(name + ': ' + status, flush=True)
        return status == 'PASS'

    python = sys.executable
    # Match the independent retained checks in host.py, without its fail-fast
    # suppression of host diagnostics after a boundary failure.
    for script in ('test/host/test_presentation_geometry.py', 'tools/ci/test_size_report.py',
                   'tools/ci/test_harness.py', 'tools/ci/test_size.py', 'tools/ci/check_workflow.py'):
        run(Path(script).stem, [python, script])
    configured = run('host-configure', ['cmake', '-S', 'test', '-B', 'build/host', *args.cmake_arg])
    for script in ('test-ui-boundary.py', 'test-server-boundary.py', 'test-library-contract.py'):
        run(Path(script).stem, [python, 'tools/test/' + script])
    # Explicitly run all rejection controls even if the UI scanner failed before
    # reaching the same controls and contract inside test-ui-boundary.py.
    run('boundary-rejections', [python, '-m', 'unittest', 'discover', '-s', 'test/host',
                                '-p', 'test_booksync_boundaries.py', '-v'])
    built = run('host-build', ['cmake', '--build', 'build/host', '--parallel', args.jobs], configured)
    run('host-tests', ['ctest', '--test-dir', 'build/host', '--output-on-failure'], built)
    for script in ('test_booksync_font_subset.py', 'test_shared_builtin_font_tables.py',
                   'test_compact_builtin_glyphs.py'):
        run(Path(script).stem, [python, 'test/scripts/' + script])
    # Serial profile builds in this checkout, using one core directory. Reserve
    # logs are written at measure.py's documented paths; no flash/upload targets.
    for profile in NATIVE + PHYSICAL:
        log = ROOT / 'reports' / (profile + '.log')
        built = run('build-' + profile, ['pio', 'run', '-j', args.jobs, '-e', profile], log=log)
        if profile in NATIVE:
            run('legibility-' + profile, [python, 'test/simulator/presentation_kit.py', profile], built)
        else:
            run('reserve-' + profile, [python, 'tools/ci/measure.py', profile], built)
    save(complete=True)
    failures = [row['name'] for row in results if row['status'] != 'PASS']
    print('Complete typography gate: ' + ('FAIL: ' + ', '.join(failures) if failures else 'PASS'), flush=True)
    return bool(failures)


if __name__ == '__main__':
    sys.exit(main())
