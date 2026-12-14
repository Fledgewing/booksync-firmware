#!/usr/bin/env python3
"""F34 approved starter Home known/empty/independent-errors/not-saved scenes."""
from pathlib import Path
import os
import subprocess
import sys
import tempfile
root = Path(__file__).resolve().parents[2]
profile = sys.argv[1]
assert profile in ('x4-pro-simulator', 'x4-classic-simulator', 'simulator-X3')
out = root / 'reports' / profile / 'widgets'
out.mkdir(parents=True, exist_ok=True)
def capture_scenes(destination, native):
    destination.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix='booksync-widgets-') as directory:
        env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy',
                   BOOKSYNC_WIDGET_CAPTURES=str(destination), CROSSPOINT_SIM_SD=str(Path(directory) / 'fs_'))
        if native: env['BOOKSYNC_WIDGET_NATIVE'] = '1'
        result = subprocess.run([str(root / '.pio/build' / profile / 'program')], cwd=directory,
                                env=env, capture_output=True, text=True, timeout=120)
        log = result.stdout + result.stderr
        (destination / 'widgets.log').write_text(log)
        if result.returncode or 'BookSync F34 PASS:' not in log:
            raise SystemExit(f'F34 {profile} failed; see {destination}/widgets.log')
        assert not any('Font ' in line and 'not found' in line for line in log.splitlines()), 'Home used an unprepared font'
        for scene in ('known', 'empty', 'independent-errors', 'not-saved'):
            assert (destination / f'{scene}.pgm').stat().st_size > 1000
capture_scenes(out, False)
capture_scenes(out / 'native', True)
# The known specimen is captured at Sync now, before the separate shelf
# navigation assertion. Check focus ink and the absence of the old shelf ink.
if profile == 'x4-classic-simulator':
    _, dimensions, _, pixels = (out / 'known.pgm').read_bytes().split(b'\n', 3)
    width, height = map(int, dimensions.split())
    assert (width, height) == (480, 800)
    assert all(pixels[y * width + x] == 0 for y in range(460, 500) for x in (239, 240)), 'Sync now lost focus'
    assert all(pixels[y * width + x] == 255 for y in range(545, 560) for x in (8, 9)), 'Also reading retained focus'
print(f'BookSync F34 {profile}: grid and native scenes PASS')
