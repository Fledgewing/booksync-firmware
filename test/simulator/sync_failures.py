#!/usr/bin/env python3
"""Real Catalog activity: failed sync reports and its explicit Retry on every profile."""
from pathlib import Path
import json
import os
import subprocess
import sys
import tempfile
root = Path(__file__).resolve().parents[2]
profile, output = sys.argv[1], Path(sys.argv[2]).resolve()
assert profile in ('simulator-X3', 'x4-pro-simulator', 'x4-classic-simulator')
for failure in ('unreachable', 'busy'):
    out = output / failure
    out.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix='sync-failure-') as directory:
        env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy',
                   SDL_RENDER_DRIVER='software', BOOKSYNC_CI_POST_SETUP='1',
                   BOOKSYNC_CATALOG_CAPTURES=str(out), BOOKSYNC_SYNC_FAILURE=failure,
                   BOOKSYNC_KIT_GEOMETRY=str(out / 'kit-geometry.txt'),
                   CROSSPOINT_SIM_SD=str(Path(directory) / 'fs_'))
        run = subprocess.run([str(root / '.pio/build' / profile / 'program')],
                             cwd=directory, env=env, capture_output=True, text=True, timeout=90)
        log = run.stdout + run.stderr
        (out / 'runner.log').write_text(log)
        assert run.returncode == 0 and 'BookSync sync failure PASS' in log, log[-3000:]
        assert (out / 'library.pgm').stat().st_size > 1000
        geometry = json.loads((out / 'library.geometry.json').read_text())
        (out / 'receipt.json').write_text(json.dumps({'profile': profile, 'issue': failure,
                'explicit_retry': True, 'exit': run.returncode}, indent=2))
print(f'{profile}: transport / busy errors and explicit Retry PASS')
