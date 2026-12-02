#!/usr/bin/env python3
"""Full retired-native gate comparing every existing simulator image to base.

First collect base-profile boot.py reports in a separate directory. Physical
measurements always follow a clean build and use the repository reserve gate.
No upload, device, tag, release or budget/boundary exception is permitted here.
"""
import argparse
import concurrent.futures
import hashlib
import json
from pathlib import Path
import subprocess
import shutil
import threading
import sys

ROOT = Path(__file__).resolve().parents[1]  # installed under scripts/
PHYSICAL = ('default', 'x4-pro', 'x4-classic')
SIMULATORS = ('simulator-X3', 'x4-pro-simulator', 'x4-classic-simulator')
IMAGES = {'.pgm', '.pbm', '.ppm', '.png', '.bmp'}


def images(directory):
    return {str(path.relative_to(directory)): hashlib.sha256(path.read_bytes()).hexdigest()
            for path in directory.rglob('*') if path.is_file() and path.suffix.lower() in IMAGES}


def references(directory):
    return {str(path.relative_to(directory)): hashlib.sha256(path.read_bytes()).hexdigest()
            for path in directory.rglob('*.reference') if path.is_file()}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--baseline', type=Path, required=True,
                        help='Directory containing the three base simulator report directories')
    parser.add_argument('--jobs', type=int, default=6)
    args = parser.parse_args()
    if args.jobs < 1:
        parser.error('--jobs must be positive')
    baseline = args.baseline.resolve()
    if baseline == (ROOT / 'reports').resolve():
        parser.error('baseline must be a separate immutable copy of base reports')
    for profile in SIMULATORS:
        if not images(baseline / profile):
            parser.error('missing baseline simulator images: ' + profile)
    out = ROOT / 'reports/trim/final'
    out.mkdir(parents=True, exist_ok=True)
    results = []
    result_lock = threading.Lock()

    def run(name, command):
        print(name + ': RUN', flush=True)
        with (out / (name + '.log')).open('w') as log:
            code = subprocess.run(command, cwd=ROOT, stdout=log, stderr=subprocess.STDOUT).returncode
        with result_lock:
            results.append({'name': name, 'command': command, 'exit': code})
            (out / 'checks.json').write_text(json.dumps(results, indent=2) + '\n')
        print(name + (': PASS' if code == 0 else ': FAIL'), flush=True)
        return code == 0

    python = sys.executable
    for guard in ('test-ui-boundary.py', 'test-server-boundary.py', 'test-library-contract.py'):
        run(guard, [python, 'tools/test/' + guard])
    # host.py includes the complete CTest suite and retained CI harness checks.
    run('host', [python, 'tools/ci/host.py'])
    for profile in PHYSICAL:
        cleaned = run('clean-' + profile, ['pio', 'run', '-e', profile, '-t', 'clean'])
        built = cleaned and run('build-' + profile, ['pio', 'run', '-e', profile, '-j', str(args.jobs)])
        if built:
            # measure.py reads this documented log path for the application RAM summary.
            (ROOT / 'reports' / (profile + '.log')).write_bytes((out / ('build-' + profile + '.log')).read_bytes())
            run('measure-' + profile, [python, 'tools/ci/measure.py', profile])
    # Builds share generated inputs and remain serial. Scenario ports, SD roots
    # and output directories are profile-isolated; run those independent suites
    # concurrently after all binaries are ready.
    built_native = {profile: run('build-' + profile, ['pio', 'run', '-e', profile, '-j', str(args.jobs)])
                    for profile in SIMULATORS}

    def boot(profile):
        if not built_native[profile]:
            return profile, False
        # Base evidence has an immutable copy. Never compare stale screenshots
        # left in the working output directory by that earlier run.
        destination = ROOT / 'reports' / profile
        if destination.exists():
            shutil.rmtree(destination)
        return profile, run('boot-' + profile, [python, 'test/simulator/boot.py', profile])

    with concurrent.futures.ThreadPoolExecutor(max_workers=len(SIMULATORS)) as executor:
        passed_native = dict(executor.map(boot, SIMULATORS))
    comparisons = {}
    for profile in SIMULATORS:
        passed = passed_native[profile]
        before = images(baseline / profile)
        after = images(ROOT / 'reports' / profile)
        manifest = out / (profile + '-capture-sha256.json')
        manifest.write_text(json.dumps({'base': before, 'head': after}, indent=2, sort_keys=True) + '\n')
        changed = sorted(path for path in before.keys() & after.keys() if before[path] != after[path])
        old_references = references(baseline / profile)
        new_references = references(ROOT / 'reports' / profile)
        changed_references = sorted(path for path in old_references
                                    if new_references.get(path) != old_references[path])
        comparisons[profile] = {'base_images': len(before), 'head_images': len(after),
            'removed': sorted(before.keys() - after.keys()), 'added': sorted(after.keys() - before.keys()),
            'changed': changed, 'changed_existing_references': changed_references,
            'added_test_references': sorted(new_references.keys() - old_references.keys()),
            'manifest_sha256': hashlib.sha256(manifest.read_bytes()).hexdigest(),
            'identical': passed and bool(before) and before == after and not changed_references}
        print(profile + ': capture identity ' + str(comparisons[profile]['identical']), flush=True)
    (out / 'capture-identity.json').write_text(json.dumps(comparisons, indent=2) + '\n')
    return not (all(row['exit'] == 0 for row in results) and all(row['identical'] for row in comparisons.values()))


if __name__ == '__main__':
    raise SystemExit(main())
