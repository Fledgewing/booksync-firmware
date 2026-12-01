#!/usr/bin/env python3
"""Independent approved Gathering dust states and existing action seams."""
from pathlib import Path
import json
import os
import resource
import subprocess
import sys
import tempfile
import time

root = Path(__file__).resolve().parents[2]
profile = sys.argv[1]
assert profile in ('x4-pro-simulator', 'x4-classic-simulator', 'simulator-X3')
out = root / 'reports' / profile / 'dust-widget'
out.mkdir(parents=True, exist_ok=True)
states = ('known', 'empty', 'not-saved', 'off', 'unsupported', 'oversize',
          'unavailable', 'stale', 'small', 'zero-age', 'age-unknown',
          'long-title', 'no-cover', 'cover-pending', 'open', 'next',
          'clock-unknown', 'cover-open')
scenes = ('x3-off',) if profile == 'simulator-X3' else states
started = time.monotonic()
logs = []
for index, scene in enumerate(scenes):
    # Every state gets its own process and filesystem. A prior Home cannot
    # consume a later fixture's cover completion before its counters start.
    with tempfile.TemporaryDirectory(prefix=f'booksync-dust-{scene}-', dir=out) as directory:
        env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy',
                   BOOKSYNC_DUST_CAPTURES=str(out), BOOKSYNC_DUST_SCENE_INDEX=str(index),
                   CROSSPOINT_SIM_SD=str(Path(directory) / 'fs_'))
        result = subprocess.run([str(root / '.pio/build' / profile / 'program')],
                                cwd=directory, env=env, capture_output=True, text=True, timeout=120)
        log = result.stdout + result.stderr
        logs.append(f'Scene {scene}\n{log}')
        (out / f'{scene}.log').write_text(log)
        (out / 'dust-widget.log').write_text('\n'.join(logs))
        if result.returncode or 'BookSync Gathering dust PASS:' not in log:
            raise SystemExit(f'{profile} {scene} failed; see {out}/{scene}.log')
        assert not any('Font ' in line and 'not found' in line for line in log.splitlines())
        assert (out / f'{scene}.pgm').stat().st_size > 1000, scene
rss = resource.getrusage(resource.RUSAGE_CHILDREN).ru_maxrss
(out / 'metrics.json').write_text(json.dumps({
    'elapsed_seconds': time.monotonic() - started,
    'native_peak_rss_bytes': rss if sys.platform == 'darwin' else rss * 1024,
    'projection_requested_allocation_bytes': 0,
    'esp32_internal_free_bytes': None, 'esp32_largest_block_bytes': None,
    'esp32_stack_high_water_bytes': None}, indent=2))
print(f'BookSync Gathering dust {profile}: {len(scenes)} independent scenes PASS')

if profile != 'simulator-X3':
    for scene in ('known','stale'):
        pixels=(out/(scene+'.pgm')).read_bytes().split(b'\n',3)[3]
        ink=[(x,y) for y in range(128,140) for x in range(430,450) if pixels[y*480+x]<128]
        assert ink, 'Next refresh arrow missing'
        assert max(x for x,y in ink)-min(x for x,y in ink)>=8, 'Next must retain the mockup refresh arrow, not a chevron'
        assert max(y for x,y in ink)-min(y for x,y in ink)>=8, 'Next refresh arrow must remain complete'

if profile != 'simulator-X3':
    from widget_action_pixels import assert_widget_action
    for scene in ('known', 'stale'):
        assert_widget_action(out/(scene+'.pgm'), (333,125,374,145), out/'open.reference')

if profile != 'simulator-X3':
    from widget_action_pixels import assert_widget_action
    for scene in ('known','stale'):
        assert_widget_action(out/(scene+'.pgm'),(70,100,285,120),out/'book-title.reference')

if profile == 'x4-classic-simulator':
    for scene in ('known', 'stale'):
        data=(out/(scene+'.pgm')).read_bytes().split(b'\n',3)[3]
        for x in (322,390):
            assert all(data[y*480+x]<128 for y in range(133,136)), (scene,'both Dust actions need the shared outer contour')

if profile != 'simulator-X3':
    from widget_action_pixels import shape
    assert shape(out/'stale.pgm',(70,159,250,170)) == shape(out/'age.reference',(0,0,240,64)), 'complete native age in its separate footer band'
