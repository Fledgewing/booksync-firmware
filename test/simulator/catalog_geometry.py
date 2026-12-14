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
    # Back is the same outlined capsule as every native header: its traced
    # rect must be the drawn outline, so a tap lands where the capsule is.
    if any(pixels[b*width+x+w//2] != 0 for b in (y, y+h-1)):
        return ['Back capsule outline does not match its traced rect']
    return []


def ink_bounds(box, width, height, pixels):
    x, y, w, h = box
    points = [(a, b) for b in range(max(0, y), min(height, y+h))
              for a in range(max(0, x), min(width, x+w)) if pixels[b*width+a] == 0]
    if not points:
        return None
    return (min(a for a, b in points), min(b for a, b in points),
            max(a for a, b in points), max(b for a, b in points))


def saved_list_violations(state, data, width, height, pixels):
    errors = []
    if state in ('lists', 'scope', 'list-back'):
        labels = [v for v in data['texts'] if v['label'] == '‹ Back' and v['layer'] == 0]
        if len(labels) != 1:
            errors.append('missing complete header Back label')
        else:
            ink = ink_bounds(labels[0]['ink'], width, height, pixels)
            # A chevron by itself must not stand in for the complete Back control.
            if not ink or ink[2] - ink[0] < 25:
                errors.append('header Back control has missing word ink')
    if state == 'lists':
        for title, value in [('Short reads', '84 books ›'), ('Unread fiction', '132 books ›'),
                             ('Weekend shelf', '26 books ›')]:
            left = [v for v in data['texts'] if v['label'] == title]
            right = [v for v in data['texts'] if v['label'] == value]
            if len(left) != 1 or len(right) != 1:
                errors.append('missing saved-list title or count: ' + title)
                continue
            a = ink_bounds(left[0]['ink'], width, height, pixels)
            b = ink_bounds(right[0]['ink'], width, height, pixels)
            if not a or not b or b[0] - a[2] < 12:
                errors.append('saved-list title/count lack a clear gap: ' + title)
    return errors


def check(directory):
    paths = sorted(Path(directory).glob('*.geometry.json'))
    if len(paths) != 32:
        raise AssertionError(f'expected 32 production scene traces, got {len(paths)}')
    errors = []
    boxes = controls = 0
    for path in paths:
        data = json.loads(path.read_text())
        if 'screen' not in data:
            errors.append(path.stem + ': missing renderer framebuffer dimensions')
        boxes += len(data['texts'])
        errors += [path.stem + ': ' + value for value in violations(data)]
        if 'back_link' not in data:
            errors.append(path.stem + ': missing Back capsule evidence')
        if 'controls' not in data:
            errors.append(path.stem + ': missing rounded-control evidence')
        pgm = path.with_name(path.name.replace('.geometry.json', '.pgm')).read_bytes().split(b'\n', 3)
        assert pgm[0] == b'P5' and pgm[2] == b'255'
        width, height = map(int, pgm[1].split())
        assert len(pgm[3]) == width * height
        errors += [path.stem + ': ' + value for value in saved_list_violations(path.stem.removesuffix('.geometry'), data, width, height, pgm[3])]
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
    def test_saved_header_rejects_arrow_without_back_word(self):
        v = self.value((2, 2, 44, 20)); v['label'] = '‹ Back'
        data = dict(texts=[v]); pixels = bytearray([255] * 6400)
        for x in range(3, 9): pixels[4*80+x] = 0
        self.assertTrue(saved_list_violations('scope', data, 80, 80, pixels))
        pixels[4*80+40] = 0
        self.assertFalse(saved_list_violations('scope', data, 80, 80, pixels))

    def test_saved_lists_reject_labels_running_together(self):
        values = []
        pixels = bytearray([255] * 6400)
        for row, (title, count) in enumerate([('Short reads', '84 books ›'),
                                             ('Unread fiction', '132 books ›'),
                                             ('Weekend shelf', '26 books ›')]):
            for label, x in [(title, 1), (count, 40)]:
                v = self.value((x, row*10, 20, 8)); v['label'] = label; values.append(v)
                pixels[(row*10+3)*80+x+5] = 0
        back = self.value((1, 40, 45, 8)); back['label'] = '‹ Back'; values.append(back)
        pixels[43*80+2] = pixels[43*80+40] = 0
        self.assertFalse(saved_list_violations('lists', dict(texts=values), 80, 80, pixels))
        values[1]['ink'] = (10, 0, 20, 8)
        pixels[3*80+15] = 0
        self.assertTrue(saved_list_violations('lists', dict(texts=values), 80, 80, pixels))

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

    def test_back_capsule_outline_matches_traced_rect(self):
        data = dict(texts=[self.value((2, 3, 3, 2))], back_link=(1, 1, 6, 6))
        pixels = bytearray([255] * 64)
        pixels[3*8+3] = 0  # Text alone, no outline: the rect is not the capsule.
        self.assertTrue(back_link_violations(data, 8, 8, pixels))
        pixels[1*8+4] = 0  # Top and bottom midpoints of the capsule outline.
        pixels[6*8+4] = 0
        self.assertFalse(back_link_violations(data, 8, 8, pixels))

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
