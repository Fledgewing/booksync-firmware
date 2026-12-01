#!/usr/bin/env python3
"""F35a real HAL editor intents, restart and approved presentation captures."""
from pathlib import Path
import os
import subprocess
import sys
import tempfile
root = Path(__file__).resolve().parents[2]
profile = sys.argv[1]
if profile not in ('x4-pro-simulator', 'x4-classic-simulator', 'simulator-X3'):
    raise SystemExit('unrecognized simulator profile')
out = root / 'reports' / profile / 'editor'
out.mkdir(parents=True, exist_ok=True)
with tempfile.TemporaryDirectory(prefix='booksync-editor-') as temporary:
    sd = Path(temporary) / 'fs_'
    sd.mkdir()
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy',
               BOOKSYNC_EDITOR_CAPTURES=str(out), CROSSPOINT_SIM_SD=str(sd))
    result = subprocess.run([str(root / '.pio/build' / profile / 'program')],
                            cwd=temporary, env=env, capture_output=True, text=True, timeout=90)
    (out / 'scenario.log').write_text(result.stdout + result.stderr)
    if result.returncode or 'BookSync F35a PASS' not in result.stdout + result.stderr:
        raise SystemExit(f'F35a failed; see reports/{profile}/editor/scenario.log')
    expected = 10 if profile == 'simulator-X3' else 7 if profile == 'x4-pro-simulator' else 7
    assert len([p for p in out.glob('*.pgm') if p.stem not in ('x3-settings-entry', 'x3-settings-menu')]) == expected
print(f'BookSync F35a {profile}: add/remove/reset/restart/stale/keep PASS; {expected} captures')

if profile == 'x4-pro-simulator':
    # Independent physical-pixel gap between the 50px toolbar and placement grid.
    magic, dimensions, maximum, pixels = (out / 'edit-grid.pgm').read_bytes().split(b'\n', 3)
    assert magic == b'P5' and dimensions == b'480 800' and maximum == b'255'
    assert all(pixels[y * 480 + x] == 255 for y in range(105, 111) for x in range(16, 462)), 'Editor header overlaps its first placement'

if profile == 'simulator-X3':
    with tempfile.TemporaryDirectory(prefix='booksync-settings-editor-') as temporary:
        sd = Path(temporary) / 'fs_'
        sd.mkdir()
        env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy',
                   BOOKSYNC_EDITOR_CAPTURES=str(out), BOOKSYNC_EDITOR_SETTINGS='1', CROSSPOINT_SIM_SD=str(sd))
        result = subprocess.run([str(root / '.pio/build' / profile / 'program')],
                                cwd=temporary, env=env, capture_output=True, text=True, timeout=90)
        (out / 'settings-entry.log').write_text(result.stdout + result.stderr + f'\nexit={result.returncode}\n')
        assert result.returncode == 0 and 'BookSync X3 Settings entry/back PASS' in result.stdout + result.stderr
    print('BookSync X3 Settings entry/back PASS')

if profile == 'simulator-X3':
    # Source specimen footer stays at its scaled 517px design height, rather
    # than drifting down when the native display has extra vertical pixels.
    for name in ('x3-reset-keep', 'x3-remove-keep'):
        file = out / (name + '.pgm')
        _, dims, _, pixels = file.read_bytes().split(b'\n', 3)
        width, height = map(int, dims.split())
        ys = [y for y in range(height * 4 // 5, height) if any(pixels[y * width + x] < 128 for x in range(24, width - 24))]
        assert ys and max(ys) < width * 517 // 356 - 18, (name, ys)
