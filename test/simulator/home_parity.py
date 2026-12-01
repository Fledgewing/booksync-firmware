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
