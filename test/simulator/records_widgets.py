#!/usr/bin/env python3
"""Approved F40w compact hours/records states; X3 remains uninstalled."""
from pathlib import Path
import os
import subprocess
import sys
import tempfile
root = Path(__file__).resolve().parents[2]
profile = sys.argv[1]
assert profile in ('x4-pro-simulator', 'x4-classic-simulator', 'simulator-X3')
out = root / 'reports' / profile / 'records-widgets'
out.mkdir(parents=True, exist_ok=True)
with tempfile.TemporaryDirectory(prefix='booksync-records-widgets-') as directory:
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy',
               BOOKSYNC_RECORDS_WIDGET_CAPTURES=str(out), CROSSPOINT_SIM_SD=str(Path(directory) / 'fs_'))
    result = subprocess.run([str(root / '.pio/build' / profile / 'program')], cwd=directory,
                            env=env, capture_output=True, text=True, timeout=120)
    log = result.stdout + result.stderr
    (out / 'records-widgets.log').write_text(log)
    if result.returncode or 'BookSync F40w hours/records PASS:' not in log:
        raise SystemExit(f'F40w {profile} failed (exit {result.returncode}); see {out}/records-widgets.log')
    assert not any('Font ' in line and 'not found' in line for line in log.splitlines())
    for scene in ('known', 'empty', 'not-saved', 'off', 'unsupported', 'stale', 'oversize', 'oversize-secondary', 'error', 'known-zero', 'stale-empty', 'account-only', 'add-list-final'):
        assert (out / f'{scene}.pgm').stat().st_size > 1000
if profile != 'simulator-X3':
    # The approved compact card is 456 px wide at x=12, y=186. Check
    # both its border anchors and the centres of its eight-pixel gutters.
    for scene in ('known', 'stale'):
        header, dimensions, maximum, pixels = (out / f'{scene}.pgm').read_bytes().split(b'\n', 3)
        assert header == b'P5' and dimensions == b'480 800' and maximum == b'255'
        assert all(pixels[y*480+x] == 0 for x,y in ((24,186),(24,293),(12,210),(467,210))), 'Reading record tile left the approved viewport'
        for left in (106, 195, 284, 373):
            assert all(pixels[y*480+x] == 255 for y in range(240, 254)
                       for x in range(left, left+4)), 'Reading record labels invade a column gutter'
print(f'BookSync F40w {profile}: twelve states PASS')

if profile == 'x4-pro-simulator':
    # The approved hour summary has a clear gutter between peak time and share.
    magic, dimensions, maximum, pixels = (out / 'known.pgm').read_bytes().split(b'\n', 3)
    assert magic == b'P5' and dimensions == b'480 800' and maximum == b'255'
    assert all(pixels[y * 480 + x] == 255 for y in range(104, 123) for x in range(105, 122)), 'Peak time and evening share overlap'

if profile != "simulator-X3":
    for scene, (left, right, y) in zip(("known", "stale"), [(22, 225, 161), (22, 225, 161)]):
        pixels=(out/(scene+".pgm")).read_bytes().split(b"\n",3)[3]
        assert all(pixels[y*480+x] < 128 for x in range(left,right)), scene+": chart baseline must be a continuous rule"

if profile != 'simulator-X3':
    ready = (out / 'known.pgm').read_bytes().split(b'\n', 3)[3]
    stale = (out / 'stale.pgm').read_bytes().split(b'\n', 3)[3]
    assert all(ready[y*480+x] == stale[y*480+x] for y in range(125,162) for x in range(22,225)), 'Saved age changed the histogram geometry'
    for pixels in (ready, stale):
        assert any(all(pixels[y*480+x] < 128 for x in range(22,458)) for y in range(268,273)), 'Records separator is displaced from the approved footer boundary'
