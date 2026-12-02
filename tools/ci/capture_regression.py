#!/usr/bin/env python3
"""Capture retained galleries and compare raw PGM bytes outside F36b; no devices."""
import argparse
from concurrent.futures import ThreadPoolExecutor
import hashlib
import json
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import time

PROFILES = ('simulator-X3', 'x4-pro-simulator', 'x4-classic-simulator')
# Presentation drivers only. Boot and live transport have separate acceptance
# commands; this list measures the retained Library, Series and widget pixels.
CHECKS = (
    'achievements_widget', 'battery_widget', 'booklist_cancel', 'booklist_widget',
    'buddy_widget', 'calendar_widgets', 'catalog_surface', 'collection_cards',
    'compact_viewport', 'continue_widget', 'daily_widgets', 'device_widgets',
    'dust_widget', 'editor', 'geometry', 'glyph_widget', 'goal_widgets',
    'highlight_widget', 'home', 'next_stop', 'pages', 'personal_cards',
    'presentation_kit', 'records_widgets', 'series_surfaces', 'stats_widgets',
    'sync_widget', 'time_widgets', 'upgrade_notice', 'widgets', 'word_widget',
    'year_ago_widget',
)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--root', type=Path, default=Path(__file__).resolve().parents[2])
    parser.add_argument('--out', type=Path, required=True)
    parser.add_argument('--baseline', type=Path)
    args = parser.parse_args()
    root, out = args.root.resolve(), args.out.resolve()
    reports = root / 'reports'
    if out == reports or reports in out.parents:
        parser.error('--out must be outside the source reports directory')
    out.mkdir(parents=True, exist_ok=True)
    start = time.time()
    with tempfile.TemporaryDirectory(prefix='booksync-retained-captures-') as directory:
        prior = Path(directory) / 'reports'
        if reports.exists():
            shutil.move(str(reports), str(prior))
        try:
            def capture_profile(profile):
                checks = []
                for name in CHECKS:
                    command = [sys.executable, str(root / 'test/simulator' / (name + '.py')), profile]
                    with (out / (profile + '-' + name + '.log')).open('w') as log:
                        try:
                            result = subprocess.run(command, cwd=root, stdout=log, stderr=subprocess.STDOUT,
                                                    timeout=1200)
                            code = result.returncode
                        except subprocess.TimeoutExpired:
                            code = 124
                    failure = None
                    if code:
                        lines = (out / (profile + '-' + name + '.log')).read_text(errors='replace').splitlines()
                        failure = next((line for line in reversed(lines) if line.strip()), 'No diagnostic')
                    checks.append({'profile': profile, 'script': name + '.py', 'exit_code': code, 'failure': failure})
                    print(profile, name, code, flush=True)
                return checks

            # Independent binaries, fixture directories and per-profile reports.
            with ThreadPoolExecutor(max_workers=3) as executor:
                ledger = [check for checks in executor.map(capture_profile, PROFILES) for check in checks]
            (out / 'checks.json').write_text(json.dumps(ledger, indent=2) + '\n')
            files = {}
            for path in reports.rglob('*.pgm'):
                if path.stat().st_mtime < start or path.name.startswith('detail-'):
                    continue
                relative = path.relative_to(reports)
                target = out / 'captures' / relative
                target.parent.mkdir(parents=True, exist_ok=True)
                shutil.copy2(path, target)
                files[str(relative)] = hashlib.sha256(path.read_bytes()).hexdigest()
            programs = {profile: hashlib.sha256((root / '.pio/build' / profile / 'program').read_bytes()).hexdigest()
                        for profile in PROFILES}
            (out / 'manifest.json').write_text(json.dumps({'captures': files, 'programs': programs}, indent=2) + '\n')
            comparison = None
            if args.baseline:
                before = json.loads((args.baseline / 'manifest.json').read_text())['captures']
                baseline_checks = {(row['profile'], row['script']): row for row in
                                   json.loads((args.baseline / 'checks.json').read_text())}
                changed_checks = [row for row in ledger if
                                  (row['exit_code'], row['failure']) !=
                                  (baseline_checks.get((row['profile'], row['script']), {}).get('exit_code'),
                                   baseline_checks.get((row['profile'], row['script']), {}).get('failure'))]
                comparison = {
                    'changed_driver_results': changed_checks,
                    'captures': len(files), 'added': sorted(files.keys() - before.keys()),
                    'removed': sorted(before.keys() - files.keys()),
                    'different': [name for name in sorted(files.keys() & before.keys()) if files[name] != before[name]],
                }
                (out / 'comparison.json').write_text(json.dumps(comparison, indent=2) + '\n')
            shutil.move(str(reports), str(out / 'raw-reports'))
            failed = sum(check['exit_code'] != 0 for check in ledger)
            print('captures', len(files), 'failed', failed, 'comparison', comparison, flush=True)
            if comparison:
                return int(any(comparison[key] for key in ('added', 'removed', 'different', 'changed_driver_results')))
            return int(bool(failed))
        finally:
            if reports.exists():
                shutil.move(str(reports), str(out / 'interrupted-reports'))
            if prior.exists():
                shutil.move(str(prior), str(reports))


if __name__ == '__main__':
    sys.exit(main())
