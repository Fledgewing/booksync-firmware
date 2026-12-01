#!/usr/bin/env python3
"""Approved F40w compact today/pages states; X3 remains uninstalled."""
from pathlib import Path
import os
import subprocess
import sys
import tempfile
root = Path(__file__).resolve().parents[2]
profile = sys.argv[1]
assert profile in ('x4-pro-simulator', 'x4-classic-simulator', 'simulator-X3')
out = root / 'reports' / profile / 'daily-widgets'
out.mkdir(parents=True, exist_ok=True)
with tempfile.TemporaryDirectory(prefix='booksync-daily-widgets-') as directory:
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy',
               BOOKSYNC_DAILY_WIDGET_CAPTURES=str(out), CROSSPOINT_SIM_SD=str(Path(directory) / 'fs_'))
    result = subprocess.run([str(root / '.pio/build' / profile / 'program')], cwd=directory,
                            env=env, capture_output=True, text=True, timeout=120)
    log = result.stdout + result.stderr
    (out / 'daily-widgets.log').write_text(log)
    if result.returncode or 'BookSync F40w today/pages PASS:' not in log:
        raise SystemExit(f'F40w {profile} failed; see {out}/daily-widgets.log')
    assert not any('Font ' in line and 'not found' in line for line in log.splitlines())
    for scene in ('known', 'empty', 'not-saved', 'off', 'unsupported', 'stale', 'oversize', 'oversize-secondary', 'error', 'known-zero', 'stale-empty', 'account-only'):
        assert (out / f'{scene}.pgm').stat().st_size > 1000
print(f'BookSync F40w {profile}: eleven states PASS')

if profile != 'simulator-X3':
    # Pinned CSS: second-column border x117, top32, height46 in a 224px card.
    # Both saved and ready evidence retain that geometry; numbers stay beside it.
    for scene in ('known','stale'):
        magic, dimensions, maximum, pixels = (out / (scene+'.pgm')).read_bytes().split(b'\n',3)
        assert magic == b'P5' and dimensions == b'480 800' and maximum == b'255'
        assert all(pixels[y*480+361] == 0 for y in range(102,148)), 'Pages divider must span both count/caption lines at the approved column boundary'
        assert all(pixels[y*480+360] == 255 for y in range(102,148)), 'Pages divider must remain a single rule with a clear gutter'
        assert any(pixels[y*480+x] == 0 for y in range(104,136) for x in range(372,458)), 'Saved history belongs beside today'

if profile != 'simulator-X3':
    from widget_action_pixels import assert_widget_action
    for scene in ('known', 'stale'):
        assert_widget_action(out/(scene+'.pgm'), (65, 111, 150, 134), out/'specimen-role.pgm')

if profile != 'simulator-X3':
    for scene in ('known', 'stale'):
        data=(out/(scene+'.pgm')).read_bytes().split(b'\n',3)[3]
        ink=[y-70 for y in range(150,169) for x in range(255,458) if data[y*480+x]<128]
        assert ink and min(ink)==87, 'Pages provenance must start at specimen card y87'
