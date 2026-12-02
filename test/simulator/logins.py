#!/usr/bin/env python3
"""F37c: actual native foreground captures, navigation and closed-view guards."""
import argparse
import os
from pathlib import Path
import subprocess
import tempfile
ROOT = Path(__file__).resolve().parents[2]
PROFILES = ('x4-pro-simulator', 'x4-classic-simulator', 'simulator-X3')
p = argparse.ArgumentParser(description=__doc__)
p.add_argument('profile', choices=PROFILES)
p.add_argument('--out', type=Path)
p.add_argument('--program', type=Path)
a = p.parse_args()
out = (a.out or ROOT / 'reports' / a.profile / 'logins').resolve()
out.mkdir(parents=True, exist_ok=True)
with tempfile.TemporaryDirectory(prefix='booksync-logins-') as temp:
    sd = Path(temp) / 'fs_'
    sd.mkdir()
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy',
               CROSSPOINT_SIM_SD=str(sd), BOOKSYNC_LOGINS_SCENARIO=str(out))
    result = subprocess.run([str((a.program or ROOT / '.pio/build' / a.profile / 'program').resolve())],
                            cwd=temp, env=env, capture_output=True, text=True, timeout=150)
    log = result.stdout + result.stderr
    (out / 'scenario.log').write_text(log)
    if result.returncode or 'BookSync F37c PASS' not in log:
        raise SystemExit(f'F37c failed: {out / "scenario.log"}')
    assert len(list(out.glob('*.pgm'))) == 32
print(f'F37c {a.profile}: 31 specimens + navigation/Back/closed-form PASS')
