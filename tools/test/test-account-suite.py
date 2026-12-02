#!/usr/bin/env python3
"""Run every account-area host target via CTest or its documented driver."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import subprocess
import sys
import xml.etree.ElementTree as ET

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
    'tools/test/test_account_suite.py',
    'test/host/test_native_writers_retired.py',
    'test/host/test_booksync_boundaries.py',
    'test/host/test_presentation_geometry.py',
    'test/scripts/test_booksync_font_subset.py',
    'test/scripts/test_shared_builtin_font_tables.py',
    'test/scripts/test_compact_builtin_glyphs.py',
)
GATES = ('tools/test/test-ui-boundary.py', 'tools/test/test-server-boundary.py',
         'tools/test/test-library-contract.py')
# Retained baseline conditional coverage, recorded by #130 and combo5. These
# exact cases may skip; an additional skip (including every Account case) fails.
HTTP_BASELINE_SKIPS = (
    'EspReceiveBufferIsOptInAndIndependentOfBodyChunks/1',
    'FeedNegativeGetRetainsHeadersAndDoesNotReportConnectivity/0',
    'ScopedSessionIsOptInBoundedAndOriginScoped/0',
    'ScopedSessionClosesOnFailureCancellationAndLowHeap/0',
    'ScopedSessionNeverRetainsChunkedFraming/0',
)
BASELINE_SKIPS = {
    (target, 'Transports/HttpDownloaderTest.' + case)
    for target in ('HttpDownloaderTest', 'HttpDownloaderDevicePathTest')
    for case in HTTP_BASELINE_SKIPS
} | {('AdobeFontObfuscationTest', 'AdobeFontObfuscation.SuppliedBookFontsPassPreflightAndRasterize')}


def registered_tests(program, tests):
    """Include wrapper drivers that receive the executable as an argument."""
    return [(index, test) for index, test in enumerate(tests, 1)
            if any(Path(arg).is_absolute() and Path(arg).resolve() == program.resolve()
                   for arg in test.get('command', []))]


def run_ctest(name, entries, build, out, env, baseline=BASELINE_SKIPS):
    """CTest owns arguments, cwd, environment, fixtures and result semantics."""
    report = out / (name + '.xml')
    report.unlink(missing_ok=True)
    # Select registration indices: names can repeat across different binaries.
    selection = '0,0,0,' + ','.join(str(index) for index, _ in entries)
    command = ['ctest', '--test-dir', str(build), '-I', selection,
               '--output-on-failure', '--output-junit', str(report)]
    with (out / (name + '.log')).open('w') as log:
        result = subprocess.run(command, env=env, stdout=log, stderr=subprocess.STDOUT)
    cases = ET.parse(report).getroot().findall('.//testcase') if report.exists() else []
    by_name = {test['name']: test for _, test in entries}
    skips, unexpected = [], []
    for case in cases:
        if case.find('skipped') is None:
            continue
        registration = by_name.get(case.attrib['name'], {})
        key = next((arg.split('=', 1)[1] for arg in registration.get('command', [])
                    if arg.startswith('--gtest_filter=')), case.attrib['name'])
        record = dict(target=name, case=key, ctest_name=case.attrib['name'],
                      reason=ET.tostring(case.find('skipped'), encoding='unicode'))
        (skips if (name, key) in baseline else unexpected).append(record)
    failures = sum(case.find('failure') is not None or case.find('error') is not None for case in cases)
    # Missing GTest JSON is normal for standalone programs. Execution evidence is
    # CTest's per-registration JUnit record, with its real success/skip semantics.
    executed = len(cases) == len(entries) and sorted(c.attrib['name'] for c in cases) == sorted(by_name)
    passed = result.returncode == 0 and executed and not failures and not unexpected
    return dict(name=name, kind='ctest', tests=len(cases), exit_code=result.returncode,
                skipped=len(skips) + len(unexpected), baseline_skips=skips,
                unexpected_skips=unexpected, failures=failures, passed=passed,
                registrations=[dict(index=i, **test) for i, test in entries], command=command)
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
    global ROOT
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--build-dir', type=Path)
    parser.add_argument('--out', type=Path)
    parser.add_argument('--jobs', type=int, default=4)
    parser.add_argument('--base-ref', default=REVIEW_BASE,
                        help='Review base used to include every changed-production-source consumer')
    parser.add_argument('--root', type=Path, default=ROOT,
                        help='Source stack to verify without copying this runner into it')
    parser.add_argument('--font-baseline-dir', type=Path,
                        help='Original retained fonts for the documented subset helper, if selected')
    args = parser.parse_args()
    ROOT = args.root.resolve()
    build = (args.build_dir or ROOT / 'build/account-host').resolve()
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
    tests = json.loads(subprocess.check_output(
        ['ctest', '--test-dir', str(build), '--show-only=json-v1'], env=env, text=True))['tests']
    (out / 'ctest-inventory.json').write_text(json.dumps(tests, indent=2) + '\n')
    results = []

    def run(name, command, kind, report=None):
        print(f'Running complete {name}', flush=True)
        with (out / (name + '.log')).open('w') as log:
            result = subprocess.run(command, cwd=ROOT, env=env, stdout=log, stderr=subprocess.STDOUT)
        data = json.loads(report.read_text()) if report and report.exists() else {}
        if kind == 'http':
            data['tests'] = data.get('scenarios', 0)
        skipped = data.get('skipped', 0)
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
        entries = registered_tests(program, tests)
        if entries:
            results.append(run_ctest(name, entries, build, out, env))
            print(f'{name}: {"PASS" if results[-1]["passed"] else "FAIL"} '
                  f'({results[-1]["tests"]} CTest entries; {results[-1]["skipped"]} skips)', flush=True)
        elif name == 'scalable_font_subset_compare':
            baseline = args.font_baseline_dir
            if baseline is None:
                baseline = out / 'font-baseline'
                baseline.mkdir(exist_ok=True)
                ref = subprocess.check_output(['git', 'rev-parse', 'origin/main'], cwd=ROOT, text=True).strip()
                for font in sorted((ROOT / 'lib/EpdFont/scalableFonts').glob('*.ttf')):
                    (baseline / font.name).write_bytes(subprocess.check_output(
                        ['git', 'show', ref + ':lib/EpdFont/scalableFonts/' + font.name], cwd=ROOT))
                (out / 'font-baseline-ref.txt').write_text(ref + '\n')
            run(name, [str(program), str(baseline.resolve()), str(ROOT / 'lib/EpdFont/scalableFonts')], 'helper')
        else:
            # An unregistered executable is not guessed to be GTest or dropped.
            results.append(dict(name=name, kind='undispatched', tests=0, exit_code=None,
                                skipped=0, passed=False))
            print(f'{name}: FAIL (no CTest registration or documented driver)', flush=True)
    for path in MODULES:
        name = Path(path).stem
        report = out / (name + '.json')
        report.unlink(missing_ok=True)
        module = (Path(__file__).resolve().parent / 'test_account_suite.py'
                  if name == 'test_account_suite' else ROOT / path)
        run(name, [sys.executable, '-c', UNIT_RUNNER, str(module), str(report)], 'unittest', report)
    for path in GATES:
        run(Path(path).stem, [sys.executable, str(ROOT / path)], 'command')
    summary = dict(
        head=subprocess.check_output(['git', 'rev-parse', 'HEAD'], cwd=ROOT, text=True).strip(),
        runner_head=subprocess.check_output(['git', 'rev-parse', 'HEAD'], cwd=Path(__file__).resolve().parent, text=True).strip(),
        runner_sha256=hashlib.sha256(Path(__file__).read_bytes()).hexdigest(),
        base=args.base_ref,
        areas=sorted(str(path.relative_to(ROOT / 'test')) for path in areas),
        targets=[name for name, _, _ in targets], results=results,
        host_cases=sum(r['tests'] for r in results if r['kind'] == 'ctest'),
        baseline_skips=[case for r in results for case in r.get('baseline_skips', [])],
        unexpected_skips=[case for r in results for case in r.get('unexpected_skips', [])],
        python_cases=sum(r['tests'] for r in results if r['kind'] == 'unittest'),
        http_cases=sum(r['tests'] for r in results if r['kind'] == 'http'),
        command_gates=len(GATES), passed=all(r['passed'] for r in results),
    )
    (out / 'summary.json').write_text(json.dumps(summary, indent=2) + '\n')
    print(json.dumps({k: v for k, v in summary.items() if k not in ('results', 'targets', 'areas')}, indent=2))
    return 0 if summary['passed'] else 1


if __name__ == '__main__':
    sys.exit(main())
