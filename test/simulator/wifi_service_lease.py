#!/usr/bin/env python3
"""Offline production activity regression; synthetic APs, never a device radio."""
from pathlib import Path
import os
import subprocess
import sys
import tempfile
root = Path(__file__).resolve().parents[2]
profile = sys.argv[1]
if profile not in ('x4-pro-simulator', 'x4-classic-simulator', 'simulator-X3'):
    raise SystemExit('unknown simulator profile')
out = root / 'reports' / profile / 'wifi-service-lease'
out.mkdir(parents=True, exist_ok=True)
with tempfile.TemporaryDirectory(prefix='booksync-wifi-lease-') as directory:
    sd = Path(directory) / 'fs_'
    sd.mkdir()
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy',
               BOOKSYNC_WIFI_LEASE='1', CROSSPOINT_SIM_SD=str(sd),
               CROSSPOINT_SIM_WIFI_NETWORKS='Lease fixture:-40:open',
               CROSSPOINT_SIM_WIFI_CONNECT='success')
    result = subprocess.run([str(root / '.pio/build' / profile / 'program')],
                            cwd=directory, env=env, capture_output=True, text=True, timeout=90)
    (out / 'scenario.log').write_text(result.stdout + result.stderr)
    if result.returncode or 'Wi-Fi service lease scenario PASS' not in result.stdout + result.stderr:
        raise SystemExit(f'Wi-Fi lease scenario failed ({result.returncode}): {out / "scenario.log"}')
print(f'{profile}: Settings/Reminders scan/connect, parent lease lifetime, cleanup, reading refusal/recovery PASS')
