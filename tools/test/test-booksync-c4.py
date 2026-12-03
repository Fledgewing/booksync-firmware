#!/usr/bin/env python3
"""Build every host target and run every registered CTest entry plus C4 guards."""
import argparse
from collections import Counter
import hashlib
import json
import os
import re
from pathlib import Path
import subprocess
import sys
import xml.etree.ElementTree as ET

ROOT = Path(__file__).resolve().parents[2]
# These owned areas additionally reject conditional skips; CTest itself runs globally.
SUITES = {
    'host/settings_controls': ['BookSyncSettingsControlsTest'],
    'host/settings_security': ['BookSyncSettingsSecurityTest', 'BookSyncSettingsCodeFileTest'],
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
    'test/scripts/test_simulator_capture_completion.py',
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
    parser.add_argument('--build-dir', type=Path, default=ROOT / 'build/host')
    parser.add_argument('--jobs', type=int, default=min(4, os.cpu_count() or 1))
    args = parser.parse_args()
    build = (ROOT / args.build_dir).resolve()
    logs = build / 'c4-full-suite'
    logs.mkdir(parents=True, exist_ok=True)
    results = []
    test_env = dict(os.environ)
    for setting in ('GTEST_FILTER', 'GTEST_TOTAL_SHARDS', 'GTEST_SHARD_INDEX',
                    'CTEST_TEST_INCLUDE_REGEX', 'CTEST_TEST_EXCLUDE_REGEX',
                    'CTEST_LABELS_INCLUDE_REGEX', 'CTEST_LABELS_EXCLUDE_REGEX'):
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
    # main.cpp and shared retained files have consumers outside the C4 directories.
    # Build the default ALL target and run CTest at its root; never select a subset.
    built = run('build', ['cmake', '--build', str(build), '--parallel', str(args.jobs)])
    if built['exit_code']:
        return 1
    inventory = subprocess.run(['ctest', '--test-dir', str(build), '--show-only=json-v1'],
                               cwd=ROOT, env=test_env, text=True, capture_output=True, check=True)
    (logs / 'ctest-inventory.json').write_text(inventory.stdout)
    registered = json.loads(inventory.stdout)['tests']
    planned = Counter(test['name'] for test in registered)
    assert 'SleepChargeOverlayRegression' in planned
    # Check every GTest executable against its unfiltered discovery, including
    # retained/shared targets; cached focused discovery must not hide cases.
    executable_filters = {}
    owned_names = set()
    for test in registered:
        command = test['command']
        for arg in command:
            if arg.startswith('--gtest_filter='):
                executable_filters.setdefault(command[0], set()).add(arg.split('=', 1)[1])
        properties = {prop['name']: prop['value'] for prop in test['properties']}
        working = Path(properties.get('WORKING_DIRECTORY', build))
        directory = working.relative_to(build).as_posix() if working.is_relative_to(build) else None
        if directory in SUITES:
            owned_names.add(test['name'])
    mismatches = {}
    for executable, filters in executable_filters.items():
        listing = subprocess.run([executable, '--gtest_list_tests'], cwd=ROOT, env=test_env,
                                 text=True, capture_output=True, check=True)
        suite = ''
        cases = set()
        for line in listing.stdout.splitlines():
            label = line.split('#', 1)[0].strip()
            if not line.startswith(' ') and label.endswith('.'):
                suite = label
            elif line.startswith('  ') and label:
                cases.add(suite + label)
        if filters != cases:
            mismatches[executable] = {'missing': sorted(cases - filters),
                                      'extra': sorted(filters - cases)}
    (logs / 'discovery.json').write_text(json.dumps(mismatches, indent=2) + '\n')
    junit = logs / 'host-all.xml'
    record = run('host-all', ['ctest', '--test-dir', str(build), '--output-on-failure',
                               '--no-tests=error', '--output-junit', str(junit)])
    cases = list(ET.parse(junit).getroot().iter('testcase')) if junit.exists() else []
    actual = Counter(case.attrib['name'] for case in cases)
    skipped = [case.attrib['name'] for case in cases if case.find('skipped') is not None]
    owned_skipped = sorted(owned_names.intersection(skipped))
    complete = bool(planned) and actual == planned and not mismatches and not owned_skipped
    record.update(test_count=len(cases), registered_count=len(registered), skipped=skipped,
                  owned_skipped=owned_skipped, complete=complete)
    if not complete:
        record['exit_code'] = record['exit_code'] or 1
        print('Incomplete discovery/execution or skipped owned cases; inspect inventory, discovery and JUnit.', flush=True)
    count = len(cases)
    print(f"All host CTest: {count} entries; {len(skipped)} conditional skips; exit {record['exit_code']}", flush=True)
    failures = [record['name'] for record in results if record['exit_code']]
    extra_names = {Path(script).stem for script in EXTRA_SUITES}
    python_cases = sum(record['python_cases'] for record in results if record['name'] in extra_names)
    summary = {'head': subprocess.check_output(['git', 'rev-parse', 'HEAD'], cwd=ROOT, text=True).strip(),
               'runner_sha256': hashlib.sha256(Path(__file__).read_bytes()).hexdigest(),
               'ctest_cases': count, 'python_cases': python_cases, 'gtest_executables': len(executable_filters), 'conditional_skips': skipped, 'results': results,
               'failures': failures, 'passed': not failures}
    (logs / 'summary.json').write_text(json.dumps(summary, indent=2) + '\n')
    print(f'Complete root host suite: {count} CTest cases; {python_cases} Python cases in {len(EXTRA_SUITES)} additional complete suites; failures={failures}', flush=True)
    return bool(failures)


if __name__ == '__main__':
    sys.exit(main())
