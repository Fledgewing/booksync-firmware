#!/usr/bin/env python3
"""F36a: render each approved state through the production foreground activity."""
from pathlib import Path
import os
import subprocess
import sys
import tempfile
import json
import resource
import time
import re
root = Path(__file__).resolve().parents[2]
profile = sys.argv[1]
assert profile in ('x4-pro-simulator','x4-classic-simulator','simulator-X3')
out = root / 'reports' / profile / 'catalog-surface'
out.mkdir(parents=True,exist_ok=True)
with tempfile.TemporaryDirectory(prefix='booksync-catalog-') as directory:
    env = dict(os.environ,SDL_VIDEODRIVER='dummy',SDL_AUDIODRIVER='dummy',SDL_RENDER_DRIVER='software',
               BOOKSYNC_CATALOG_CAPTURES=str(out),BOOKSYNC_KIT_GEOMETRY=str(out/"kit-geometry.txt"),CROSSPOINT_SIM_SD=str(Path(directory)/'fs_'))
    start = time.monotonic()
    run = subprocess.run([str(root/'.pio/build'/profile/'program')],cwd=directory,env=env,capture_output=True,text=True,timeout=180)
    log = run.stdout+run.stderr
    (out/'catalog-surface.log').write_text(log)
    if run.returncode or 'BookSync F36a PASS: 30 approved states' not in log:
        raise SystemExit(f'F36a {profile}: failure; see reports/{profile}/catalog-surface/catalog-surface.log')
    requests = re.findall(r'Catalog bounded allocation: controller=(\d+) thumbnails=(\d+)',log)
    assert requests, 'missing allocation bounds'
    peak = resource.getrusage(resource.RUSAGE_CHILDREN).ru_maxrss
    (out/'metrics.json').write_text(json.dumps({
        'states':30,'seconds':round(time.monotonic()-start,3),
        'peak_native_rss_bytes':int(peak if sys.platform=='darwin' else peak*1024),
        'bounded_ui_requested_bytes':max(int(a)+int(b) for a,b in requests),
        'internal_heap':'unavailable on native simulator',
        'largest_block':'unavailable on native simulator',
        'task_stack_watermark':'unavailable on native simulator',
        'hardware_acceptance':False},indent=2)+'\n')
    assert len(list(out.glob('*.pgm'))) == 30
    assert all(p.stat().st_size>1000 for p in out.glob('*.pgm'))
    assert not any('Font ' in line and 'not found' in line for line in log.splitlines())
# Check actual panel pixels: numbered covers must be flat gray with black
# digits, never the restored black base or a dot-pattern screenshot proxy.
if profile != 'simulator-X3':
    header, dimensions, maximum, pixels = (out/'authors.pgm').read_bytes().split(b'\n', 3)
    width, height = map(int, dimensions.split())
    assert header == b'P5' and maximum == b'255' and len(pixels) == width * height
    bands = []
    for y in range(height):
        row = pixels[y * width:(y + 1) * width]
        xs = [x for x, value in enumerate(row) if value == 200]
        if not xs:
            continue
        if not bands or y != bands[-1][-1] + 1:
            bands.append([])
        bands[-1].append(y)
    assert len(bands) == 3, ('expected three native gray placeholders', len(bands))
    for band in bands:
        points = [(x, y) for y in band for x in range(width) if pixels[y * width + x] == 200]
        left, right = min(x for x, _ in points), max(x for x, _ in points)
        interior = [pixels[y * width + x] for y in band for x in range(left, right + 1)]
        assert set(interior) == {0, 200}, 'flat native gray and solid black digit only'
        assert interior.count(0) > 4 and interior.count(200) > len(interior) * .9, 'digit ink and light background'
    print('Native gray placeholders: three flat fills and crisp black digits PASS')
from catalog_geometry import check
check(out)
print(f'F36a {profile}: 30 approved states PASS')

# Audit round 4: a download dialog owns focus. The old dimmed row outline
# left black stipple in this otherwise empty gutter beside Glasswater.
if profile != 'x4-pro-simulator':
    for scene in ('options', 'offline', 'progress', 'unknown', 'failed', 'canceled', 'login'):
        _, dimensions, _, pixels = (out / f'download-{scene}.pgm').read_bytes().split(b'\n', 3)
        width, height = map(int, dimensions.split())
        gutter = range(39, 41) if profile == 'simulator-X3' else range(12, 14)
        assert all(pixels[y * width + x] == 255 for y in range(160, 238) for x in gutter), \
            (profile, scene, 'background selection remains under download dialog')
        trace = json.loads((out / f'download-{scene}.geometry.json').read_text())
        assert any(c['layer'] == 1 and c.get('focused') for c in trace['controls']), \
            (profile, scene, 'foreground dialog lost its focus')
