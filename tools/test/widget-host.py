#!/usr/bin/env python3
"""Run every executable in CMake's widget inventory, without test-name filters."""
import argparse
import json
import os
from pathlib import Path
import subprocess


def run_suite(manifest, out):
    targets = json.loads(Path(manifest).read_text())
    names = [item['target'] for item in targets]
    if not names or len(set(names)) != len(names):
        raise ValueError('Widget suite requires a nonempty, unique executable inventory')
    out = Path(out)
    out.mkdir(parents=True, exist_ok=True)
    # Ambient GoogleTest filters/sharding must not silently turn a full run into
    # a focused run. All tests, including any future disabled cases, execute.
    env = {key: value for key, value in os.environ.items() if not key.startswith('GTEST_')}
    results = []
    for item in targets:
        report = out / (item['target'] + '.json')
        report.unlink(missing_ok=True)
        command = [item['executable'], '--gtest_filter=*', '--gtest_also_run_disabled_tests',
                   '--gtest_output=json:' + str(report.resolve())]
        with (out / (item['target'] + '.log')).open('w') as log:
            result = subprocess.run(command, env=env, stdout=log, stderr=subprocess.STDOUT)
        data = json.loads(report.read_text()) if report.exists() else {}
        cases = [case for suite in data.get('testsuites', []) for case in suite.get('testsuite', [])]
        complete = (len(cases) == data.get('tests', 0) and
                    all(case.get('status') == 'RUN' and case.get('result') == 'COMPLETED' for case in cases))
        passed = (result.returncode == 0 and complete and data.get('tests', 0) > 0 and
                  data.get('failures') == 0 and data.get('errors', 0) == 0 and
                  data.get('skipped', 0) == 0)
        results.append(dict(target=item['target'], command=command, exit_code=result.returncode,
                            tests=data.get('tests', 0), failures=data.get('failures'), passed=passed))
        print(item['target'], 'PASS' if passed else 'FAIL', flush=True)
    summary = dict(executables=len(results), tests=sum(x['tests'] for x in results),
                   passed=all(x['passed'] for x in results), results=results)
    (out / 'summary.json').write_text(json.dumps(summary, indent=2) + '\n')
    print(f"Widget host suite: {summary['tests']} tests / {summary['executables']} executables; "
          f"{'PASS' if summary['passed'] else 'FAIL'}", flush=True)
    return 0 if summary['passed'] else 1


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--manifest', type=Path, required=True)
    parser.add_argument('--out', type=Path, required=True)
    args = parser.parse_args()
    raise SystemExit(run_suite(args.manifest, args.out))
