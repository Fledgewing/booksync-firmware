#!/usr/bin/env python3
"""Run the complete C5 host closure: whole executables and whole Python suites."""
import argparse
import json
from pathlib import Path
import re
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[2]
TARGETS = (
    ('BookSyncRecoveryTest', 'host/recovery/BookSyncRecoveryTest'),
    ('BookSyncIndexTest', 'host/device_index/BookSyncIndexTest'),
    ('TouchActionButtonsTest', 'touch_action_buttons/TouchActionButtonsTest'),
)
PYTHON_SUITES = (
    'tools/test/test-ui-boundary.py',
    'tools/test/test-server-boundary.py',
    'tools/test/test-library-contract.py',
    'tools/ci/test_harness.py',
    'tools/ci/test_size.py',
    'tools/ci/test_size_report.py',
    'test/scripts/test_booksync_font_subset.py',
    'test/scripts/test_shared_builtin_font_tables.py',
    'test/scripts/test_compact_builtin_glyphs.py',
)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--build-dir', type=Path, default=ROOT / 'build/host')
    parser.add_argument('--out', type=Path, default=ROOT / 'reports/c5-host')
    parser.add_argument('--font-python', default=sys.executable,
                        help='Python with fontTools installed; used for all font suites')
    args = parser.parse_args()
    args.build_dir = args.build_dir.resolve()
    args.out = args.out.resolve()
    args.out.mkdir(parents=True, exist_ok=True)
    results = []

    def run(name, command):
        path = args.out / (name + '.log')
        print(name, flush=True)
        with path.open('w') as log:
            code = subprocess.run(command, cwd=ROOT, stdout=log, stderr=subprocess.STDOUT).returncode
        output = path.read_text()
        counts = [int(n) for n in re.findall(r'\[\s+PASSED\s+\]\s+(\d+) tests?\.', output)]
        counts += [int(n) for n in re.findall(r'^Ran (\d+) tests? in ', output, re.M)]
        results.append(dict(name=name, command=command, exit_code=code,
                            test_cases=sum(counts), log=str(path)))
        summary = dict(results=results,
                       test_cases=sum(row['test_cases'] for row in results),
                       passed=all(row['exit_code'] == 0 for row in results))
        (args.out / 'results.json').write_text(json.dumps(summary, indent=2) + '\n')
        if code:
            print(output[-12000:], file=sys.stderr)
        return code

    if run('configure', ['cmake', '-S', str(ROOT / 'test'), '-B', str(args.build_dir)]):
        return 1
    if run('build', ['cmake', '--build', str(args.build_dir), '--target',
                     *[target for target, _ in TARGETS], '-j', '4']):
        return 1
    for target, executable in TARGETS:
        run(target, [str(args.build_dir / executable)])
    for suite in PYTHON_SUITES:
        python = args.font_python if suite.startswith('test/scripts/') else sys.executable
        run(Path(suite).stem, [python, str(ROOT / suite)])
    failed = [row['name'] for row in results if row['exit_code']]
    count = sum(row['test_cases'] for row in results)
    print(f'{count} test cases; failed suites: {failed}', flush=True)
    return int(bool(failed))


if __name__ == '__main__':
    raise SystemExit(main())
