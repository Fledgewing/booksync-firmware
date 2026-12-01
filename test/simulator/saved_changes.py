#!/usr/bin/env python3
"""C2 live journal -> service -> Library -> UI, with a synthetic confirming remote."""
from pathlib import Path
import os
import json
import re
import subprocess
import sys
import tempfile
from presentation_kit import check_geometry
root = Path(__file__).resolve().parents[2]
profile = sys.argv[1]
assert profile in ('x4-pro-simulator', 'x4-classic-simulator', 'simulator-X3')
out = Path(sys.argv[2]).resolve()
out.mkdir(parents=True, exist_ok=True)
geometry = out / 'geometry.txt'
geometry.write_text('')
with tempfile.TemporaryDirectory(prefix='booksync-c2-') as temporary:
    sd = Path(temporary) / 'fs_'
    sd.mkdir()
    (sd / 'saved.txt').write_text('Saved books remain readable.\nThis page is stored on the synthetic card.\n')
    owned = sd / '.booksync'
    owned.mkdir()
    source = (root / 'src/booksync/services/Layout.cpp').read_text()
    raw = re.search(r'R"\((\{"schemaVersion":1,.*?\})\)"', source).group(1)
    layout = json.loads(raw)
    layout['revision'] = 17
    layout['pages'][0]['name'] = 'Custom'
    layout['pages'][0]['named'] = True
    layout['pages'][0]['placements'][1]['settings']['cap'] = 7
    (owned / 'home-layout.json').write_text(json.dumps(layout))
    (owned / 'c2-original-upgrade').write_bytes(b'original upgrade records remain')
    (sd / '.crosspoint').mkdir()
    (sd / '.crosspoint/c2-preserved').write_bytes(b'PIN Wi-Fi pairing and native data remain')
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy',
               CROSSPOINT_SIM_SD=str(sd), BOOKSYNC_SAVED_CHANGES=str(out), BOOKSYNC_KIT_GEOMETRY=str(geometry))
    run = subprocess.run([str(Path(os.environ.get('PLATFORMIO_BUILD_DIR', root / '.pio/build')) / profile / 'program')], cwd=temporary,
                         env=env, capture_output=True, text=True, timeout=120)
    log = run.stdout + run.stderr
    (out / 'scenario.log').write_text(log)
    if run.returncode or 'BookSync C2 PASS' not in log:
        raise SystemExit(f'C2 failed ({run.returncode}): {out / "scenario.log"}')
    assert len(list(out.glob('*.pgm'))) == 9
traces = list(out.glob('*.geometry.txt'))
assert len(traces) == 9
for trace in traces:
    check_geometry(trace)
print(f'{profile}: C2 live journal/service/owner, nine scenes and Back PASS')

# Inspect the presented native pixels, not an idealized geometry-only fixture.
# The pinned SDL gray plane is 200/255; the source rule is CSS #c0c0c0 (192).
for name in ('queue-status', 'queue-near', 'queue-full', 'queue-reconcile',
             'queue-recovered', 'downgrade', 'reset-confirm', 'reset-failed', 'reset-done'):
    magic, dimensions, maximum, pixels = (out / (name + '.pgm')).read_bytes().split(b'\n', 3)
    width, height = map(int, dimensions.split())
    assert magic == b'P5' and maximum == b'255' and len(pixels) == width * height
    frame = (out / (name + '.geometry.txt')).read_text().rsplit('frame ', 1)[-1]
    boxes = [list(map(int, line.split()[1:5])) for line in frame.splitlines() if line.startswith('text ')]
    # Every C2 state must retain the complete localized header Back control.
    # An arrow alone has much less ink width; a geometry-only hit target would
    # also pass navigation while silently losing its visible label.
    runs = [list(map(int, line.split()[1:])) for line in frame.splitlines() if line.startswith('text ')]
    back = [run for run in runs if run[0] == 12 and run[2:4] == [74, 44]]
    assert len(back) == 1 and back[0][6] > 35, (name, 'missing complete header Back label')
    assert any(pixels[y * width + x] == 0 for y in range(20, 42) for x in range(38, 70)), (name, 'missing Back ink')
    action_height = 44 if profile == 'simulator-X3' else 50
    actions = [box for box in boxes if box[0] == 30 and box[3] == action_height - 4]
    assert actions, (name, 'missing measured action')
    if profile != 'x4-pro-simulator':
        x, y, w, h = actions[0]
        center, top = x + w // 2, y - 2
        stroke = 2 if profile == 'simulator-X3' else 3
        assert all(pixels[(top - 5 + dy) * width + center] == 0 for dy in range(stroke)), (name, 'focus stroke')
        assert all(pixels[(top - 5 + dy) * width + center] == 255 for dy in range(stroke, 5)), (name, 'focus gap')
    for x, y, w, h in boxes:
        if x == 28 and h == 58:
            assert pixels[(y + 59) * width + 20] == 200, (name, 'native gray row rule')
print(f'{profile}: presented gray rules and CSS focus surround PASS')
