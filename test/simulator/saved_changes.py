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
