#!/usr/bin/env python3
"""Approved F36c Series states through the actual foreground renderer per profile."""
from pathlib import Path
import json
import hashlib
import os
import subprocess
import sys
import tempfile
from series_presentation_checks import check_emphasis, check_footer, check_header, check_download_layout
root=Path(__file__).resolve().parents[2]
profile=sys.argv[1]
if profile not in ('x4-pro-simulator','x4-classic-simulator','simulator-X3'):
    raise SystemExit('unrecognized profile')
out=root/'reports'/profile/'series-surfaces'
out.mkdir(parents=True,exist_ok=True)
for old_capture in out.glob('*.pgm'):
    old_capture.unlink()
for old_geometry in out.glob('*.geometry.json'):
    old_geometry.unlink()
with tempfile.TemporaryDirectory(prefix='booksync-series-') as directory:
    sd=Path(directory)/'fs_';sd.mkdir()
    env=dict(os.environ,SDL_VIDEODRIVER='dummy',SDL_AUDIODRIVER='dummy',
             BOOKSYNC_SERIES_SURFACES=str(out),CROSSPOINT_SIM_SD=str(sd))
    negative_env = dict(env, BOOKSYNC_SERIES_GEOMETRY_NEGATIVE='1')
    negative = subprocess.run([str(root/'.pio/build'/profile/'program')], cwd=directory, env=negative_env,
                              capture_output=True, text=True, timeout=180)
    negative_log = negative.stdout + negative.stderr
    (out/'geometry-negative.log').write_text(negative_log)
    if negative.returncode != 36 or 'Overlapping text geometry:' not in negative_log:
        raise SystemExit(f'geometry regression probe failed to reject the former title spacing: {profile} (exit {negative.returncode})\n{negative_log[-2500:]}')
    result=subprocess.run([str(root/'.pio/build'/profile/'program')],cwd=directory,env=env,capture_output=True,text=True,timeout=180)
    log=result.stdout+result.stderr;(out/'scenario.log').write_text(log)
    if result.returncode or 'BookSync F36c surfaces PASS' not in log:
        raise SystemExit(f'F36c surfaces failed: {profile}\n{log[-4000:]}')
    if log.count('Series Back PASS:') != 31:
        raise SystemExit('missing per-state Series Back proof')
    unknown = json.loads((out/'status-unknown.json').read_text())
    assert unknown and not any(b['text'] in ('22:00', '100%') for b in unknown)
    # The X3 Library has no Series cards: its plain grouped list is the
    # Library renderer, whose geometry catalog_surface.py checks.
    geometry_states = 31 if profile == 'simulator-X3' else 32
    if log.count('Series text geometry PASS:') != geometry_states:
        raise SystemExit('missing geometry proof for one or more Series states')
    geometry_files = sorted(out.glob('*.geometry.json'))
    if len(geometry_files) != geometry_states: raise SystemExit('missing per-state text geometry')
    for geometry in geometry_files:
        boxes = json.loads(geometry.read_text())
        if not boxes: raise SystemExit(f'empty text geometry: {geometry.name}')
        capture = geometry.with_name(geometry.name.replace('.geometry.json', '.pgm'))
        # Audit round 4: measure the number itself and its caption, not the
        # whole counter group. Shared #117 typography publishes x188/x206;
        # the older #135-only renderer publishes x186/x203 at its own head.
        if profile != 'simulator-X3' and capture.stem in {
                'series-ready', 'series-offline', 'series-incomplete', 'series-saved', 'series-unknown'}:
            reading = next(b for b in boxes if b['text'] == 'reading' and b['layer'] == 0)
            number = next(b for b in boxes if b['text'] == '1' and b['y'] < reading['y'])
            assert number['x'] == 188 and reading['x'] == 206, (profile, capture.stem, number, reading)
        check_header(capture, boxes)
        check_emphasis(capture, boxes, profile)
        check_footer(capture.stem, boxes, profile, capture)
        check_download_layout(capture, boxes)
        for index, a in enumerate(boxes):
            assert a['width'] > 0 and a['height'] > 0, (geometry.name, a)
            for b in boxes[index + 1:]:
                overlap = (a['layer'] == b['layer'] and a['x'] < b['x'] + b['width'] and
                           b['x'] < a['x'] + a['width'] and a['y'] < b['y'] + b['height'] and
                           b['y'] < a['y'] + a['height'])
                assert not overlap, (geometry.name, a, b)
        assert not any(' bytes' in b['text'] for b in boxes if b['layer'] == 1), geometry.name
        for box in boxes:
            if box['text'].casefold() == 'size unknown':
                assert box['text'] == 'Size unknown', (geometry.name, 'specimen label capitalization', box)
    notice = json.loads((out/'series-incomplete-notice.geometry.json').read_text())
    warning = ' '.join(b['text'] for b in notice if b['layer'] == 1 and b['text'] not in ('Back', '› Back'))
    assert warning == 'Saved membership incomplete · Refresh the catalog before downloading', warning
    captures=list(out.glob('*.pgm'))
    if len(captures)!=32:raise SystemExit(f'expected 31 Series states and one Library context: {len(captures)}')
(out/'metrics.json').write_text(json.dumps({'profile':profile,'commit':subprocess.check_output(['git','rev-parse','HEAD'],cwd=root,text=True).strip(),'program_sha256':hashlib.sha256((root/'.pio/build'/profile/'program').read_bytes()).hexdigest(),'series_captures':31,'library_group_context_captures':1,
    'entry_back_navigation_passed':True,'geometry_negative_probe_rejected':True,'geometry_states_checked':geometry_states,'text_box_overlaps':0,'clipped_text_boxes':0,'paint_library_reads':0,'implicit_reader_opens':0,'physical_heap_stack':'Unavailable in native simulator; hardware acceptance remains separate.'},indent=2)+'\n')
print(f'BookSync F36c {profile}: 31 Series states + full Library group context PASS')

# Independently measured mockup element boxes/density; inspect actual pixels.
from parity_elements import audit as audit_elements
# Number-key labels use the retained bold 14px face, not Value's regular-only
# family. Both count states retain the same calibrated 0.8 floor.
if profile == 'x4-pro-simulator':
    references = {'6': 44 / 84, '8': 47 / 96, '9': 46 / 84, '0': 47 / 96}
    for state in ('series-count', 'series-count-invalid'):
        boxes = json.loads((out / (state + '.geometry.json')).read_text())
        _, dimensions, _, pixels = (out / (state + '.pgm')).read_bytes().split(b'\n', 3)
        width, height = map(int, dimensions.split())
        for digit, reference in references.items():
            box = next(b for b in boxes if b['text'] == digit and b['y'] > 500)
            points = [(x, y) for y in range(box['y'], box['y'] + box['height'])
                      for x in range(box['x'], box['x'] + box['width'])
                      if pixels[y * width + x] < 128]
            assert points
            density = len(points) / ((max(x for x, y in points) - min(x for x, y in points) + 1) *
                                     (max(y for x, y in points) - min(y for x, y in points) + 1))
            assert density / reference >= .8, (state, digit, density, reference)
    print('Series number keys: unchanged 0.8 density floor PASS')

profile_key = {'x4-pro-simulator': 'pro', 'x4-classic-simulator': 'classic', 'simulator-X3': 'x3'}[profile]
element_result = audit_elements(root / 'reports' / profile, profile_key, 'series-surfaces')
(out / 'audit3-elements.json').write_text(json.dumps(element_result, indent=2) + '\n')
assert not element_result['failures'], element_result['failures']

from audit4_checks import check as check_audit4
print('Audit4 Series checks:', check_audit4(out, profile, 'series-surfaces'))
