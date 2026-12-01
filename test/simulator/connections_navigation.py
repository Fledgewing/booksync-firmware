#!/usr/bin/env python3
"""Normal Home/menu/Settings routes, with no direct Connections capture entry."""
from pathlib import Path
import os
import subprocess
import sys
import tempfile

root = Path(__file__).resolve().parents[2]
profile, output = sys.argv[1:3]
assert profile in ("x4-pro-simulator", "x4-classic-simulator", "simulator-X3")
output = Path(output).resolve()
output.mkdir(parents=True, exist_ok=True)
with tempfile.TemporaryDirectory(prefix="booksync-connections-navigation-") as directory:
    sd = Path(directory) / "fs_"
    sd.mkdir()
    env = dict(os.environ, SDL_VIDEODRIVER="dummy", SDL_AUDIODRIVER="dummy",
               CROSSPOINT_SIM_SD=str(sd), BOOKSYNC_CONNECTIONS_NAVIGATION="1")
    result = subprocess.run([str(root / ".pio/build" / profile / "program")],
                            cwd=directory, env=env, capture_output=True, text=True, timeout=180)
    log = result.stdout + result.stderr
    (output / "scenario.log").write_text(log)
    required = ("Normal menus -> Connections/wifi-list PASS",
                "Normal menus -> Connections/private-off PASS", "Connections navigation PASS:")
    if result.returncode or any(message not in log for message in required):
        raise SystemExit(f"{profile} failed ({result.returncode}): {output}/scenario.log")
print(f"{profile}: Connections navigation PASS")
