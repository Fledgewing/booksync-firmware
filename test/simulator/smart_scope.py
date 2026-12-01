#!/usr/bin/env python3
"""Prove six Library smart-scope states, opaque route identity and All/Back."""
from pathlib import Path
import os
import subprocess
import sys
import tempfile
root = Path(__file__).resolve().parents[2]
profile = sys.argv[1]
assert profile in ('x4-pro-simulator', 'x4-classic-simulator')
out = root / 'reports' / profile / 'smart-scope'
out.mkdir(parents=True, exist_ok=True)
with tempfile.TemporaryDirectory(prefix='booksync-smart-scope-') as temporary:
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy',
               BOOKSYNC_SMART_SCOPE_CAPTURES=str(out),
               BOOKSYNC_APPROVED_COVERS=str(root / 'test/fixtures/f40w-covers'),
               CROSSPOINT_SIM_SD=str(Path(temporary) / 'fs_'))
    result = subprocess.run([str(root / '.pio/build' / profile / 'program')], cwd=temporary,
                            env=env, capture_output=True, text=True, timeout=120)
    log = result.stdout + result.stderr
    (out / 'scenario.log').write_text(log)
    assert result.returncode == 0 and 'BookSync Smart scope PASS' in log, f'code={result.returncode}\n' + log[-3000:]
    assert not any('Font ' in line and 'not found' in line for line in log.splitlines())
    assert all((out / (state+'.pgm')).exists() for state in ('known','empty','off','unsupported','stale','oversize'))
print('BookSync Smart scope PASS')
