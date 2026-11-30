#!/usr/bin/env python3
"""F20 review states: actual foreground stack, cached paint and exact return."""
from pathlib import Path
import os
import subprocess
import sys
import tempfile
root = Path(__file__).resolve().parents[2]
profile = sys.argv[1]
assert profile in ('x4-pro-simulator', 'x4-classic-simulator', 'simulator-X3')
build = Path(os.environ.get('PLATFORMIO_BUILD_DIR', root/'.pio/build'))
out = Path(sys.argv[2]) if len(sys.argv) > 2 else root / 'reports' / profile / 'finish-recovery'
for state, name in enumerate(('result-unknown', 'undo-pending', 'previous-unknown')):
    for action in ('back', 'select', 'outside', 'home', 'refused', 'undo', 'stale'):
        target = out / name / action
        target.mkdir(parents=True, exist_ok=True)
        with tempfile.TemporaryDirectory(prefix='booksync-f20-ui-') as tmp:
            env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy',
                       CROSSPOINT_SIM_SD=str(Path(tmp)/'fs_'), BOOKSYNC_FINISH_RECOVERY_CAPTURES=str(target),
                       BOOKSYNC_FINISH_RECOVERY_STATE=str(state), BOOKSYNC_FINISH_RECOVERY_ACTION=action)
            run = subprocess.run([str(build/profile/'program')], cwd=tmp, env=env,
                                 capture_output=True, text=True, timeout=60)
            (target/'scenario.log').write_text(run.stdout+run.stderr)
            assert run.returncode == 0 and 'BookSync F20 recovery PASS' in run.stdout+run.stderr, (target, run.returncode)
            assert (target/'after.pgm').stat().st_size > 1000
print(f'F20 {profile}: 3 states, 21 navigation/Undo/refusal/stale cases PASS')
