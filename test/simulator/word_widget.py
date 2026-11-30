#!/usr/bin/env python3
"""Approved Word states on X4; X3 proves the new widgets stay off."""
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
out = root / 'reports' / profile / 'word'
out.mkdir(parents=True, exist_ok=True)
with tempfile.TemporaryDirectory(prefix='booksync-word-', dir=out) as directory:
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy',
               BOOKSYNC_WORD_CAPTURES=str(out), CROSSPOINT_SIM_SD=str(Path(directory) / 'fs_'))
    started = time.monotonic()
    result = subprocess.run([str(root / '.pio/build' / profile / 'program')], cwd=directory,
                            env=env, capture_output=True, text=True, timeout=120)
    elapsed = time.monotonic() - started
    log = result.stdout + result.stderr
    (out / 'word.log').write_text(log)
    if result.returncode or 'BookSync Word PASS:' not in log:
        raise SystemExit(f'{profile} Word failed; see {out}/word.log')
    if profile != 'simulator-X3': assert 'native-lookup-back=1 history-recording=0' in log
    assert not any('Font ' in line and 'not found' in line for line in log.splitlines())
    scenes = ('x3-off',) if profile == 'simulator-X3' else ('known', 'long-word', 'empty', 'not-saved', 'off', 'unsupported', 'oversize', 'unavailable', 'stale', 'small')
    for scene in scenes:
        assert (out / f'{scene}.pgm').stat().st_size > 1000, scene
    rss = resource.getrusage(resource.RUSAGE_CHILDREN).ru_maxrss
    (out / 'metrics.json').write_text(json.dumps({'elapsed_seconds': elapsed,
        'native_peak_rss_bytes': rss if sys.platform == 'darwin' else rss * 1024,
        'projection_requested_allocation_bytes': 0, 'esp32_internal_free_bytes': None,
        'esp32_largest_block_bytes': None, 'esp32_stack_high_water_bytes': None}, indent=2))
print(f'BookSync Word {profile}: {len(scenes)} scenes PASS')

if profile == 'x4-pro-simulator':
    # A published Word value must reach its actual renderer, not the Browse fallback.
    def black_pixels(scene, box):
        _, dimensions, _, pixels = (out / f'{scene}.pgm').read_bytes().split(b'\n', 3)
        assert dimensions == b'480 800'
        x0, y0, x1, y1 = box
        return sum(pixels[y * 480 + x] == 0 for y in range(y0, y1) for x in range(x0, x1))
    assert black_pixels('known', (22, 100, 220, 128)) > 120, 'Word body was not painted'
    assert black_pixels('known', (215, 78, 233, 95)) > 15, 'Word icon was not painted'

if profile != 'simulator-X3':
    def caption_shape(path, box):
        _, dimensions, _, pixels = path.read_bytes().split(b'\n', 3)
        width, _ = map(int, dimensions.split())
        x0, y0, x1, y1 = box
        points = {(x, y) for y in range(y0, y1) for x in range(x0, x1) if pixels[y * width + x] < 128}
        assert points
        left, top = min(x for x, y in points), min(y for x, y in points)
        return {(x-left, y-top) for x, y in points}
    expected = caption_shape(out / 'definition.reference', (0, 0, 240, 18))
    for scene in ('known', 'stale'):
        assert caption_shape(out / (scene + '.pgm'), (22, 129, 226, 144)) == expected, 'definition must be complete and unclipped'

if profile != 'simulator-X3':
    title = caption_shape(out / 'title.reference', (0, 0, 240, 64))
    for scene in ('known','long-word','empty','not-saved','off','unsupported','oversize','unavailable','stale'):
        assert caption_shape(out / (scene + '.pgm'), (22, 76, 204, 94)) == title, scene + ': complete title descenders'
    for reference, box in [('empty-first.reference',(22,101,226,117)),('empty-second.reference',(22,118,226,135))]:
        assert caption_shape(out / 'empty.pgm', box) == caption_shape(out / reference,(0,0,240,64)), 'complete empty-state letters'
