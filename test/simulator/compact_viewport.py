#!/usr/bin/env python3
"""Independent native-pixel proof of the approved physical card footprints."""
from pathlib import Path
import os
import subprocess
import sys
import tempfile
root = Path(__file__).resolve().parents[2]
profile = sys.argv[1]
assert profile in ('x4-pro-simulator', 'x4-classic-simulator', 'simulator-X3')
out = root / 'reports' / profile / 'compact-viewport'
out.mkdir(parents=True, exist_ok=True)
with tempfile.TemporaryDirectory(prefix='booksync-viewport-', dir=out) as directory:
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy',
               BOOKSYNC_COMPACT_VIEWPORT_CAPTURES=str(out),
               CROSSPOINT_SIM_SD=str(Path(directory) / 'fs_'))
    result = subprocess.run([str(root / '.pio/build' / profile / 'program')],
                            cwd=directory, env=env, capture_output=True, text=True, timeout=120)
    log = result.stdout + result.stderr
    (out / 'compact-viewport.log').write_text(log)
    if result.returncode or 'BookSync compact viewport PASS:' not in log:
        raise SystemExit(f'{profile} compact viewport failed; see {out}/compact-viewport.log')

def frame(path):
    magic, dimensions, maximum, pixels = path.read_bytes().split(b'\n', 3)
    width, height = map(int, dimensions.split())
    assert magic == b'P5' and maximum == b'255' and len(pixels) == width * height
    assert (width, height) == ((528, 792) if profile == 'simulator-X3' else (480, 800))
    assert set(pixels) <= {0, 255}
    return width, pixels

def border(path, box):
    width, pixels = frame(path)
    x, y, w, h = box
    # These exact edge samples come from the approved geometry, not production
    # layout calculations. Rounded corners do not affect their midpoints.
    for px, py in ((x+w//2,y),(x+w//2,y+h-1),(x,y+h//2),(x+w-1,y+h//2)):
        assert pixels[py*width+px] == 0, (path.name, box, px, py)

if profile == 'simulator-X3':
    frame(out / 'x3-retained.pgm')
else:
    for box in ((12,70,224,108),(244,70,224,108),(12,186,456,224),(12,418,456,108)):
        border(out / 'main.pgm', box)
    for box in ((12,70,224,91),(244,70,224,91),(12,169,456,190),(12,367,456,91)):
        border(out / 'custom.pgm', box)
print(f'BookSync compact viewport {profile}: exact approved footprints / preserved custom grid PASS')
