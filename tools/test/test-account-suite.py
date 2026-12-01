#!/usr/bin/env python3
"""Run every account-area host target and guard, without case filters or skips."""
import argparse
import json
import os
from pathlib import Path
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[2]
REVIEW_BASE = '30303c1cbe03bb4ede38e9ceba923142ebbcd366'
# Keep the prior complete account integration coverage when shared code moves
# upstream. Changed-source discovery below can add areas, never silently remove
# these existing executable families.
AREAS = (
    'clipping_sync',
    'host/account',
    'host/account_surface',
    'host/achievements_widget',
    'host/activation',
    'host/battery_widget',
    'host/booklist_renderer',
    'host/buddy_widget',
    'host/continue_widget',
    'host/credentials',
    'host/device_index',
    'host/dust_capture',
    'host/dust_widget',
    'host/glyph_widget',
    'host/highlight_widget',
    'host/lifecycle_annotations',
    'host/lifecycle_match',
    'host/lifecycle_progress',
    'host/lifecycle_state',
    'host/lifecycle_stats',
    'host/light_controls',
    'host/live_adapter',
    'host/native_annotations',
    'host/native_application',
    'host/native_evidence',
    'host/native_personal',
    'host/next_stop',
    'host/personal_renderer',
    'host/phase_http',
    'host/service_choice',
    'host/sync_widget',
    'host/time_widgets',
    'host/widget_host',
    'host/widget_profile',
    'host/word_widget',
    'host/year_ago',
    'progress_sync',
    'sync_ids',
    'sync_pending',
    'touch_action_buttons',
)
MODULES = (
    'test/host/test_native_writers_retired.py',
    'test/host/test_booksync_boundaries.py',
    'test/host/test_presentation_geometry.py',
    'test/scripts/test_booksync_font_subset.py',
    'test/scripts/test_shared_builtin_font_tables.py',
    'test/scripts/test_compact_builtin_glyphs.py',
)
GATES = ('tools/test/test-ui-boundary.py', 'tools/test/test-server-boundary.py',
         'tools/test/test-library-contract.py')
