#!/usr/bin/env python3
"""Approved F40w compact goal/forecast states; X3 remains uninstalled."""
from pathlib import Path
import os
import subprocess
import sys
import tempfile
root = Path(__file__).resolve().parents[2]
profile = sys.argv[1]
assert profile in ('x4-pro-simulator', 'x4-classic-simulator', 'simulator-X3')
out = root / 'reports' / profile / 'goal-widgets'
out.mkdir(parents=True, exist_ok=True)
with tempfile.TemporaryDirectory(prefix='booksync-goal-widgets-') as directory:
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy',
               BOOKSYNC_GOAL_WIDGET_CAPTURES=str(out), CROSSPOINT_SIM_SD=str(Path(directory) / 'fs_'))
    result = subprocess.run([str(root / '.pio/build' / profile / 'program')], cwd=directory,
                            env=env, capture_output=True, text=True, timeout=120)
    log = result.stdout + result.stderr
    (out / 'goal-widgets.log').write_text(log)
    if result.returncode or 'BookSync F40w goal/forecast PASS:' not in log:
        raise SystemExit(f'F40w {profile} failed; see {out}/goal-widgets.log')
    assert not any('Font ' in line and 'not found' in line for line in log.splitlines())
    for scene in ('known', 'empty', 'not-saved', 'off', 'unsupported', 'stale', 'oversize', 'oversize-secondary', 'error', 'known-zero', 'stale-empty', 'wrong-book', 'add-list-final'):
        assert (out / f'{scene}.pgm').stat().st_size > 1000
print(f'BookSync F40w {profile}: twelve states PASS')

if profile != 'simulator-X3':
    from widget_action_pixels import assert_widget_action
    for scene in ('known', 'stale'):
        assert_widget_action(out/(scene+'.pgm'), (300, 114, 345, 135), out/'specimen-role.pgm')

if profile != 'simulator-X3':
    for scene in ('known', 'stale'):
        data=(out/(scene+'.pgm')).read_bytes().split(b'\n',3)[3]
        ink=[(x-244,y-70) for y in range(116,136) for x in range(300,350) if data[y*480+x]<128]
        assert ink and abs(min(x for x,y in ink)-61)<=1, 'Forecast unit lost its specimen value slot'

if profile != 'simulator-X3':
    from widget_action_pixels import shape
    expected=shape(out/'age.reference',(0,0,240,64))
    assert shape(out/'stale.pgm',(21,95,123,107))==expected, 'Goal age must clear its long title and value'
    assert shape(out/'stale.pgm',(344,98,458,133))==expected, 'Forecast must retain the complete saved age'

if profile != 'simulator-X3':
    data=(out/'stale.pgm').read_bytes().split(b'\n',3)[3]
    for y in (94,106):
        assert all(data[y*480+x]>128 for x in range(21,123)), 'Goal age needs clear ink gaps to heading and value'

# Pinned main-specimen ink tops are49px (Goal) and47px (Forecast), with
# their card at13px. Native cards start at70px. Check the actual enlarged
# value ink, not the nominal font request, and retain stale age clearances.
if profile != 'simulator-X3':
    for scene in ('known', 'stale'):
        data = (out / (scene + '.pgm')).read_bytes().split(b'\n', 3)[3]
        for name, box, mockup_top in (
            ('Goal', (22, 107, 56, 137), 49),
            ('Forecast', (254, 100, 300, 137), 47),
        ):
            rows = [y for y in range(box[1], box[3])
                    if any(data[y * 480 + x] < 128 for x in range(box[0], box[2]))]
            assert rows and max(rows) - min(rows) + 1 >= 21, name + ' lost the31px bold value role'
            expected_top = 70 + mockup_top - 13
            assert abs(min(rows) - expected_top) <= 2, (name + ' value baseline differs from the specimen', min(rows), expected_top)
