#!/usr/bin/env python3
"""Real Catalog activity: failed sync reports and its explicit Retry on every profile."""
from pathlib import Path
import json
import os
import subprocess
import sys
import tempfile
root = Path(__file__).resolve().parents[2]
profile, output = sys.argv[1], Path(sys.argv[2]).resolve()
assert profile in ('simulator-X3', 'x4-pro-simulator', 'x4-classic-simulator')
for failure, focus, unknown in ((failure, focus, unknown)
                               for failure in ('unreachable', 'busy')
                               for focus, unknown in (('shelf', False), ('retry', False), ('shelf', True), ('tap', False))
                               if focus != 'tap' or profile == 'x4-pro-simulator'):
    out = output / failure
    if unknown:
        out = out / 'unknown-age'
    elif focus == 'retry':
        out = out / 'retry-focus'
    elif focus == 'tap':
        out = out / 'direct-tap'
    out.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix='sync-failure-') as directory:
        env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy',
                   SDL_RENDER_DRIVER='software', BOOKSYNC_CI_POST_SETUP='1',
                   BOOKSYNC_CATALOG_CAPTURES=str(out), BOOKSYNC_SYNC_FAILURE=failure,
                   BOOKSYNC_KIT_GEOMETRY=str(out / 'kit-geometry.txt'),
                   CROSSPOINT_SIM_SD=str(Path(directory) / 'fs_'))
        if focus == 'retry':
            env['BOOKSYNC_SYNC_RETRY_FOCUS'] = '1'
        if unknown:
            env['BOOKSYNC_UNKNOWN_CATALOG_AGE'] = '1'
        if focus == 'tap':
            env['BOOKSYNC_SYNC_TAP_RETRY'] = '1'
        run = subprocess.run([str(root / '.pio/build' / profile / 'program')],
                             cwd=directory, env=env, capture_output=True, text=True, timeout=90)
        log = run.stdout + run.stderr
        (out / 'runner.log').write_text(log)
        (out / 'process-exit.txt').write_text(str(run.returncode))
        assert run.returncode == 0 and 'BookSync sync failure PASS' in log, f'exit={run.returncode}\n{log[-3000:]}'
        assert (out / 'library.pgm').stat().st_size > 1000
        geometry = json.loads((out / 'library.geometry.json').read_text())
        labels = [t['label'] for t in geometry['texts']]
        expected = "Your server isn't ready yet (busy or starting up)" if failure == 'busy' else "Can't reach your server"
        assert any('Saved catalog' in label and '10,020 books' in label for label in labels), labels
        assert any(('age unknown' if unknown else '6 h ago') in label.lower() for label in labels), labels
        assert not geometry['focuses_exhausted']
        assert len(geometry['focuses']) == 1, geometry['focuses']
        assert any(t['label'] == 'Retry' and t['ink'][3] >= 16 for t in geometry['texts'])
        # Wrapped error lines must preserve every word and stay left of Retry.
        lines = [t for t in geometry['texts'] if t['slot'][1] >= 88 and t['slot'][1] < 142 and t['label'] != 'Retry']
        assert ' '.join(t['label'] for t in lines) == expected, lines
        # Geometry alone must not count a wrapped line that was never painted.
        _, dimensions, _, pixels = (out / 'library.pgm').read_bytes().split(b'\n', 3)
        width, height = map(int, dimensions.split())
        # A focus trace is distinct from an ordinary button's own border.
        # Verify the real panel ink, including both strokes of the kit ring.
        ring = geometry['focuses'][0]
        x, y, w, h = ring['bounds']
        thickness = ring['width']
        assert all(pixels[(y + j) * width + x + w // 2] < 128 and
                   pixels[(y + h // 2) * width + x + j] < 128 for j in range(thickness)), ring
        assert len(geometry['controls']) == 1
        x, y, w, h = geometry['controls'][0]['bounds']
        assert pixels[y * width + x] >= 128 and pixels[y * width + x + w - 1] >= 128
        assert pixels[y * width + x + w // 2] < 128
        assert pixels[(y + 1) * width + x + w // 2] >= 128, 'ordinary Retry must retain its thin border'
        for line in lines:
            x, y, w, h = line['ink']
            assert sum(pixels[j * width + i] < 128 for j in range(max(0, y), min(height, y + h))
                       for i in range(max(0, x), min(width, x + w))) >= 20, line


        (out / 'receipt.json').write_text(json.dumps({'profile': profile, 'issue': failure,
                'explicit_retry': True, 'exit': run.returncode}, indent=2))
print(f'{profile}: transport / busy errors and explicit Retry PASS')
