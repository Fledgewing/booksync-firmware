#!/usr/bin/env python3
"""Exercise actual Series mapped input: focus, press and safe Back."""
import os
from pathlib import Path
import subprocess
import sys
import tempfile
root = Path(__file__).resolve().parents[2]
profile, output = sys.argv[1], Path(sys.argv[2]).resolve()
output.mkdir(parents=True, exist_ok=True)
for mode, variable, marker in [('count', 'BOOKSYNC_SERIES_CONTROL_PROBE', 'Series count controls PASS'),
                               ('queue', 'BOOKSYNC_SERIES_QUEUE_CONTROL_PROBE', 'Series queue controls PASS')]:
    target = output / mode
    target.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix='series-controls-') as directory:
        env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy',
                   BOOKSYNC_SERIES_SURFACES=str(target),
                   CROSSPOINT_SIM_SD=str(Path(directory) / 'fs_'))
        env[variable] = '1'
        run = subprocess.run([str(root / '.pio/build' / profile / 'program')], cwd=directory,
                             env=env, capture_output=True, text=True, timeout=120)
        log = run.stdout + run.stderr
        (target / 'scenario.log').write_text(log)
        (target / 'exit.txt').write_text(str(run.returncode))
        assert run.returncode == 0 and marker in log, log[-2500:]
print(profile + ': actual Series count and safe queue control routing PASS')
