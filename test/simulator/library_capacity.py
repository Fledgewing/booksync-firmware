#!/usr/bin/env python3
"""Library keeps measured capacity useful while the catalog/index is unavailable."""
from pathlib import Path
import os
import subprocess
import sys
import tempfile
root = Path(__file__).resolve().parents[2]
profile = sys.argv[1]
assert profile == 'x4-pro-simulator'
out = root / 'reports' / profile / 'library-capacity'
out.mkdir(parents=True, exist_ok=True)
with tempfile.TemporaryDirectory(prefix='booksync-library-capacity-') as directory:
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy',
               BOOKSYNC_COLLECTION_CARDS_CAPTURES=str(out), BOOKSYNC_COLLECTION_CAPACITY_ONLY='1',
               CROSSPOINT_SIM_SD=str(Path(directory) / 'fs_'))
    result = subprocess.run([str(root / '.pio/build' / profile / 'program')], cwd=directory,
                            env=env, capture_output=True, text=True, timeout=90)
    log = result.stdout + result.stderr
    (out / 'scenario.log').write_text(log)
    assert result.returncode == 0 and 'BookSync collection cards PASS: 1 scenes' in log, log[-2500:]
    for name in ('library-capacity-only', 'library-capacity-only-back'):
        assert (out / f'{name}.pgm').stat().st_size > 1000
print('BookSync Library: capacity without counts / source destination / Back PASS')
