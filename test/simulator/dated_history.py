#!/usr/bin/env python3
"""Actual native HAL joins and read-only dated history on all three profiles."""
from pathlib import Path
import os
import subprocess
import sys
import tempfile
root=Path(__file__).resolve().parents[2]
profile=sys.argv[1]
assert profile in ('x4-pro-simulator','x4-classic-simulator','simulator-X3')
out=root/'reports'/profile/'dated-history';out.mkdir(parents=True,exist_ok=True)
with tempfile.TemporaryDirectory(prefix='booksync-dated-',dir=out) as directory:
    env=dict(os.environ,SDL_VIDEODRIVER='dummy',SDL_AUDIODRIVER='dummy',BOOKSYNC_DATED_HISTORY_PROBE='1',CROSSPOINT_SIM_SD=str(Path(directory)/'fs_'))
    result=subprocess.run([str(root/'.pio/build'/profile/'program')],cwd=directory,env=env,capture_output=True,text=True,timeout=120)
    log=result.stdout+result.stderr;(out/'dated-history.log').write_text(log)
    if result.returncode or 'BookSync dated history PASS:' not in log:
        raise SystemExit(f'{profile} dated history failed; see {out}/dated-history.log')
print(f'BookSync dated history {profile}: seven cases PASS')
