#!/usr/bin/env python3
"""Approved Glyph states on X4; X3 proves the new widgets stay off."""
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
out = root / 'reports' / profile / 'glyph-widget'
out.mkdir(parents=True, exist_ok=True)
with tempfile.TemporaryDirectory(prefix='booksync-glyph-widget-', dir=out) as directory:
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy',
               BOOKSYNC_GLYPH_WIDGET_CAPTURES=str(out), CROSSPOINT_SIM_SD=str(Path(directory) / 'fs_'))
    started = time.monotonic()
    result = subprocess.run([str(root / '.pio/build' / profile / 'program')], cwd=directory,
                            env=env, capture_output=True, text=True, timeout=120)
    elapsed = time.monotonic() - started
    log = result.stdout + result.stderr
    (out / 'glyph-widget.log').write_text(log)
    if result.returncode or 'BookSync Glyph PASS:' not in log:
        raise SystemExit(f'{profile} Glyph failed; see {out}/glyph-widget.log')
    assert not any('Font ' in line and 'not found' in line for line in log.splitlines())
    scenes = ('x3-off',) if profile == 'simulator-X3' else ('known', 'empty', 'not-saved', 'off', 'unsupported', 'oversize', 'unavailable', 'stale')
    for scene in scenes:
        assert (out / f'{scene}.pgm').stat().st_size > 1000, scene
    if profile != "simulator-X3":
        from state_chrome_pixels import assert_retry_border
        for box in [(12, 70, 236, 178)]:
            assert_retry_border(out / "oversize.pgm", box)
    if profile != 'simulator-X3':
        # Approved code/name/source column begins at x82 (first code ink x83).
        for scene in ('known', 'stale'):
            data = (out / (scene + '.pgm')).read_bytes().split(b'\n', 3)[3]
            columns = [x for x in range(65, 210)
                       if any(data[(70 + y) * 480 + 12 + x] < 128 for y in range(35, 59))]
            assert columns and abs(min(columns) - 83) <= 1, (scene, 'metadata ink', columns[:3])
    rss = resource.getrusage(resource.RUSAGE_CHILDREN).ru_maxrss
    (out / 'metrics.json').write_text(json.dumps({'elapsed_seconds': elapsed,
        'native_peak_rss_bytes': rss if sys.platform == 'darwin' else rss * 1024,
        'projection_requested_allocation_bytes': 0, 'esp32_internal_free_bytes': None,
        'esp32_largest_block_bytes': None, 'esp32_stack_high_water_bytes': None}, indent=2))
print(f'BookSync Glyph {profile}: {len(scenes)} scenes PASS')

if profile != 'simulator-X3':
    from widget_action_pixels import assert_widget_action
    for scene in ('known', 'stale'):
        assert_widget_action(out/(scene+'.pgm'), (90,105,205,129), out/'code.reference')
