#!/usr/bin/env python3
"""Build and run complete C4 host targets; no case filters or skipped tests."""
import argparse
import hashlib
import json
import os
import re
from pathlib import Path
import subprocess
import sys
import xml.etree.ElementTree as ET

ROOT = Path(__file__).resolve().parents[2]
# Each directory is run in full, including future cases in its targets.
SUITES = {
    'host/settings_controls': ['BookSyncSettingsControlsTest'],
    'host/settings_security': ['BookSyncSettingsSecurityTest'],
    'host/card_controls': ['BookSyncCardControlsTest'],
    'host/font_assets': ['BookSyncFontAssetsTest'],
    'host/reader_tools': ['BookSyncReaderToolsTest'],
    'host/continue_widget': ['BookSyncContinueWidgetTest'],
    'dictionary_lookup': ['DictionaryLookupTest'],
    'language_cache': ['LanguageCacheTest', 'FlashReadOnlyTest', 'I18nIntegrationTool',
                       'LanguageSettingsAtomicTest', 'LanguageAllocationTest'],
    'touch_action_buttons': ['TouchActionButtonsTest'],
    'dict_layout': ['DictLayoutTest'],
    'lookup_history': ['LookupHistoryTest'],
    'frontlight_schedule': ['FrontlightScheduleTest'],
    'input_release_guard': ['InputReleaseGuardTest'],
    'release_suppression': ['ReleaseSuppressionTest'],
    'screen_calibration': ['screen_calibration', 'screen_calibration_sticky',
                           'screen_calibration_x4_pro', 'screen_calibration_x4_classic',
                           'screen_calibration_eego_a4'],
}
EXTRA_SUITES = [
    'tools/test/test-ui-boundary.py',
    'tools/test/test-server-boundary.py',
    'tools/test/test-library-contract.py',
    'test/scripts/test_booksync_font_subset.py',
    'test/scripts/test_shared_builtin_font_tables.py',
    'test/scripts/test_compact_builtin_glyphs.py',
    'test/host/test_presentation_geometry.py',
    'test/scripts/test_upstream_ports.py',
]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--build-dir', type=Path, default=ROOT / 'build/booksync-c4')
    parser.add_argument('--jobs', type=int, default=min(4, os.cpu_count() or 1))
    args = parser.parse_args()
    build = (ROOT / args.build_dir).resolve()
    logs = build / 'c4-full-suite'
    logs.mkdir(parents=True, exist_ok=True)
    results = []
    test_env = dict(os.environ)
    for setting in ('GTEST_FILTER', 'GTEST_TOTAL_SHARDS', 'GTEST_SHARD_INDEX'):
        test_env.pop(setting, None)

    def run(name, command):
        print(name, flush=True)
        result = subprocess.run(command, cwd=ROOT, env=test_env, text=True, stdout=subprocess.PIPE,
                                stderr=subprocess.STDOUT)
        (logs / (name + '.log')).write_text(result.stdout)
        record = {'name': name, 'command': list(map(str, command)), 'exit_code': result.returncode}
        record['python_cases'] = sum(map(int, re.findall(r'Ran (\d+) tests?\b', result.stdout)))
        results.append(record)
        if result.returncode:
            print(result.stdout, flush=True)
        return record

    # Run the independent guards and regressions even if CMake later fails.
    for script in EXTRA_SUITES:
        run(Path(script).stem, [sys.executable, str(ROOT / script)])

    configure = run('configure', ['cmake', '-S', str(ROOT / 'test'), '-B', str(build),
                                  '-DCMAKE_BUILD_TYPE=Release', '-DPython3_EXECUTABLE=' + sys.executable])
    if configure['exit_code']:
        return 1
    targets = [target for suite in SUITES.values() for target in suite]
    built = run('build', ['cmake', '--build', str(build), '--parallel', str(args.jobs), '--target', *targets])
    if built['exit_code']:
        return 1
    count = 0
    for directory in SUITES:
        name = directory.replace('/', '-')
        test_dir = build / directory
        inventory = subprocess.run(['ctest', '--test-dir', str(test_dir), '--show-only=json-v1'],
                                   cwd=ROOT, env=test_env, text=True, capture_output=True, check=True)
        registered = json.loads(inventory.stdout)['tests']
        planned = {test['name'] for test in registered}
        # Cached CMake discovery must not hide cases from a formerly filtered
        # run. Compare its commands with each actual executable's full list.
        discovery_complete = True
        if 'gtest_discover_tests' in (ROOT / 'test' / directory / 'CMakeLists.txt').read_text():
            executable_cases = set()
            for target in SUITES[directory]:
                listing = subprocess.run([str(test_dir / target), '--gtest_list_tests'],
                                         cwd=ROOT, env=test_env, text=True, capture_output=True, check=True)
                suite = ''
                for line in listing.stdout.splitlines():
                    label = line.split('#', 1)[0].strip()
                    if not line.startswith(' ') and label.endswith('.'):
                        suite = label
                    elif line.startswith('  ') and label:
                        executable_cases.add(suite + label)
            filters = {arg.split('=', 1)[1] for test in registered for arg in test['command']
                       if arg.startswith('--gtest_filter=')}
            discovery_complete = filters == executable_cases
        junit = logs / (name + '.xml')
        record = run(name, ['ctest', '--test-dir', str(test_dir), '--output-on-failure',
                            '--no-tests=error', '--output-junit', str(junit)])
        cases = list(ET.parse(junit).getroot().iter('testcase')) if junit.exists() else []
        actual = {case.attrib['name'] for case in cases}
        skipped = [case.attrib['name'] for case in cases if case.find('skipped') is not None]
        complete = (discovery_complete and bool(planned) and actual == planned
                    and len(cases) == len(planned) and not skipped)
        record.update(test_count=len(cases), registered_count=len(planned), skipped=skipped,
                      complete=complete)
        if not complete:
            record['exit_code'] = record['exit_code'] or 1
            print(f'{name}: incomplete or skipped cases; expected={sorted(planned)}, actual={sorted(actual)}', flush=True)
        count += len(cases)
        print(f"{name}: {len(cases)} cases, exit {record['exit_code']}", flush=True)
    failures = [record['name'] for record in results if record['exit_code']]
    extra_names = {Path(script).stem for script in EXTRA_SUITES}
    python_cases = sum(record['python_cases'] for record in results if record['name'] in extra_names)
    summary = {'head': subprocess.check_output(['git', 'rev-parse', 'HEAD'], cwd=ROOT, text=True).strip(),
               'runner_sha256': hashlib.sha256(Path(__file__).read_bytes()).hexdigest(),
               'ctest_cases': count, 'python_cases': python_cases, 'targets': targets, 'results': results,
               'failures': failures, 'passed': not failures}
    (logs / 'summary.json').write_text(json.dumps(summary, indent=2) + '\n')
    print(f'C4 complete host suite: {count} CTest cases; {python_cases} Python cases in {len(EXTRA_SUITES)} additional complete suites; failures={failures}', flush=True)
    return bool(failures)


if __name__ == '__main__':
    sys.exit(main())
