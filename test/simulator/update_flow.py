#!/usr/bin/env python3
"""Run the real update service and receipt HAL with synthetic transfer/OTA ports.
This is service evidence, not live feed, hardware writer or presentation parity.
"""
from pathlib import Path
import os
import re
import subprocess
import sys
import tempfile
root = Path(__file__).resolve().parents[2]
profile = sys.argv[1]
if profile not in ('x4-pro-simulator', 'x4-classic-simulator', 'simulator-X3'):
    raise SystemExit('unrecognized simulator profile')
out = Path(sys.argv[2]) if len(sys.argv) > 2 else root / 'reports' / profile
out.mkdir(parents=True, exist_ok=True)
with tempfile.TemporaryDirectory(prefix='booksync-update-flow-') as directory:
    sd = Path(directory) / 'fs_'
    sd.mkdir()
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy',
               BOOKSYNC_UPDATE_FLOW_SCENARIO='1', CROSSPOINT_SIM_SD=str(sd))
    result = subprocess.run([str(root / '.pio/build' / profile / 'program')], cwd=directory,
                            env=env, capture_output=True, text=True, timeout=60)
    log = result.stdout + result.stderr
    (out / f'{profile}-update-flow.log').write_text(log)
    if result.returncode or not re.search(r'BookSync update flow service PASS checks=\d+ bytes=\d+', log):
        raise SystemExit(f'update service failed: {out}')
    print(re.search(r'BookSync update flow service PASS[^\n]+', log).group())
