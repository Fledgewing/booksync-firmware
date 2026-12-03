#!/usr/bin/env python3
"""C6 synthetic adapter through real service + Library + screen; no live auth claim."""
from pathlib import Path
import os
import subprocess
import sys
import tempfile
from presentation_kit import check_geometry
root = Path(__file__).resolve().parents[2]
profile = sys.argv[1]
assert profile in ('x4-pro-simulator', 'x4-classic-simulator', 'simulator-X3')
out = Path(sys.argv[2]).resolve()
out.mkdir(parents=True, exist_ok=True)
with tempfile.TemporaryDirectory(prefix='booksync-c6-') as temporary:
    sd = Path(temporary) / 'fs_'
    sd.mkdir()
    geometry = out / 'geometry.txt'
    geometry.write_text('')
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy',
               BOOKSYNC_ACCOUNT_SIGN_IN=str(out), CROSSPOINT_SIM_SD=str(sd),
               BOOKSYNC_KIT_GEOMETRY=str(geometry))
    result = subprocess.run([str(root / '.pio/build' / profile / 'program')],
                            cwd=temporary, env=env, capture_output=True, text=True, timeout=120)
    (out / 'scenario.log').write_text(result.stdout + result.stderr)
    assert result.returncode == 0, (out / 'scenario.log')
    assert 'C6 synthetic plugin/service/Library/Back PASS' in result.stdout + result.stderr
    assert len(list(out.glob('*.pgm'))) == 7
    check_geometry(geometry)
print('C6: seven service-driven scenes + Back PASS. Synthetic adapter; live parity remains blocked.')
