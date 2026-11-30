#!/usr/bin/env python3
"""Prove truthful lookup-source fallback when the Library supplies no Word context."""
from pathlib import Path
import os
import subprocess
import sys
import tempfile
root = Path(__file__).resolve().parents[2]
profile = sys.argv[1]
assert profile == 'x4-pro-simulator'
out = root / 'reports' / profile / 'word-fallback'
out.mkdir(parents=True, exist_ok=True)
with tempfile.TemporaryDirectory(prefix='booksync-word-fallback-') as temporary:
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy',
               BOOKSYNC_WORD_CAPTURES=str(out), BOOKSYNC_WORD_NO_CONTEXT='1',
               BOOKSYNC_APPROVED_COVERS=str(root / 'test/fixtures/f40w-covers'),
               CROSSPOINT_SIM_SD=str(Path(temporary) / 'fs_'))
    result = subprocess.run([str(root / '.pio/build' / profile / 'program')], cwd=temporary,
                            env=env, capture_output=True, text=True, timeout=120)
    log = result.stdout + result.stderr
    (out / 'scenario.log').write_text(log)
    assert result.returncode == 0 and 'BookSync Word PASS' in log, f'code={result.returncode}\n' + log[-3000:]
    assert not any('Font ' in line and 'not found' in line for line in log.splitlines())
    assert len(list(out.glob('*.pgm'))) == 10
print('BookSync Word absent-context lookup fallback PASS')
