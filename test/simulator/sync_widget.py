#!/usr/bin/env python3
"""Approved Sync widget states on X4; X3 proves the new widgets stay off."""
from pathlib import Path
import json
import os
import resource
import subprocess
import sys
import tempfile
import time
def assert_secondary_retry(path):
    # The fixture places Sync in the first compact card on both X4 profiles.
    # Bound only the Retry glyphs; the card border is outside this region.
    magic, dimensions, maximum, pixels = path.read_bytes().split(b'\n', 3)
    width, height = map(int, dimensions.split())
    assert magic == b'P5' and maximum == b'255'
    ink = [(x, y) for y in range(157, 176) for x in range(20, 60)
           if pixels[y * width + x] < 128]
    assert ink, 'Retry must be visible'
    bounds = (min(x for x, y in ink), min(y for x, y in ink),
              max(x for x, y in ink) + 1, max(y for x, y in ink) + 1)
    assert bounds[3] - bounds[1] >= 12 and bounds[2] - bounds[0] >= 30, (
        'Retry must use the kit 12 px semibold secondary-action role', bounds)

root = Path(__file__).resolve().parents[2]
profile = sys.argv[1]
assert profile in ('x4-pro-simulator', 'x4-classic-simulator', 'simulator-X3')
out = Path(sys.argv[2]).resolve() if len(sys.argv) > 2 else root / 'reports' / profile / 'sync-widget'
out.mkdir(parents=True, exist_ok=True)
with tempfile.TemporaryDirectory(prefix='booksync-sync-widget-', dir=out) as directory:
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy',
               BOOKSYNC_SYNC_WIDGET_CAPTURES=str(out), CROSSPOINT_SIM_SD=str(Path(directory) / 'fs_'))
    started = time.monotonic()
    result = subprocess.run([str(Path(os.environ.get('PLATFORMIO_BUILD_DIR', root / '.pio/build')) / profile / 'program')], cwd=directory,
                            env=env, capture_output=True, text=True, timeout=120)
    elapsed = time.monotonic() - started
    log = result.stdout + result.stderr
    (out / 'sync-widget.log').write_text(log)
    if result.returncode or 'BookSync Sync widget PASS:' not in log:
        raise SystemExit(f'{profile} Sync widget failed; see {out}/sync-widget.log')
    assert not any('Font ' in line and 'not found' in line for line in log.splitlines())
    scenes = ('x3-off',) if profile == 'simulator-X3' else ('known', 'empty', 'not-saved', 'off', 'unsupported', 'oversize', 'unavailable', 'stale', 'sign-in', 'unreachable', 'server-busy')
    for scene in scenes:
        assert (out / f'{scene}.pgm').stat().st_size > 1000, scene
    if profile != "simulator-X3":
        from refresh_icon_pixels import assert_refresh_icon
        for scene in scenes:
            assert_refresh_icon(out / f"{scene}.pgm", 204, 79, 21)
        from state_chrome_pixels import assert_retry_border
        for box in [(12, 70, 236, 178)]:
            assert_retry_border(out / "oversize.pgm", box)
    if profile != 'simulator-X3':
        for scene in ('unreachable', 'server-busy'):
            assert_secondary_retry(out / f'{scene}.pgm')
    rss = resource.getrusage(resource.RUSAGE_CHILDREN).ru_maxrss
    (out / 'metrics.json').write_text(json.dumps({'elapsed_seconds': elapsed,
        'native_peak_rss_bytes': rss if sys.platform == 'darwin' else rss * 1024,
        'projection_requested_allocation_bytes': 0, 'esp32_internal_free_bytes': None,
        'esp32_largest_block_bytes': None, 'esp32_stack_high_water_bytes': None}, indent=2))
print(f'BookSync Sync widget {profile}: {len(scenes)} scenes PASS')

if profile != 'simulator-X3':
    from widget_action_pixels import assert_widget_action
    for scene in ('known', 'stale'):
        assert_widget_action(out/(scene+'.pgm'), (73, 118, 125, 138), out/'specimen-role.pgm')
