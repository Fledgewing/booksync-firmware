#!/usr/bin/env python3
"""Approved Light/Controls states on X4; X3 proves the new widgets stay off."""
from pathlib import Path
import json
import re
import os
import resource
import subprocess
import sys
import tempfile
import time
root = Path(__file__).resolve().parents[2]
# Literal copy comes from the pinned HTML-derived test header, never src/.
samples=(root/'test/simulator/ApprovedWidgetSamples.h').read_text()
expected=json.loads(re.search(r'LightUnsupported = (".*?");',samples).group(1))
actual=json.loads(re.search(r'^STR_HOME_LIGHT_UNSUPPORTED: (".*?")$',(root/'lib/I18n/translations/english.yaml').read_text(),re.M).group(1))
assert actual==expected,'Light unsupported reason must match approved literal copy'

profile = sys.argv[1]
assert profile in ('x4-pro-simulator', 'x4-classic-simulator', 'simulator-X3')
out = root / 'reports' / profile / 'device-widgets'
out.mkdir(parents=True, exist_ok=True)
with tempfile.TemporaryDirectory(prefix='booksync-device-widgets-', dir=out) as directory:
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy',
               BOOKSYNC_DEVICE_WIDGET_CAPTURES=str(out), CROSSPOINT_SIM_SD=str(Path(directory) / 'fs_'))
    started = time.monotonic()
    result = subprocess.run([str(root / '.pio/build' / profile / 'program')], cwd=directory,
                            env=env, capture_output=True, text=True, timeout=120)
    elapsed = time.monotonic() - started
    log = result.stdout + result.stderr
    (out / 'device-widgets.log').write_text(log)
    if result.returncode or 'BookSync Light/Controls PASS:' not in log:
        raise SystemExit(f'{profile} Light/Controls failed; see {out}/device-widgets.log')
    assert not any('Font ' in line and 'not found' in line for line in log.splitlines())
    scenes = ('x3-off',) if profile == 'simulator-X3' else ('known', 'empty', 'not-saved', 'off', 'unsupported', 'oversize', 'unavailable', 'stale')
    for scene in scenes:
        assert (out / f'{scene}.pgm').stat().st_size > 1000, scene
    if profile=='x4-classic-simulator':
        for scene in scenes:
            p=out/(scene+'-light-focused.pgm');assert p.is_file(),scene
            data=p.read_bytes().split(b'\n',3)[3]
            assert sum(data[181*480+x]<128 for x in range(30,210))>=170, 'Classic Light needs an external rounded focus outline'
        data=(out/'stale-light-focused.pgm').read_bytes().split(b'\n',3)[3]
        assert any(data[y*480+x]<128 for y in range(272,286) for x in range(24,180)), 'unsupported Light must retain saved age'
    if profile != "simulator-X3":
        from state_chrome_pixels import assert_retry_border
        for box in [(12, 70, 468, 178), (12, 186, 236, 294)]:
            assert_retry_border(out / "oversize.pgm", box)
    rss = resource.getrusage(resource.RUSAGE_CHILDREN).ru_maxrss
    (out / 'metrics.json').write_text(json.dumps({'elapsed_seconds': elapsed,
        'native_peak_rss_bytes': rss if sys.platform == 'darwin' else rss * 1024,
        'projection_requested_allocation_bytes': 0, 'esp32_internal_free_bytes': None,
        'esp32_largest_block_bytes': None, 'esp32_stack_high_water_bytes': None}, indent=2))
print(f'BookSync Light/Controls {profile}: {len(scenes)} scenes PASS')
