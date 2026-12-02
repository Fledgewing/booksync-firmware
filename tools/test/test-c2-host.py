#!/usr/bin/env python3
"""Run every BookSync host target/case, shared actions and C2's Python guards."""
import argparse
import json
import os
from pathlib import Path
import re
import subprocess
import sys
import xml.etree.ElementTree as ET

ROOT = Path(__file__).resolve().parents[2]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--build-dir', type=Path, required=True)
    parser.add_argument('--out', type=Path, required=True)
    parser.add_argument('--jobs', type=int, default=6)
    args = parser.parse_args()
    build, out = args.build_dir.resolve(), args.out.resolve()
    out.mkdir(parents=True, exist_ok=True)
    query = build / '.cmake/api/v1/query/codemodel-v2'
    query.parent.mkdir(parents=True, exist_ok=True)
    query.touch()
    results = []

    def run(command, name, env=None):
        log = out / (name + '.log')
        with log.open('w') as output:
            result = subprocess.run(list(map(str, command)), cwd=ROOT, text=True,
                                    stdout=output, stderr=subprocess.STDOUT, env=env)
        contents = log.read_text()
        record = {'name': name, 'command': list(map(str, command)), 'exit': result.returncode}
        counts = re.findall(r'Ran (\d+) tests? in', contents)
        if counts:
            record['python_cases'] = int(counts[-1])
        record['skipped'] = bool(re.search(r'OK \(skipped=|skipped=[1-9]', contents))
        results.append(record)
        print(f"{name}: {'PASS' if result.returncode == 0 else 'FAIL'}", flush=True)
        return result.returncode == 0

    if not run(['cmake', '-S', ROOT / 'test', '-B', build], 'configure'):
        return 1
    reply = build / '.cmake/api/v1/reply'
    index = json.loads(max(reply.glob('index-*.json'), key=lambda p: p.stat().st_mtime).read_text())
    model = json.loads((reply / index['reply']['codemodel-v2']['jsonFile']).read_text())
    targets = []
    for reference in model['configurations'][0]['targets']:
        target = json.loads((reply / reference['jsonFile']).read_text())
        source = Path(target['paths']['source'])
        if not source.is_absolute():
            source = ROOT / 'test' / source
        if target['type'] == 'EXECUTABLE' and (
                source.is_relative_to(ROOT / 'test/host') or target['name'] == 'TouchActionButtonsTest'):
            targets.append(target['name'])
    assert {'SavedChangesTest', 'SettingsGenerationTest', 'TouchActionButtonsTest',
            'BookSyncIndexTest', 'BookSyncLayoutTest', 'BookSyncLayoutEditorTest',
            'BookSyncRemindersTest', 'BookSyncReminderGateTest', 'BookSyncReminderSheetTest',
            'BookSyncHostPhaseE2E'} <= set(targets)
    (out / 'targets.json').write_text(json.dumps(sorted(targets), indent=2) + '\n')
    built = run(['cmake', '--build', build, '--parallel', args.jobs, '--target', *sorted(targets)], 'build')
    selected = []
    covered = set()
    if built:
        listing = subprocess.run(['ctest', '--test-dir', str(build), '--show-only=json-v1'],
                                 cwd=ROOT, text=True, capture_output=True, check=True)
        tests = json.loads(listing.stdout)['tests']
        for test in tests:
            props = {p['name']: p['value'] for p in test.get('properties', [])}
            cwd = Path(props.get('WORKING_DIRECTORY', build))
            command = test.get('command', [])
            if (cwd.is_relative_to(build / 'host') or
                    any('/test/host/' in str(arg) or '/tools/test/' in str(arg) or
                        'test_shared_builtin_font_tables.py' in str(arg) for arg in command) or
                    any(Path(str(arg)).name == 'TouchActionButtonsTest' for arg in command)):
                assert not props.get('DISABLED', False), test['name']
                selected.append(test['name'])
                covered.update(Path(str(arg)).name for arg in command if Path(str(arg)).name in targets)
        assert selected
        assert set(targets) - covered == {'BookSyncHostPhaseE2E'}, set(targets) - covered
        (out / 'ctest-cases.txt').write_text('\n'.join(selected) + '\n')
        run(['ctest', '--test-dir', build, '--tests-from-file', out / 'ctest-cases.txt',
             '--output-on-failure', '--no-tests=error', '--output-junit', out / 'ctest.xml'], 'ctest')
        # This socket-fixture executable intentionally has no CTest entry.
        # Exercise all five existing scenarios and prohibit external accounts.
        fixture_env = {k: v for k, v in os.environ.items() if not k.startswith('BOOKSYNC_PHASE_')}
        run([sys.executable, ROOT / 'test/simulator/phase_http.py', 'host',
             '--program', build / 'host/phase_http/BookSyncHostPhaseE2E',
             '--out', out / 'phase-http'], 'phase-http-scenarios', env=fixture_env)
        if results[-1]['exit'] == 0:
            covered.add('BookSyncHostPhaseE2E')
    # Unregistered host guards, all CI harness/parser tests, and the new compact
    # decoder's complete registered-face comparison. No case-name filters.
    for directory, pattern, name in [
        ('test/host', 'test_presentation_geometry.py', 'geometry-cases'),
        ('tools/ci', 'test_*.py', 'ci-cases'),
        ('test/scripts', 'test_compact_builtin_glyphs.py', 'compact-glyph-cases'),
    ]:
        run([sys.executable, '-m', 'unittest', 'discover', '-s', directory, '-p', pattern], name)
    # Keep the documented suite identical to the three required guard commands,
    # including their rejection cases and isolated compile/link/offline boots.
    run([sys.executable, ROOT / 'tools/test/test-ui-boundary.py'], 'ui-boundary')
    run([sys.executable, ROOT / 'tools/test/test-server-boundary.py'], 'server-boundary')
    run([sys.executable, ROOT / 'tools/test/test-library-contract.py'], 'library-contract')
    skipped = 0
    if (out / 'ctest.xml').exists():
        xml = ET.parse(out / 'ctest.xml').getroot()
        skipped = len(xml.findall('.//skipped'))
        assert len(xml.findall('.//testcase')) == len(selected)
    summary = {'targets': len(targets), 'ctest_entries': len(selected),
               'additional_python_cases': sum(r.get('python_cases', 0) for r in results),
               'additional_host_scenarios': 5 if 'BookSyncHostPhaseE2E' in covered else 0,
               'all_executables_exercised': set(targets) <= covered,
               'skipped': skipped, 'results': results,
               'passed': built and set(targets) <= covered and not skipped and
                         all(r['exit'] == 0 and not r['skipped'] for r in results)}
    (out / 'summary.json').write_text(json.dumps(summary, indent=2) + '\n')
    print(json.dumps({key: value for key, value in summary.items() if key != 'results'}), flush=True)
    return 0 if summary['passed'] else 1


if __name__ == '__main__':
    sys.exit(main())
