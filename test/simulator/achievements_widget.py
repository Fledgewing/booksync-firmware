#!/usr/bin/env python3
"""Approved Achievements states on X4; X3 proves the new widgets stay off."""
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
out = root / 'reports' / profile / 'achievements-widget'
out.mkdir(parents=True, exist_ok=True)
with tempfile.TemporaryDirectory(prefix='booksync-achievements-widget-', dir=out) as directory:
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy',
               BOOKSYNC_ACHIEVEMENTS_CAPTURES=str(out), CROSSPOINT_SIM_SD=str(Path(directory) / 'fs_'))
    started = time.monotonic()
    result = subprocess.run([str(root / '.pio/build' / profile / 'program')], cwd=directory,
                            env=env, capture_output=True, text=True, timeout=120)
    elapsed = time.monotonic() - started
    log = result.stdout + result.stderr
    (out / 'achievements-widget.log').write_text(log)
    if result.returncode or 'BookSync Achievements PASS:' not in log:
        raise SystemExit(f'{profile} Achievements failed; see {out}/achievements-widget.log')
    assert not any('Font ' in line and 'not found' in line for line in log.splitlines())
    scenes = ('x3-off',) if profile == 'simulator-X3' else ('known','empty','not-saved','off','unsupported','oversize','unavailable','stale','small','zero','missing-details','long-names','clock-unknown','progress-unknown')
    for scene in scenes:
        assert (out / f'{scene}.pgm').stat().st_size > 1000, scene
    if profile != 'simulator-X3':
        # Pinned specimen ink origins relative to the card. Check both ready
        # and stale: adding age must not displace captions or the meter.
        for scene in ('known', 'stale'):
            data = (out / (scene + '.pgm')).read_bytes().split(b'\n', 3)[3]
            for left, right, expected in ((94, 245, 41), (260, 414, 43)):
                rows = [y for y in range(32, 53)
                        if any(data[(70 + y) * 480 + 12 + x] < 128 for x in range(left, right))]
                assert rows and abs(min(rows) - expected) <= 1, (scene, 'caption ink', rows, expected)
            assert all(data[150 * 480 + x] < 128 for x in range(280, 456)), 'approved meter rule must stay at card y80'
    rss = resource.getrusage(resource.RUSAGE_CHILDREN).ru_maxrss
    (out / 'metrics.json').write_text(json.dumps({'elapsed_seconds': elapsed,
        'native_peak_rss_bytes': rss if sys.platform == 'darwin' else rss * 1024,
        'projection_requested_allocation_bytes': 0, 'esp32_internal_free_bytes': None,
        'esp32_largest_block_bytes': None, 'esp32_stack_high_water_bytes': None}, indent=2))
print(f'BookSync Achievements {profile}: {len(scenes)} scenes PASS')

if profile != 'simulator-X3':
    from widget_action_pixels import assert_widget_action
    for scene in ('known', 'stale'):
        assert_widget_action(out/(scene+'.pgm'), (43, 115, 100, 140), out/'total.reference')
