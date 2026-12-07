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
        raise SystemExit(f'F36a {profile}: failure (exit {run.returncode}); see reports/{profile}/catalog-surface/catalog-surface.log')
    requests = re.findall(r'Catalog bounded allocation: controller=(\d+) thumbnails=(\d+)',log)
    assert requests, 'missing allocation bounds'
    peak = resource.getrusage(resource.RUSAGE_CHILDREN).ru_maxrss
    (out/'metrics.json').write_text(json.dumps({
        'states':32,'seconds':round(time.monotonic()-start,3),
        'peak_native_rss_bytes':int(peak if sys.platform=='darwin' else peak*1024),
        'bounded_ui_requested_bytes':max(int(a)+int(b) for a,b in requests),
        'internal_heap':'unavailable on native simulator',
        'largest_block':'unavailable on native simulator',
        'task_stack_watermark':'unavailable on native simulator',
        'hardware_acceptance':False},indent=2)+'\n')
    assert len(list(out.glob('*.pgm'))) == 32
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
    geometry = json.loads((out/'authors.geometry.json').read_text())
    for action in (item for item in geometry['texts'] if item['label'] == '⋯'):
        x, y, w, h = action['slot']
        dots = [(px, py) for py in range(y, y+h) for px in range(x, x+w) if pixels[py*width+px] < 128]
        assert len(dots) == 27, 'three crisp 3x3 action dots'
        actual = [min(x for x,y in dots), min(y for x,y in dots),
                  max(x for x,y in dots)-min(x for x,y in dots)+1,
                  max(y for x,y in dots)-min(y for x,y in dots)+1]
        assert actual == action['ink'], ('action trace must match painted rectangles', actual, action['ink'])

from catalog_geometry import check
check(out)

# A complete zero result has real empty copy; an unknown collection total never
# masquerades as zero. These checks inspect the production text trace.
empty = json.loads((out/'library-empty.geometry.json').read_text())
labels = [v['label'] for v in empty['texts']]
assert labels.count('No books here yet.') == 2, labels
assert not any('Not saved' in x or '—' in x for x in labels), labels
unknown = json.loads((out/'library-counts-unknown.geometry.json').read_text())
assert not any('collections' in v['label'] for v in unknown['texts'])
assert log.count('Catalog Back PASS:') == 32

# The retained F36a Series specimens must stay distinct from the F36c cards.
for name in ('series-groups', 'list-incomplete'):
    scene = json.loads((out/f'{name}.geometry.json').read_text())
    labels = [v['label'] for v in scene['texts']]
    assert all(group in labels for group in ('Harbour sequence', 'Tide stories', 'Not in a series')), labels
    if name == 'list-incomplete':
        assert labels.count('Count unknown') == 3, labels
        assert 'Saved membership incomplete' in labels, labels
print(f'F36a {profile}: 30 approved states + 2 empty/count cases / every Back PASS')

# Independently measured mockup element boxes/density; inspect actual pixels.
from parity_elements import audit as audit_elements
profile_key = {'x4-pro-simulator': 'pro', 'x4-classic-simulator': 'classic', 'simulator-X3': 'x3'}[profile]
element_result = audit_elements(root / 'reports' / profile, profile_key, 'catalog-surface', native_frame=True)
(out / 'audit3-elements.json').write_text(json.dumps(element_result, indent=2) + '\n')
assert not element_result['failures'], element_result['failures']

from audit4_checks import check as check_audit4
print('Audit4 Download checks:', check_audit4(out, profile, 'catalog-surface'))

# Audit round 4: a download dialog owns focus. The old dimmed row outline
# left black stipple in this otherwise empty gutter beside Glasswater.
if profile != 'x4-pro-simulator':
    for scene in ('options', 'offline', 'progress', 'unknown', 'failed', 'canceled', 'login'):
        _, dimensions, _, pixels = (out / f'download-{scene}.pgm').read_bytes().split(b'\n', 3)
        width, height = map(int, dimensions.split())
        trace = json.loads((out / f'download-{scene}.geometry.json').read_text())
        title = next(t for t in trace['texts'] if t['layer'] == 0 and t['label'] == 'Glasswater')
        # The row container moves when shared Library geometry is stacked.
        # Probe its external focus gutter, keeping the original two-pixel
        # width and complete vertical range; title ink is inside the row.
        left = title['container'][0] - 4
        assert 0 <= left < left + 1 < width
        gutter = range(left, left + 2)
        assert all(pixels[y * width + x] == 255 for y in range(160, 238) for x in gutter), \
            (profile, scene, 'background selection remains under download dialog')
        assert any(c['layer'] == 1 and c.get('focused') for c in trace['controls']), \
            (profile, scene, 'foreground dialog lost its focus')

# File-choice labels are action text too. Measure both words against the
# immutable 14px specimen (Size: 100/250; unknown: 196/540), using the
# same foreground threshold and tight word bounds as the gallery audit.
choice_geometry = json.loads((out / 'download-options.geometry.json').read_text())
choice_label = next(v for v in choice_geometry['texts'] if v['label'] == 'Size unknown')
x, y, w, h = choice_label['slot']
header, dimensions, maximum, pixels = (out / 'download-options.pgm').read_bytes().split(b'\n', 3)
width, height = map(int, dimensions.split())
columns = [any(pixels[yy * width + xx] < 128 for yy in range(y, y + h)) for xx in range(x, x + w)]
spans = []
start = None
gap = 0
for xx, ink in enumerate(columns + [False] * 4):
    if ink:
        if start is None:
            start = xx
        gap = 0
    else:
        gap += 1
        if gap == 4 and start is not None:
            spans.append((start, xx - 3))
            start = None
assert len(spans) == 2, ('Size unknown word boundaries', spans)
for (left, right), reference in zip(spans, (100 / 250, 196 / 540)):
    points = [(xx, yy) for yy in range(y, y + h) for xx in range(x + left, x + right)
              if pixels[yy * width + xx] < 128]
    assert points
    density = len(points) / ((max(xx for xx, yy in points) - min(xx for xx, yy in points) + 1) *
                             (max(yy for xx, yy in points) - min(yy for xx, yy in points) + 1))
    assert density / reference >= .8, ('File-choice label ink', density, reference)
print('File-choice action labels: both words clear unchanged 0.8 density floor PASS')

if profile == 'simulator-X3':
    # Tight 9 in the Authors All (9) link: the former 44/(8*11) misses
    # the specimen's 44/(7*10) density by the unchanged 0.8 floor.
    _, dimensions, _, pixels = (out / 'authors.pgm').read_bytes().split(b'\n', 3)
    width, height = map(int, dimensions.split())
    points = [(x, y) for y in range(484, 495) for x in range(489, 498) if pixels[y * width + x] < 128]
    assert points
    density = len(points) / ((max(x for x, y in points) - min(x for x, y in points) + 1) *
                             (max(y for x, y in points) - min(y for x, y in points) + 1))
    assert density / (44 / 70) >= .8, ('All link digit ink', density)
    print('All link digit: unchanged 0.8 density floor PASS')
