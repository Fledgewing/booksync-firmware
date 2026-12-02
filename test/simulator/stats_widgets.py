#!/usr/bin/env python3
"""Approved F40w compact week/streak states; X3 remains uninstalled."""
from pathlib import Path
import os
import subprocess
import sys
import tempfile
root = Path(__file__).resolve().parents[2]
profile = sys.argv[1]
assert profile in ('x4-pro-simulator', 'x4-classic-simulator', 'simulator-X3')
out = root / 'reports' / profile / 'stats-widgets'
out.mkdir(parents=True, exist_ok=True)
with tempfile.TemporaryDirectory(prefix='booksync-stats-widgets-') as directory:
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy',
               BOOKSYNC_STATS_WIDGET_CAPTURES=str(out), CROSSPOINT_SIM_SD=str(Path(directory) / 'fs_'))
    result = subprocess.run([str(root / '.pio/build' / profile / 'program')], cwd=directory,
                            env=env, capture_output=True, text=True, timeout=240)
    log = result.stdout + result.stderr
    (out / 'stats-widgets.log').write_text(log)
    if result.returncode or 'BookSync F40w week/streak PASS:' not in log:
        raise SystemExit(f'F40w {profile} failed; see {out}/stats-widgets.log')
    assert not any('Font ' in line and 'not found' in line for line in log.splitlines())
    for scene in ('known', 'empty', 'not-saved', 'off', 'unsupported', 'stale', 'oversize', 'oversize-secondary', 'error', 'known-zero', 'stale-empty', 'best-unknown', 'partial'):
        assert (out / f'{scene}.pgm').stat().st_size > 1000
    if profile != 'simulator-X3':
        # Best is a separate saved value, retained when a stale-age line is added.
        # Compare only its text row, excluding focus borders and the new age row.
        def best_row(name, top):
            header, dimensions, maximum, pixels = (out / f'{name}.pgm').read_bytes().split(b'\n', 3)
            assert header == b'P5' and dimensions == b'480 800' and maximum == b'255'
            return b''.join(pixels[y*480+255:y*480+438] for y in range(top, top + 13))
        for suffix, width, height in (('', 224, 108), ('-wide', 456, 108),
                                      ('-tall', 224, 224), ('-expanded', 456, 224)):
            for scene in ('known', 'empty', 'not-saved', 'off', 'unsupported', 'stale',
                          'oversize', 'oversize-secondary', 'error', 'known-zero', 'stale-empty', 'best-unknown', 'partial'):
                assert (out / f'{scene}{suffix}.pgm').stat().st_size > 1000
                if scene not in ('oversize', 'error'):
                    readonly = (out / f'{scene}{suffix}.pgm').read_bytes().split(b'\n', 3)[3]
                    assert readonly[72 * 480 + 40] == 255, 'approved read-only card must not gain an inset selection outline'

            bottom = 70 + height * 85 // 108 - 1
            last = 12 + 12 + 6 * (width - 20) // 7 + (width - 20) // 7 - 4
            def chart(scene):
                pixels = (out / f'{scene}{suffix}.pgm').read_bytes().split(b'\n', 3)[3]
                assert all(pixels[bottom * 480 + x] == 0 for x in range(24, last)), 'rolling chart baseline must span all seven slots'
                label_top = 70 + height * 88 // 108
                assert any(pixels[y * 480 + x] == 0 for y in range(label_top, label_top + 10)
                           for x in range(24, last)), 'expanded chart lost the weekday labels below its baseline'
                return bytes(pixels[y * 480 + x] for y in range(70 + height * 52 // 108, bottom + 1)
                             for x in range(24, last))
            assert chart('known') == chart('stale'), 'stale must retain all seven bar geometries at every size'
            partial = (out / f'partial{suffix}.pgm').read_bytes().split(b'\n', 3)[3]
            for slot in (0, 1):
                left = 24 + slot * (width - 20) // 7
                right = left + (width - 20) // 7 - 4
                assert sum(partial[y * 480 + x] == 0 for y in range(bottom - 13, bottom - 5)
                           for x in range(left, right)) >= 3, 'unknown day must retain its question mark, not look like a saved zero'

        known_best, stale_best = best_row('known', 159), best_row('stale', 159)
        assert b'\0' in known_best and known_best == stale_best, 'Stale lost the saved best-streak row'
print(f'BookSync F40w {profile}: twelve states at four chart spans PASS')

if profile != 'simulator-X3':
    from widget_action_pixels import assert_widget_action
    for scene in ('known', 'stale'):
        assert_widget_action(out/(scene+'.pgm'), (274, 110, 340, 138), out/'specimen-role.pgm')

if profile != 'simulator-X3':
    from widget_action_pixels import assert_widget_subtitle
    for scene in ('empty','off','unsupported','oversize'):
        assert_widget_subtitle(out/(scene+'.pgm'), (22,100,226,119), out/(scene+'.reference'))

if profile != 'simulator-X3':
    from widget_action_pixels import shape
    assert shape(out/'known.pgm',(24,158,49,172)) == shape(out/'weekday.reference',(0,0,240,64)), 'weekday uses native 8px regular specimen role'
