#!/usr/bin/env python3
"""Validate production Library text geometry, including inactive modal backgrounds."""
import itertools
import json
from pathlib import Path
import sys
import unittest


def contains(outer, inner):
    x, y, w, h = outer
    a, b, c, d = inner
    return c > 0 and d > 0 and a >= x and b >= y and a + c <= x + w and b + d <= y + h


def overlaps(a, b):
    x, y, w, h = a
    p, q, r, s = b
    return min(x+w, p+r) > max(x, p) and min(y+h, q+s) > max(y, q)


def violations(data, screen=None):
    screen = screen or data.get("screen", (0, 0, 100, 100))
    errors = []
    if data.get('capacity_exhausted'):
        errors.append('production trace capacity exhausted')
    values = data['texts']
    if not values:
        errors.append('empty production trace')
    for value in values:
        for name, container in [('slot', value['slot']), ('container', value['container']), ('screen', screen)]:
            if not contains(container, value['ink']):
                errors.append(f"{value['label']!r} leaves {name}: {value['ink']} / {container}")
    for a, b in itertools.combinations(values, 2):
        if a['layer'] == b['layer'] and overlaps(a['ink'], b['ink']):
            errors.append(f"overlap: {a['label']!r} {a['ink']} / {b['label']!r} {b['ink']}")
    return errors


