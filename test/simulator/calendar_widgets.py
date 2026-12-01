#!/usr/bin/env python3
"""Approved F40w compact year/month states; X3 remains uninstalled."""
from pathlib import Path
import os
import subprocess
import sys
import tempfile
root = Path(__file__).resolve().parents[2]
profile = sys.argv[1]
assert profile in ('x4-pro-simulator', 'x4-classic-simulator', 'simulator-X3')
out = root / 'reports' / profile / 'calendar-widgets'
out.mkdir(parents=True, exist_ok=True)
with tempfile.TemporaryDirectory(prefix='booksync-calendar-widgets-') as directory:
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy',
               BOOKSYNC_CALENDAR_WIDGET_CAPTURES=str(out), CROSSPOINT_SIM_SD=str(Path(directory) / 'fs_'))
    result = subprocess.run([str(root / '.pio/build' / profile / 'program')], cwd=directory,
                            env=env, capture_output=True, text=True, timeout=120)
    log = result.stdout + result.stderr
    (out / 'calendar-widgets.log').write_text(log)
    if result.returncode or 'BookSync F40w year/month PASS:' not in log:
        raise SystemExit(f'F40w {profile} failed; see {out}/calendar-widgets.log')
    assert not any('Font ' in line and 'not found' in line for line in log.splitlines())
    for scene in ('known', 'empty', 'not-saved', 'off', 'unsupported', 'stale', 'oversize', 'oversize-secondary', 'error', 'leap-year', 'stale-empty'):
        assert (out / f'{scene}.pgm').stat().st_size > 1000
print(f'BookSync F40w {profile}: ten states PASS')

if profile != "simulator-X3":
    for scene, (left, right, y) in zip(("known", "stale"), [(126, 455, 270), (126, 455, 270)]):
        pixels=(out/(scene+".pgm")).read_bytes().split(b"\n",3)[3]
        assert all(pixels[y*480+x] < 128 for x in range(left,right)), scene+": chart baseline must be a continuous rule"

if profile != 'simulator-X3':
    # Expanded stale age sits below the number, with clear ink rows between them.
    data=(out/'stale.pgm').read_bytes().split(b'\n',3)[3]
    rows=[y for y in range(340,401) if any(data[y*480+x]<128 for x in range(26,210))]
    bands=[]
    for y in rows:
        if not bands or y>bands[-1][-1]+2: bands.append([y])
        else: bands[-1].append(y)
    assert len(bands)==2 and bands[1][0]-bands[0][-1]>=4, ('year summary and saved age need separate ink bands',bands)
    if profile == 'x4-classic-simulator':
        data=(out/'known-expanded-focused.pgm').read_bytes().split(b'\n',3)[3]
        assert all(data[y*480+7]<128 for y in range(335,505)), 'expanded specimen must retain its own outer focus contour'

if profile != 'simulator-X3':
    data=(out/'known.pgm').read_bytes().split(b'\n',3)[3]
    right=max(x for y in range(350,370) for x in range(230,465) if data[y*480+x]<128)
    assert abs(right-456)<=4, ('expanded Year detail must retain the CSS right edge',right)

if profile != 'simulator-X3':
    from widget_action_pixels import shape
    assert shape(out/'known.pgm',(129,273,150,286)) == shape(out/'month-label.reference',(0,0,240,64)), 'month label uses native 8px regular specimen role'

if profile != 'simulator-X3':
    data=(out/'known.pgm').read_bytes().split(b'\n',3)[3]
    top=min(y for y in range(490,523) for x in range(31,75) if data[y*480+x]<128)
    assert abs(top-499)<=4, ('expanded Year legend must match the specimen footer band',top)
