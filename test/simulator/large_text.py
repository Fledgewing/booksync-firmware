#!/usr/bin/env python3
"""Compare unclipped large-font ink against fitted cells, including all descenders."""
from pathlib import Path
import os
import subprocess
import sys
import tempfile
root = Path(__file__).resolve().parents[2]
profile = sys.argv[1]
assert profile in ('x4-pro-simulator','x4-classic-simulator','simulator-X3')
out = root / 'reports' / profile / 'large-text'
out.mkdir(parents=True, exist_ok=True)
with tempfile.TemporaryDirectory(prefix='booksync-large-text-') as temporary:
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy',
               BOOKSYNC_LARGE_TEXT_CAPTURES=str(out),
               BOOKSYNC_APPROVED_COVERS=str(root / 'test/fixtures/f40w-covers'),
               CROSSPOINT_SIM_SD=str(Path(temporary) / 'fs_'))
    result = subprocess.run([str(root / '.pio/build' / profile / 'program')], cwd=temporary,
                            env=env, capture_output=True, text=True, timeout=120)
    log = result.stdout + result.stderr
    (out / 'scenario.log').write_text(log)
    assert result.returncode == 0 and 'Large text PASS' in log, f'code={result.returncode}\n' + log[-3000:]
    assert not any('Font ' in line and 'not found' in line for line in log.splitlines())
    assert len(list(out.glob('*.pgm'))) >= 1
print('Large text PASS')
