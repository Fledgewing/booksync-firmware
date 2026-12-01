#!/usr/bin/env python3
"""F40w: render all three approved composed page examples through real Home."""
from pathlib import Path
import os
import subprocess
import sys
import tempfile
from cover_panel_checks import check_hero_cover
root = Path(__file__).resolve().parents[2]
profile = sys.argv[1]
assert profile in ('x4-pro-simulator', 'x4-classic-simulator')
out = root / 'reports' / profile / 'home-parity'
out.mkdir(parents=True, exist_ok=True)
with tempfile.TemporaryDirectory(prefix='booksync-home-parity-') as temporary:
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy',
               BOOKSYNC_HOME_PARITY_CAPTURES=str(out),
               BOOKSYNC_APPROVED_COVERS=str(root / 'test/fixtures/f40w-covers'),
               CROSSPOINT_SIM_SD=str(Path(temporary) / 'fs_'))
    result = subprocess.run([str(root / '.pio/build' / profile / 'program')], cwd=temporary,
                            env=env, capture_output=True, text=True, timeout=120)
    log = result.stdout + result.stderr
    (out / 'scenario.log').write_text(log)
    assert result.returncode == 0 and 'BookSync Home parity PASS' in log, f'code={result.returncode}\n' + log[-3000:]
    assert not any('Font ' in line and 'not found' in line for line in log.splitlines())
    assert len(list(out.glob('*.pgm'))) == 3
check_hero_cover(out / 'overview-home.pgm')
print('BookSync Home parity: three actual default pages / paging, Home and Back PASS')

for scene in ('home', 'library', 'stats'):
    data=(out / ('overview-'+scene+'.pgm')).read_bytes().split(b'\n',3)[3]
    # All three authored examples select their first marker. Real navigation
    # to pages two/three is exercised after each specimen capture.
    assert data[44*480+428] == 0, scene+' first marker must be filled'
    assert data[44*480+444] == 255, scene+' second marker must be hollow'
    assert data[44*480+460] == 255, scene+' third marker must be hollow'

# Read the rendered centers, not fixture values: this rejects shifted/reordered dots.
home = (out / 'overview-home.pgm').read_bytes().split(b'\n', 3)[3]
for x, filled in zip((27, 59, 91, 124, 156, 188, 220), (False, False, True, True, True, True, True)):
    assert (home[381 * 480 + x] < 128) == filled, ('approved streak sequence', x, profile)

from widget_action_pixels import assert_widget_action
for scene, unit, box in (
    ('home','days',(42,340,120,368)),
    ('home','ago',(302,463,365,486)),
    ('stats','days',(274,574,340,600)),
    ('stats','min',(297,691,350,714)),
    ('stats','left',(68,578,125,598)),
):
    assert_widget_action(out/('overview-'+scene+'.pgm'), box, out/(unit+'.reference'))
stats=(out/'overview-stats.pgm').read_bytes().split(b'\n',3)[3]
assert all(stats[393*480+x]<128 for x in range(22,225)), 'Composed When chart lost its specimen baseline'
provenance=[y for y in range(732,750) for x in range(22,225) if stats[y*480+x]<128]
# Native hinted glyph metrics place this ink row one pixel below the old face.
assert provenance and min(provenance)==737, 'Composed Pages provenance drifted'

from approved_widget_art_pixels import assert_approved_art
assert_approved_art(out/'overview-library.pgm',205,656,'battery')