UNIT_RUNNER = '''
import importlib.util, json, sys, unittest
spec = importlib.util.spec_from_file_location('account_suite_module', sys.argv[1])
module = importlib.util.module_from_spec(spec)
sys.modules[spec.name] = module
spec.loader.exec_module(module)
result = unittest.TextTestRunner(verbosity=2).run(unittest.defaultTestLoader.loadTestsFromModule(module))
report = dict(tests=result.testsRun, failures=len(result.failures), errors=len(result.errors), skipped=len(result.skipped))
with open(sys.argv[2], 'w') as out: json.dump(report, out, indent=2)
sys.exit(not result.wasSuccessful() or bool(result.skipped))
'''


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--build-dir', type=Path, default=ROOT / 'build/account-host')
    parser.add_argument('--out', type=Path)
    parser.add_argument('--jobs', type=int, default=4)
    parser.add_argument('--base-ref', default=REVIEW_BASE,
                        help='Review base used to include every changed-production-source consumer')
    args = parser.parse_args()
    build = args.build_dir.resolve()
    out = (args.out or build / 'account-suite-results').resolve()
    out.mkdir(parents=True, exist_ok=True)
    env = {k: v for k, v in os.environ.items()
           if not k.startswith(('GTEST_', 'BOOKSYNC_PHASE_'))}
    env['BOOKSYNC_HOST_BUILD'] = str(build)
    env['BOOKSYNC_PHASE_OUT'] = str(out / 'phase-http')
    query = build / '.cmake/api/v1/query/codemodel-v2'
    query.parent.mkdir(parents=True, exist_ok=True)
    query.touch()
    subprocess.run(['cmake', '-S', str(ROOT / 'test'), '-B', str(build)], cwd=ROOT, env=env, check=True)
    reply = build / '.cmake/api/v1/reply'
    index = json.loads(max(reply.glob('index-*.json'), key=lambda p: p.stat().st_mtime).read_text())
    model = json.loads((reply / index['reply']['codemodel-v2']['jsonFile']).read_text())
    source_root = Path(model['paths']['source'])
    areas = {(ROOT / 'test' / area).resolve() for area in AREAS}
    changed = {(ROOT / path).resolve() for path in subprocess.check_output(
        ['git', 'diff', '--name-only', args.base_ref, '--', 'src', 'lib', 'include', 'test'],
        cwd=ROOT, text=True).splitlines()}
    executables = []
    for ref in model['configurations'][0]['targets']:
        target = json.loads((reply / ref['jsonFile']).read_text())
        source = (source_root / target['paths']['source']).resolve()
        if target['type'] != 'EXECUTABLE':
            continue
        inputs = {(source_root / item['path']).resolve() for item in target.get('sources', [])}
        cmake_changes = [path.parent for path in changed if path.name == 'CMakeLists.txt']
        if inputs & changed or any(source.is_relative_to(path) for path in cmake_changes):
            areas.add(source)
        executables.append((target['name'], build / target['artifacts'][0]['path'], source))
    targets = [target for target in executables if target[2] in areas]
    if not any(name == 'BookSyncHostPhaseE2E' for name, _, _ in targets):
        raise SystemExit('Complete host suite requires pkg-config and libcurl for BookSyncHostPhaseE2E')
    missing = areas - {source for _, _, source in targets}
    if missing:
        raise SystemExit(f'Area has no discovered test executable: {sorted(map(str, missing))}')
    targets.sort()
    (out / 'inventory.json').write_text(json.dumps({
        'base': args.base_ref,
        'changed_source_inputs': sorted(str(path.relative_to(ROOT)) for path in changed),
        'areas': sorted(str(path.relative_to(ROOT / 'test')) for path in areas),
        'targets': [name for name, _, _ in targets],
        'case_filters': False,
    }, indent=2) + '\n')
    print(f'Building all {len(targets)} discovered host executables', flush=True)
    subprocess.run(['cmake', '--build', str(build), '--parallel', str(args.jobs),
                    '--target', *[name for name, _, _ in targets]], cwd=ROOT, env=env, check=True)
    results = []

    def run(name, command, kind, report=None):
        print(f'Running complete {name}', flush=True)
        with (out / (name + '.log')).open('w') as log:
            result = subprocess.run(command, cwd=ROOT, env=env, stdout=log, stderr=subprocess.STDOUT)
        data = json.loads(report.read_text()) if report and report.exists() else {}
        if kind == 'http':
            data['tests'] = data.get('scenarios', 0)
        skipped = data.get('skipped', 0)
        if kind == 'gtest':
            skipped += sum(case.get('result') != 'COMPLETED'
                           for suite in data.get('testsuites', []) for case in suite.get('testsuite', []))
        passed = result.returncode == 0 and not skipped and (not report or bool(data.get('tests')))
        results.append(dict(name=name, kind=kind, tests=data.get('tests', 0),
                            exit_code=result.returncode, skipped=skipped, passed=passed))
        print(f'{name}: {"PASS" if passed else "FAIL"} ({data.get("tests", 0)} cases)', flush=True)

    for name, program, _ in targets:
        if name == 'BookSyncHostPhaseE2E':
            report = out / 'phase-http/phase-http.json'
            report.unlink(missing_ok=True)
            run(name, [sys.executable, str(ROOT / 'test/simulator/phase_http.py'), 'host'], 'http', report)
            continue
        report = out / (name + '.json')
        report.unlink(missing_ok=True)
        run(name, [str(program), '--gtest_also_run_disabled_tests', '--gtest_output=json:' + str(report)], 'gtest', report)
    for path in MODULES:
        name = Path(path).stem
        report = out / (name + '.json')
        report.unlink(missing_ok=True)
        run(name, [sys.executable, '-c', UNIT_RUNNER, str(ROOT / path), str(report)], 'unittest', report)
    for path in GATES:
        run(Path(path).stem, [sys.executable, str(ROOT / path)], 'command')
    summary = dict(
        head=subprocess.check_output(['git', 'rev-parse', 'HEAD'], cwd=ROOT, text=True).strip(),
        base=args.base_ref,
        areas=sorted(str(path.relative_to(ROOT / 'test')) for path in areas),
        targets=[name for name, _, _ in targets], results=results,
        host_cases=sum(r['tests'] for r in results if r['kind'] == 'gtest'),
        python_cases=sum(r['tests'] for r in results if r['kind'] == 'unittest'),
        http_cases=sum(r['tests'] for r in results if r['kind'] == 'http'),
        command_gates=len(GATES), passed=all(r['passed'] for r in results),
    )
    (out / 'summary.json').write_text(json.dumps(summary, indent=2) + '\n')
    print(json.dumps({k: v for k, v in summary.items() if k not in ('results', 'targets', 'areas')}, indent=2))
    return 0 if summary['passed'] else 1


if __name__ == '__main__':
    sys.exit(main())
