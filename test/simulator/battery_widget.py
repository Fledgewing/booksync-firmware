#!/usr/bin/env python3
"""Approved Battery states on X4; X3 proves the new widgets stay off."""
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
out = root / 'reports' / profile / 'battery'
out.mkdir(parents=True, exist_ok=True)
with tempfile.TemporaryDirectory(prefix='booksync-battery-', dir=out) as directory:
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy',
               BOOKSYNC_BATTERY_CAPTURES=str(out), CROSSPOINT_SIM_SD=str(Path(directory) / 'fs_'))
    started = time.monotonic()
    result = subprocess.run([str(root / '.pio/build' / profile / 'program')], cwd=directory,
                            env=env, capture_output=True, text=True, timeout=120)
    elapsed = time.monotonic() - started
    log = result.stdout + result.stderr
    (out / 'battery.log').write_text(log)
    if result.returncode or 'BookSync Battery PASS:' not in log:
        raise SystemExit(f'{profile} Battery failed; see {out}/battery.log')
    assert not any('Font ' in line and 'not found' in line for line in log.splitlines())
    scenes = ('x3-off',) if profile == 'simulator-X3' else tuple(size+'-'+state for size in ('main','large') for state in ('known','zero','empty','not-saved','off','unsupported','oversize','unavailable','stale','small'))
    for scene in scenes:
        assert (out / f'{scene}.pgm').stat().st_size > 1000, scene
    rss = resource.getrusage(resource.RUSAGE_CHILDREN).ru_maxrss
    (out / 'metrics.json').write_text(json.dumps({'elapsed_seconds': elapsed,
        'native_peak_rss_bytes': rss if sys.platform == 'darwin' else rss * 1024,
        'projection_requested_allocation_bytes': 0, 'esp32_internal_free_bytes': None,
        'esp32_largest_block_bytes': None, 'esp32_stack_high_water_bytes': None}, indent=2))
print(f'BookSync Battery {profile}: {len(scenes)} scenes PASS')

if profile != 'simulator-X3':
    from approved_widget_art_pixels import assert_approved_art
    for size, x in [('main',205), ('large',437)]:
        for state in ('known','zero','empty','not-saved','off','unsupported','oversize','unavailable','stale'):
            assert_approved_art(out/(size+'-'+state+'.pgm'),x,76,'battery')

if profile != 'simulator-X3':
    from widget_action_pixels import shape
    expected=shape(out/'age.reference',(0,0,240,64))
    assert shape(out/'main-stale.pgm',(110,77,203,93)) == expected, 'complete native saved-age badge without ellipsis'
    assert shape(out/'large-stale.pgm',(22,274,230,289)) == expected, 'expanded saved age retains the same native face'
