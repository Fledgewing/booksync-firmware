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
        # Card-relative ink bounds from the pinned Classic Light specimen.
        # Ignore title/icon and include both ready and retained stale copy.
        for scene in ('known', 'stale'):
            raw = (out / (scene + '-light-focused.pgm')).read_bytes().split(b'\n', 3)[3]
            for lo, hi, expected_top in ((28, 65, 45), (65, 90, 77)):
                ink = [y for y in range(lo, hi)
                       if sum(raw[(186+y)*480+x] < 128 for x in range(27, 200)) >= 5]
                assert ink and abs(min(ink) - expected_top) <= 1, ('Classic Light copy origin', scene, ink)
        data=(out/'stale-light-focused.pgm').read_bytes().split(b'\n',3)[3]
        assert sum(data[y*480+x]<128 for y in range(194,210) for x in range(112,202)) >= 40, 'Light must retain its saved age in the spare heading space'
    if profile != "simulator-X3":
        from refresh_icon_pixels import assert_refresh_icon
        for scene in ("known", "stale"):
            for x in (329, 440):
                assert_refresh_icon(out / f"{scene}.pgm", x, 105, 13)
        from state_chrome_pixels import assert_retry_border
        for box in [(12, 70, 468, 178), (12, 186, 236, 294)]:
            assert_retry_border(out / "oversize.pgm", box)
    rss = resource.getrusage(resource.RUSAGE_CHILDREN).ru_maxrss
    (out / 'metrics.json').write_text(json.dumps({'elapsed_seconds': elapsed,
        'native_peak_rss_bytes': rss if sys.platform == 'darwin' else rss * 1024,
        'projection_requested_allocation_bytes': 0, 'esp32_internal_free_bytes': None,
        'esp32_largest_block_bytes': None, 'esp32_stack_high_water_bytes': None}, indent=2))
print(f'BookSync Light/Controls {profile}: {len(scenes)} scenes PASS')

if profile == 'x4-pro-simulator':
    ready = (out / 'known.pgm').read_bytes().split(b'\n', 3)[3]
    stale = (out / 'stale.pgm').read_bytes().split(b'\n', 3)[3]
    assert all(ready[y*480+x] == stale[y*480+x] for y in range(216,275) for x in range(22,226)), 'Saved age moved or resized the Light controls/meter'

if profile == 'x4-classic-simulator':
    from widget_action_pixels import assert_widget_action
    for scene in ('known', 'stale'):
        assert_widget_action(out/(scene+'-light-focused.pgm'), (22,224,220,252), out/'specimen-role.pgm')
# State body copy is literal, independent of the annotation heading/prose.
assert 'STR_HOME_LIGHT_OFF_LEVEL: "Light off · 0%"' in (root/'lib/I18n/translations/english.yaml').read_text()

if profile == 'x4-pro-simulator':
    from widget_action_pixels import shape
    assert shape(out/'off.pgm', (22,276,220,292)) == shape(out/'off-copy.pgm', (0,0,240,64)), 'complete native 10px off footer'

if profile != 'simulator-X3':
    from widget_action_pixels import shape
    for scene in ('known','stale'):
        assert shape(out/(scene+'.pgm'),(44,114,100,133))==shape(out/'control-title.reference',(0,0,240,64)), 'native 13px bold control title'
        actual=shape(out/(scene+'.pgm'),(45,135,100,149))
        assert actual==shape(out/'control-status.reference',(0,0,240,64)), 'native 10px regular control status'
        data=(out/(scene+'.pgm')).read_bytes().split(b'\n',3)[3]
        top=min(y for y in range(135,149) for x in range(45,100) if data[y*480+x]<128)
        assert abs(top-138)<=4, 'control status must match the specimen band'
