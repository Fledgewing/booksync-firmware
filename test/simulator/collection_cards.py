#!/usr/bin/env python3
"""Approved Library/Lists main and optional sizes, all states, real destinations."""
from pathlib import Path
import os, subprocess, sys, tempfile
def read_panel(path):
    magic, size, maximum, pixels = path.read_bytes().split(b'\n', 3)
    assert magic == b'P5' and maximum == b'255'
    width, height = map(int, size.split())
    assert len(pixels) == width * height
    return width, height, pixels

def ink_shape(panel, box):
    width, height, pixels = panel
    left, top, right, bottom = box
    ink = {(x, y) for y in range(top, bottom) for x in range(left, right) if pixels[y * width + x] < 128}
    assert ink, 'caption must contain ink'
    x0, y0 = min(x for x, y in ink), min(y for x, y in ink)
    return {(x - x0, y - y0) for x, y in ink}

def check_caption(directory, profile):
    sample = 'books-caption.reference' if profile == 'simulator-X3' else 'books-caption-native.reference'
    reference = read_panel(directory / sample)
    expected = ink_shape(reference, (0, 0, 64, 17))
    if profile == 'simulator-X3':
        # New Lists tiles remain excluded; the scenario asserts no new-widget reads.
        assert (directory / 'new-widgets-off.pgm').is_file()
        return
    reference = read_panel(directory / 'books.reference')
    expected = ink_shape(reference, (0, 0, 240, 64))
    for state in ('known', 'stale'):
        panel = read_panel(directory / ('lists-main-' + state + '.pgm'))
        actual = ink_shape(panel, (166, 151, 228, 168))
        assert actual == expected, profile + '/' + state + ': books caption must match the complete unclipped glyphs'

root=Path(__file__).resolve().parents[2]
profile=sys.argv[1]
assert profile in ('x4-pro-simulator','x4-classic-simulator','simulator-X3')
out=root/'reports'/profile/'collection-cards';out.mkdir(parents=True,exist_ok=True)
for prior in out.glob('*.pgm'):
    prior.unlink()
with tempfile.TemporaryDirectory(prefix='booksync-collection-cards-') as directory:
    env=dict(os.environ,SDL_VIDEODRIVER='dummy',SDL_AUDIODRIVER='dummy',BOOKSYNC_COLLECTION_CARDS_CAPTURES=str(out),CROSSPOINT_SIM_SD=str(Path(directory)/'fs_'))
    result=subprocess.run([str(root/'.pio/build'/profile/'program')],cwd=directory,env=env,capture_output=True,text=True,timeout=900)
    log=result.stdout+result.stderr;(out/'cards.log').write_text(log)
    assert not result.returncode and 'BookSync collection cards PASS:' in log, f'Collection cards {profile} failed: {out}/cards.log'
    assert not any('Font ' in line and 'not found' in line for line in log.splitlines())
    assert len(list(out.glob('*.pgm')))==(1 if profile=='simulator-X3' else 73)
check_caption(out, profile)
print(f'BookSync collection cards {profile}: both sizes, independent states and destinations PASS')

if profile != 'simulator-X3':
    for state in ('known', 'stale'):
        for size, box in [('main', (178, 166, 226, 174)), ('optional', (410, 198, 460, 207))]:
            path = out / ('library-' + size + '-' + state + '.pgm')
            width, height, pixels = read_panel(path)
            left, top, right, bottom = box
            assert all(pixels[y*width+x] == 255 for y in range(top,bottom) for x in range(left,right)), (size, state, 'Storage free caption wrapped below its approved line')

if profile != 'simulator-X3':
    from widget_action_pixels import assert_widget_action
    for state in ('known', 'stale'):
        assert_widget_action(out/('library-optional-'+state+'.pgm'), (40,246,150,266), out/'authors.reference')

if profile != 'simulator-X3':
    from widget_action_pixels import assert_widget_action
    for state in ('known', 'stale'):
        assert_widget_action(out/('lists-main-'+state+'.pgm'), (171,126,226,150), out/'count.reference')

if profile != 'simulator-X3':
    from widget_action_pixels import assert_widget_action
    for scene in ('known','stale'):
        assert_widget_action(out/('lists-optional-'+scene+'.pgm'),(406,128,462,152),out/'expanded-count.reference')
