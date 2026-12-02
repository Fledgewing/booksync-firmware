#!/usr/bin/env python3
"""Approved Highlight states on X4; X3 proves the new widgets stay off."""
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
out = root / 'reports' / profile / 'highlight-widget'
out.mkdir(parents=True, exist_ok=True)
with tempfile.TemporaryDirectory(prefix='booksync-highlight-widget-', dir=out) as directory:
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy',
               BOOKSYNC_HIGHLIGHT_WIDGET_CAPTURES=str(out), CROSSPOINT_SIM_SD=str(Path(directory) / 'fs_'))
    started = time.monotonic()
    result = subprocess.run([str(root / '.pio/build' / profile / 'program')], cwd=directory,
                            env=env, capture_output=True, text=True, timeout=120)
    elapsed = time.monotonic() - started
    log = result.stdout + result.stderr
    (out / 'highlight-widget.log').write_text(log)
    if result.returncode or 'BookSync Highlight PASS:' not in log:
        raise SystemExit(f'{profile} Highlight failed; see {out}/highlight-widget.log')
    assert not any('Font ' in line and 'not found' in line for line in log.splitlines())
    scenes = ('x3-off',) if profile == 'simulator-X3' else ('known', 'empty', 'not-saved', 'off', 'unsupported', 'oversize', 'unavailable', 'stale', 'small')
    for scene in scenes:
        assert (out / f'{scene}.pgm').stat().st_size > 1000, scene
    if profile != "simulator-X3":
        from state_chrome_pixels import assert_retry_border
        for box in [(12, 70, 468, 178)]:
            assert_retry_border(out / "oversize.pgm", box)
    rss = resource.getrusage(resource.RUSAGE_CHILDREN).ru_maxrss
    (out / 'metrics.json').write_text(json.dumps({'elapsed_seconds': elapsed,
        'native_peak_rss_bytes': rss if sys.platform == 'darwin' else rss * 1024,
        'projection_requested_allocation_bytes': 0, 'esp32_internal_free_bytes': None,
        'esp32_largest_block_bytes': None, 'esp32_stack_high_water_bytes': None}, indent=2))
print(f'BookSync Highlight {profile}: {len(scenes)} scenes PASS')

if profile != 'simulator-X3':
    from widget_action_pixels import assert_widget_prefix
    for scene in ('known', 'stale'):
        assert_widget_prefix(out/(scene+'.pgm'), (22,99,150,120), out/'quote.reference')

if profile != 'simulator-X3':
    from approved_widget_art_pixels import assert_approved_art
    for scene in ('known', 'stale', 'empty', 'off', 'unsupported', 'oversize'):
        assert_approved_art(out/(scene+'.pgm'), 437, 76, 'quote')

if profile != 'simulator-X3':
    from widget_action_pixels import assert_widget_subtitle
    for scene in ('empty', 'not-saved', 'off', 'unsupported', 'oversize', 'unavailable'):
        assert_widget_subtitle(out/(scene+'.pgm'), (22,99,458,120), out/(scene+'.state.reference'))
