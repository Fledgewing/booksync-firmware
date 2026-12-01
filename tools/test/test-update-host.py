#!/usr/bin/env python3
"""Run the complete Updates host area and every host target changed by its stack."""
import argparse
import json
from pathlib import Path
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[2]
# Whole directories, never case-name filters. File API discovery includes every
# executable, including foreach-generated signature targets and language tools.
AREAS = (
    'host/update_verify', 'host/update_install', 'host/version',
    'host/live_adapter', 'host/admission', 'host/file_publish',
    'host/settings_controls', 'host/settings_security', 'host/card_controls',
    'host/font_assets', 'host/reader_tools', 'host/recovery',
    'dictionary_lookup', 'language_cache',
)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--jobs', type=int, default=6)
    parser.add_argument('--cmake-arg', action='append', default=[])
    args = parser.parse_args()
    build = ROOT / 'build/host'
    query = build / '.cmake/api/v1/query/codemodel-v2'
    query.parent.mkdir(parents=True, exist_ok=True)
    query.touch()
    summary = {'areas': list(AREAS), 'commands': [], 'ctest_cases': 0}
    failed = []

    def run(name, command):
        print(f'\n{name}:', ' '.join(map(str, command)), flush=True)
        result = subprocess.run(list(map(str, command)), cwd=ROOT)
        summary['commands'].append({'name': name, 'command': list(map(str, command)),
                                    'exit': result.returncode})
        if result.returncode:
            failed.append(name)
        return result.returncode == 0

    if not run('configure', ['cmake', '-S', ROOT / 'test', '-B', build,
                            f'-DPython3_EXECUTABLE={sys.executable}', *args.cmake_arg]):
        return 1
    reply = build / '.cmake/api/v1/reply'
    index = json.loads(max(reply.glob('index-*.json'), key=lambda p: p.stat().st_mtime).read_text())
    model = json.loads((reply / index['reply']['codemodel-v2']['jsonFile']).read_text())
    targets = []
    covered = set()
    for entry in model['configurations'][0]['targets']:
        target = json.loads((reply / entry['jsonFile']).read_text())
        area = target.get('paths', {}).get('source')
        if target['type'] == 'EXECUTABLE' and area in AREAS:
            targets.append(target['name'])
            covered.add(area)
    if covered != set(AREAS):
        raise RuntimeError(f'Missing executable targets for: {set(AREAS) - covered}')
    summary['targets'] = sorted(targets)
    run('build all area executables', ['cmake', '--build', build, '--parallel', args.jobs,
                                      '--target', *sorted(targets)])
    summary['ctest_inventory'] = {}
    for area in AREAS:
        command = ['ctest', '--test-dir', str(build / area)]
        inventory = json.loads(subprocess.check_output(command + ['--show-only=json-v1'], text=True))
        names = [test['name'] for test in inventory['tests']]
        if not names:
            raise RuntimeError(f'No tests registered in {area}')
        summary['ctest_inventory'][area] = names
        summary['ctest_cases'] += len(names)
        run(area, command + ['--output-on-failure', '--no-tests=error', '--parallel', args.jobs])

    # These changed host/guard suites are not all registered with CTest. The UI
    # entry point runs its entire rejection suite and the Library compile/link
    # contract (including both offline boots); no guard implementation changes.
    for script in ('tools/test/test-ui-boundary.py', 'tools/test/test-server-boundary.py',
                   'tools/test/test-library-contract.py',
                   'test/host/test_native_writers_retired.py', 'tools/ci/test_size.py'):
        run(script, [sys.executable, ROOT / script])
    run('update descriptor packer', [sys.executable, '-m', 'unittest', 'discover',
                                    '-s', 'test/host/update_descriptor', '-p', 'test_*.py', '-v'])
    for suite in ('test_booksync_font_subset.py', 'test_shared_builtin_font_tables.py',
                  'test_compact_builtin_glyphs.py'):
        run(suite, [sys.executable, '-m', 'unittest', 'discover',
                    '-s', 'test/scripts', '-p', suite, '-v'])
    summary['failed_commands'] = failed
    (build / 'update-host-summary.json').write_text(json.dumps(summary, indent=2) + '\n')
    print(f"\nUpdates full host suite: {len(targets)} executables; "
          f"{summary['ctest_cases']} CTest cases; {len(failed)} failing commands", flush=True)
    return int(bool(failed))


if __name__ == '__main__':
    sys.exit(main())
