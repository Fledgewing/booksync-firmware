#!/usr/bin/env python3
"""F40w Continue reading: main-size scenes and independent states."""
from pathlib import Path
import os
import subprocess
import sys
import tempfile
from cover_panel_checks import check_hero_cover
def check_known_pixels(path, classic):
    # Independent approved 456x224 hero coordinates in the X4 480x800 fixture.
    magic, size, maximum, pixels = path.read_bytes().split(b'\n', 3)
    assert magic == b'P5' and size == b'480 800' and maximum == b'255'
    def white(x, y): return pixels[y * 480 + x] > 128
    assert all(white(x, 64) for x in range(16,464)), 'header ink must clear the external focus outline'
    if classic:
        assert sum(not white(x,65) for x in range(30,450)) >= 400, 'Classic hero must have the approved external focus outline'
    # Classic's retained card focus outset starts at y=65. Its header gap is
    # y=62..64; y=65..66 are the outline itself, not overlapping header text.
    gap_start = 62 if classic else 64
    assert all(white(x, y) for y in range(gap_start, gap_start + 3) for x in range(16, 464)), 'header text must clear the tile focus outline'
    if classic:
        assert not white(210, 65), 'Classic tile focus must retain its five-pixel outset'
    assert all(white(x, y) for y in (195, 201) for x in range(156, 404)), 'approved seven-pixel progress bar'
    ink = [x for y in range(227, 257) for x in range(170, 250) if not white(x, y)]
    assert ink and abs((min(ink) + max(ink)) / 2 - 210) <= 2, 'Resume label must be centered'
    percent = [x for y in range(186, 212) for x in range(404, 457) if white(x, y)]
    assert percent and max(percent) >= 453, 'percentage must align to the right'
    assert white(210, 213) == classic, 'Classic Resume action focus outline'

root = Path(__file__).resolve().parents[2]
profile = sys.argv[1]
assert profile in ('x4-pro-simulator', 'x4-classic-simulator', 'simulator-X3')
out = root / 'reports' / profile / 'continue-widget'
out.mkdir(parents=True, exist_ok=True)
with tempfile.TemporaryDirectory(prefix='booksync-widgets-') as directory:
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', BOOKSYNC_APPROVED_COVERS=str(root/'test/fixtures/f40w-covers'), SDL_AUDIODRIVER='dummy',
               BOOKSYNC_CONTINUE_CAPTURES=str(out), CROSSPOINT_SIM_SD=str(Path(directory) / 'fs_'))
    result = subprocess.run([str(root / '.pio/build' / profile / 'program')], cwd=directory,
                            env=env, capture_output=True, text=True, timeout=120)
    log = result.stdout + result.stderr
    (out / 'continue.log').write_text(log)
    if result.returncode or 'BookSync Continue PASS:' not in log:
        raise SystemExit(f'Continue {profile} failed; see {out}/continue.log')
    assert not any('Font ' in line and 'not found' in line for line in log.splitlines()), 'Home used an unprepared font'
    for scene in ('known', 'empty', 'not-saved', 'off', 'unsupported', 'error', 'oversize', 'stale', 'long-title'):
        assert (out / f'{scene}.pgm').stat().st_size > 1000
if profile != 'simulator-X3': check_known_pixels(out/'known.pgm', profile == 'x4-classic-simulator')
print(f'BookSync Continue {profile}: nine scenes PASS')

if profile != 'simulator-X3':
    # A stale saved projection keeps the same cached jacket, rather than T.
    check_hero_cover(out / 'known.pgm')
    def jacket(scene):
        pixels = (out / (scene + '.pgm')).read_bytes().split(b'\n', 3)[3]
        return bytes(pixels[y * 480 + x] for y in range(95, 268) for x in range(27, 140))
    assert jacket('known') == jacket('stale'), 'stale Continue must retain its cached cover'

if profile != 'simulator-X3':
    def shape(path, box, inverse=False):
        _, dimensions, _, pixels = path.read_bytes().split(b'\n', 3)
        width, _ = map(int, dimensions.split())
        x0, y0, x1, y1 = box
        points = {(x, y) for y in range(y0, y1) for x in range(x0, x1)
                  if (pixels[y * width + x] > 128) == inverse}
        assert points
        left, top = min(x for x, y in points), min(y for x, y in points)
        return {(x-left, y-top) for x, y in points}
    expected = shape(out / 'finish.reference', (0, 0, 240, 18))
    for scene in ('known', 'stale'):
        assert shape(out / (scene + '.pgm'), (276, 246, 460, 260), True) == expected, 'complete Finish caption glyphs'

if profile != 'simulator-X3':
    for scene in ('empty','not-saved','off','unsupported','error','oversize'):
        expected=shape(out/(scene+'.state.reference'),(0,0,240,64))
        assert shape(out/(scene+'.pgm'),(24,118,452,137),True)==expected, 'complete reversed 12px state sentence on the black hero'
