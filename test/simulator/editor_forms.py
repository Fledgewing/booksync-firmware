#!/usr/bin/env python3
"""F35a touch forms: real failed writes, retained layout, selected Shelf and Back."""
from pathlib import Path
import os
import subprocess
import sys
import tempfile
root = Path(__file__).resolve().parents[2]
profile = sys.argv[1]
assert profile == 'x4-pro-simulator'
out = root / 'reports' / profile / 'editor-forms'
out.mkdir(parents=True, exist_ok=True)
with tempfile.TemporaryDirectory(prefix='booksync-editor-forms-') as temporary:
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy',
               BOOKSYNC_EDITOR_CAPTURES=str(out), BOOKSYNC_EDITOR_ERROR_CAPTURES=str(out),
               CROSSPOINT_SIM_SD=str(Path(temporary) / 'fs_'))
    result = subprocess.run([str(root / '.pio/build' / profile / 'program')], cwd=temporary,
                            env=env, capture_output=True, text=True, timeout=120)
    log = result.stdout + result.stderr
    (out / 'scenario.log').write_text(log)
    assert result.returncode == 0 and 'BookSync touch editor forms PASS' in log, f'code={result.returncode}\n{log[-3000:]}'
    for state in ('add-widget', 'no-space', 'layout-not-saved', 'selected-shelf', 'remove-shelf'):
        assert (out / f'{state}.pgm').stat().st_size > 1000
print('BookSync touch editor forms: no space/storage failure/retained layout/Back PASS')