def control_violations(data, width, height, pixels):
    errors = []
    layer = max((v['layer'] for v in data['texts']), default=0)
    if data.get('controls_exhausted'):
        errors.append('control trace capacity exhausted')
    for c in data.get('controls', []):
        if c['layer'] != layer:
            continue  # A dialog intentionally occludes/dims background controls.
        x, y, w, h = c['bounds']
        if not contains((0, 0, width, height), (x, y, w, h)):
            errors.append(f'control leaves screen: {c}')
            continue
        corners = [pixels[b * width + a] == 0 for a, b in ((x, y), (x+w-1, y), (x, y+h-1), (x+w-1, y+h-1))]
        if c.get('rounded', True) and any(corners):
            errors.append(f'capsule has square ink corners: {c}')
        if not c.get('rounded', True) and not all(corners):
            errors.append(f'square action has rounded/missing corners: {c}')
        quarter = min(w, h)//4
        # The canonical external focus ring can cross these near-corner probes.
        # Unfocused variants assert the radius; all variants still require clear
        # corners and the control's own outlined top edge.
        if c.get('rounded', True) and not c.get('focused', False) and any(pixels[y * width + a] == 0 for a in (x + quarter, x + w - 1 - quarter)):
            errors.append(f'control is not a full rounded capsule: {c}')
        if pixels[y * width + x + w//2] != 0:
            errors.append(f'control has no outlined top edge: {c}')
    return errors


def back_link_violations(data, width, height, pixels):
    # Modal scenes intentionally dim their background; test the visible header.
    if max((v['layer'] for v in data['texts']), default=0):
        return []
    box = data['back_link']
    if not contains((0, 0, width, height), box):
        return [f'Back link leaves screen: {box}']
    x, y, w, h = box
    if any(pixels[b*width+a] == 0 for b in (y, y+h-1) for a in range(x, x+w)):
        return ['plain Back link has an outlined top/bottom edge']
    return []


def check(directory):
    paths = sorted(Path(directory).glob('*.geometry.json'))
    if len(paths) != 30:
        raise AssertionError(f'expected 30 production scene traces, got {len(paths)}')
    errors = []
    boxes = controls = 0
    for path in paths:
        data = json.loads(path.read_text())
        if 'screen' not in data:
            errors.append(path.stem + ': missing renderer framebuffer dimensions')
        boxes += len(data['texts'])
        errors += [path.stem + ': ' + value for value in violations(data)]
        if 'back_link' not in data:
            errors.append(path.stem + ': missing plain Back link evidence')
        if 'controls' not in data:
            errors.append(path.stem + ': missing rounded-control evidence')
        pgm = path.with_name(path.name.replace('.geometry.json', '.pgm')).read_bytes().split(b'\n', 3)
        assert pgm[0] == b'P5' and pgm[2] == b'255'
        width, height = map(int, pgm[1].split())
        assert len(pgm[3]) == width * height
        errors += [path.stem + ': ' + value for value in control_violations(data, width, height, pgm[3])]
        if 'back_link' in data:
            errors += [path.stem + ': ' + value for value in back_link_violations(data, width, height, pgm[3])]
        layer = max((v['layer'] for v in data['texts']), default=0)
        controls += sum(c['layer'] == layer for c in data.get('controls', []))
    (Path(directory) / 'geometry-result.json').write_text(json.dumps({
        'states': len(paths), 'text_boxes': boxes, 'visible_controls': controls, 'violations': errors,
        'source': 'production scaled glyph advances, line boxes, slots and owning panels',
        'modal_layers': 'check each layer independently; intentional occlusion is not text overlap'
    }, indent=2)+'\n')
    if errors:
        raise AssertionError('\n'.join(errors))
    print(f'Library geometry PASS: {len(paths)} states / {boxes} production text boxes')


class GuardTests(unittest.TestCase):
    def value(self, ink, layer=0, slot=(0, 0, 100, 100)):
        return dict(label='measured text', ink=ink, slot=slot, container=(0, 0, 100, 100), layer=layer)
    def test_raster_rejects_square_controls_and_missing_outline(self):
        data = dict(texts=[self.value((0, 0, 1, 1))], controls=[dict(bounds=(1, 1, 6, 6), layer=0)])
        pixels = bytearray([255] * 64)
        pixels[1*8+4] = 0
        self.assertFalse(control_violations(data, 8, 8, pixels))
        pixels[1*8+1] = 0
        self.assertTrue(control_violations(data, 8, 8, pixels))
        pixels[1*8+1] = 255
        pixels[1*8+2] = 0
        self.assertTrue(control_violations(data, 8, 8, pixels))
        pixels[1*8+2] = 255
        pixels[1*8+4] = 255
        self.assertTrue(control_violations(data, 8, 8, pixels))

    def test_plain_back_link_rejects_capsule_outline(self):
        data = dict(texts=[self.value((2, 3, 3, 2))], back_link=(1, 1, 6, 6))
        pixels = bytearray([255] * 64)
        pixels[3*8+3] = 0  # Text ink inside the link is allowed.
        self.assertFalse(back_link_violations(data, 8, 8, pixels))
        pixels[1*8+4] = 0  # A rounded capsule's top midpoint must fail.
        self.assertTrue(back_link_violations(data, 8, 8, pixels))

    def test_square_action_rejects_rounded_or_missing_corners(self):
        data = dict(texts=[self.value((0, 0, 1, 1))], controls=[dict(bounds=(1, 1, 6, 6), layer=0, rounded=False)])
        pixels = bytearray([255] * 64)
        for x, y in ((1, 1), (6, 1), (1, 6), (6, 6), (4, 1)):
            pixels[y*8+x] = 0
        self.assertFalse(control_violations(data, 8, 8, pixels))
        pixels[1*8+1] = 255
        self.assertTrue(control_violations(data, 8, 8, pixels))

    def test_external_focus_does_not_hide_square_corners(self):
        data = dict(texts=[self.value((0, 0, 1, 1))], controls=[dict(bounds=(1, 1, 6, 6), layer=0, focused=True)])
        pixels = bytearray([255] * 64)
        pixels[1*8+4] = pixels[1*8+2] = 0
        self.assertFalse(control_violations(data, 8, 8, pixels))
        pixels[1*8+1] = 0
        self.assertTrue(control_violations(data, 8, 8, pixels))

    def test_detects_overlap(self):
        self.assertTrue(violations(dict(texts=[self.value((0, 0, 25, 20)), self.value((24, 0, 30, 20))])))
    def test_detects_clipping_and_parent_escape(self):
        self.assertTrue(violations(dict(texts=[self.value((90, 0, 20, 20))])))
        self.assertTrue(violations(dict(texts=[self.value((0, 0, 50, 20), slot=(0, 0, 49, 20))])))
    def test_accepts_touching_edges_and_separate_modal_layer(self):
        self.assertFalse(violations(dict(texts=[self.value((0, 0, 25, 20)), self.value((25, 0, 30, 20)), self.value((0, 0, 25, 20), layer=1)])))
    def test_rejects_zero_advance_missing_glyphs(self):
        self.assertTrue(violations(dict(texts=[self.value((20, 10, 0, 20))])))
    def test_uses_runtime_x3_dimensions(self):
        value = self.value((480, 760, 20, 19), slot=(0, 0, 528, 792))
        value['container'] = (3, 9, 522, 780)
        self.assertFalse(violations(dict(screen=(0, 0, 528, 792), texts=[value])))
        self.assertTrue(violations(dict(screen=(0, 0, 480, 800), texts=[value])))
    def test_rejects_missing_and_truncated_traces(self):
        self.assertTrue(violations(dict(texts=[])))
        self.assertTrue(violations(dict(texts=[self.value((0, 0, 10, 10))], capacity_exhausted=True)))


if __name__ == '__main__':
    if '--self-test' in sys.argv:
        unittest.main(argv=[sys.argv[0]])
    else:
        check(sys.argv[1])
