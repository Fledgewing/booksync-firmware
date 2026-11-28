#!/usr/bin/env python3
"""Actual saved account cache/session source through the native HAL."""
from pathlib import Path
import os,subprocess,sys,tempfile
root=Path(__file__).resolve().parents[2]
profile=sys.argv[1]
assert profile in ('x4-pro-simulator','x4-classic-simulator','simulator-X3')
out=root/'reports'/profile/'achievement-source';out.mkdir(parents=True,exist_ok=True)
with tempfile.TemporaryDirectory(prefix='booksync-awards-',dir=out) as directory:
 env=dict(os.environ,SDL_VIDEODRIVER='dummy',SDL_AUDIODRIVER='dummy',BOOKSYNC_ACHIEVEMENT_SOURCE_PROBE='1',CROSSPOINT_SIM_SD=str(Path(directory)/'fs_'))
 result=subprocess.run([str(root/'.pio/build'/profile/'program')],cwd=directory,env=env,capture_output=True,text=True,timeout=120)
 log=result.stdout+result.stderr;(out/'achievement-source.log').write_text(log)
 if result.returncode or 'BookSync saved achievement source PASS:' not in log:raise SystemExit(f'{profile} saved award source failed; see {out}/achievement-source.log')
print(f'BookSync saved achievement source {profile}: seven cases PASS')
