#!/usr/bin/env python3
"""Actual ActivityManager + admitted blocked worker: Back must cancel and navigate."""
from pathlib import Path
import json
import os
import subprocess
import sys
import tempfile
root = Path(__file__).resolve().parents[2]
profile, out = sys.argv[1], Path(sys.argv[2]).resolve()
assert profile in ('simulator-X3', 'x4-pro-simulator', 'x4-classic-simulator')
out.mkdir(parents=True, exist_ok=True)
for mode in ('back', 'next'):
    dest = out / mode
    dest.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix='network-input-') as directory:
        env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy',
                   SDL_RENDER_DRIVER='software', BOOKSYNC_CI_POST_SETUP='1', BOOKSYNC_NETWORK_INPUT=mode,
                   CROSSPOINT_SIM_SD=str(Path(directory) / 'fs_'))
        cmd = [str(root / '.pio/build' / profile / 'program')]
        run = subprocess.run(cmd, cwd=directory, env=env, capture_output=True, text=True, timeout=30)
        log = run.stdout + run.stderr
        (dest / 'scenario.log').write_text(log)
        (dest / 'result.json').write_text(json.dumps({'profile': profile, 'mode': mode, 'exit': run.returncode,
                                                   'command': cmd}, indent=2))
        assert run.returncode == 0 and 'Network input PASS' in log, log[-4000:]
        assert f'parked={int(profile == "simulator-X3")}' in log
print(f'{profile}: actual worker wait / Back + Next / drain / dispatch PASS')
