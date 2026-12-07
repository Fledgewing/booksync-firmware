"""Measure approved Library/Series elements in actual capture pixels.

Expected boxes come from the pinned mockup and independent audit3, not native
layout constants. Text traces locate complete runs; ink bounds are measured
again from pixels. Shadow checks inspect non-text strips and their lightness.
"""
import argparse
import json
from pathlib import Path
from PIL import Image

ROOT = Path(__file__).resolve().parents[2]
SPEC = ROOT / 'test/simulator/fixtures/catalog-series-audit3.json'
PROFILES = {'pro': 'x4-pro-simulator', 'classic': 'x4-classic-simulator', 'x3': 'simulator-X3'}


def panel_bounds(image):
    edges = []
    pixels = image.load()
    for y in range(100, image.height - 45):
        start = None
        for x in range(image.width + 1):
            dark = x < image.width and pixels[x, y] < 128
            if dark and start is None:
                start = x
            if not dark and start is not None:
                if x - start >= image.width * .8:
                    edges.append((y, start, x))
                start = None
    assert len(edges) >= 2, 'missing modal outline'
    top, bottom = edges[0], edges[-1]
    # A rounded top edge is shorter than the actual panel. Recover its outer
    # x edges from the long vertical strokes instead of shrinking the box by
    # the corner radius (which would hide corner changes in the audit ledger).
    columns = []
    for x in range(image.width):
        longest = run = 0
        for y in range(top[0], bottom[0] + 1):
            run = run + 1 if pixels[x, y] < 128 else 0
            longest = max(longest, run)
        if longest >= (bottom[0] + 1 - top[0]) * .55:
            columns.append(x)
    assert columns, 'missing vertical panel outline'
    return (min(columns), top[0], max(columns) + 1, bottom[0] + 1)


def ink(image, box):
    crop = image.crop(box)
    mask = crop.point(lambda p: 255 if p < 128 else 0)
    bounds = mask.getbbox()
    assert bounds, ('missing ink', box)
    return [bounds[0] + box[0], bounds[1] + box[1], bounds[2] + box[0], bounds[3] + box[1]], mask


def mean(image, box):
    histogram = image.crop(box).histogram()
    count = sum(histogram)
    assert count
    return sum(value * count for value, count in enumerate(histogram)) / count


def native_shift(record, image):
    # Pinned device migration: header 58 -> 74 physical pixels. Interactive
    # touch footers retain 48px (Library) or grow 37 -> 44px (Series). The original
    # mockup measurements stay immutable in their 480x800 coordinate frame.
    # Catalog dialogs retain their explicit catalogRect center.
    if record.get('row', '').startswith('download-'):
        return 0
    footer = 37
    touch_delta = footer - max(footer, 44) if record.get('profile') == 'pro' else 0
    return (16 + image.height - 800 + touch_delta) / 2


def measure(record, image, boxes, native_frame=False):
    expected = record['expected']
    if 'mockup_shadow' in expected:
        left, top, right, bottom = panel_bounds(image)
        # CSS box-shadow: 5px 5px 0 #999. Area-averaged ordered 1-bit
        # dithering is quantized, so compare lightness as well as presence.
        size = expected['mockup_shadow']
        offset_x = expected.get('shadow_offset_x', size)
        radius = int(expected.get('shadow_radius', 0))
        gray = expected.get('shadow_gray', 153)
        lower = mean(image, (left + offset_x + radius, bottom, right + offset_x - radius, bottom + size))
        side = mean(image, (right, top + size, right + offset_x, bottom + size)) if offset_x else None
        outside = mean(image, (left + radius, bottom + size, right - radius, bottom + 2 * size))
        target_top, target_bottom = expected['mockup_modal_edges']
        reflow = record.get('profile') == 'x3' and image.size != (480, 800)
        if native_frame:
            target_center = (target_top[0] + target_bottom[0]) / 2 + native_shift(record, image)
            assert abs((top + bottom - 1) / 2 - target_center) <= 4, ('native panel center', top, bottom, target_center)
        elif not reflow:
            assert abs(top - target_top[0]) <= 4 and abs(bottom - 1 - target_bottom[0]) <= 4, ('panel offset', top, bottom, target_top, target_bottom)
        assert abs(lower - gray) <= 20 and (side is None or abs(side - gray) <= 20), ('shadow missing/wrong tone', lower, side, gray)
        assert outside > 215, ('shadow extends beyond five pixels', outside)
        return {'panel': [left, top, right, bottom], 'shadow_width': size,
                'shadow_bottom_mean': lower, 'shadow_right_mean': side, 'outside_shadow_mean': outside,
                'top_delta': top - target_top[0], 'bottom_delta': bottom - 1 - target_bottom[0],
                'position_rule': 'native viewport reflow; four-pixel center limit' if native_frame else 'accepted X3 viewport reflow' if reflow else 'four-pixel offset limit'}
    if 'mockup_density' in expected:
        header = next((b for b in boxes if b.get('text') == 'Library' and b['y'] < 100), None) if native_frame else None
        crop = (header['x'], header['y'], header['x'] + header['width'], header['y'] + header['height']) if header else (90, 35, 181, 73)
        bounds, mask = ink(image, crop)
        pixels = sum(mask.histogram()[1:])
        density = pixels / ((bounds[2] - bounds[0]) * (bounds[3] - bounds[1]))
        ratio = density / expected['mockup_density']
        assert ratio >= .8, ('grouped header weight below calibrated floor', ratio)
        return {'ink': bounds, 'dark_pixels': pixels, 'density_ratio': ratio}
    word = expected['word']
    runs = [b for b in boxes if word in b.get('text', b.get('label', ''))]
    # Back appears in header/footer/background too: the measured run nearest
    # the specimen is the action, without relying on the native scene code.
    target = list(expected['mockup_ink_bbox'])
    if native_frame:
        page = record.get('row') in ('series-ready', 'series-offline', 'series-incomplete', 'series-saved', 'series-unknown')
        shift = 16 if page else native_shift(record, image)
        target[1] += shift
        target[3] += shift
    run = min(runs, key=lambda b: abs(b['y'] - target[1]))
    box = (run['x'], run['y'], run['x'] + run['width'], run['y'] + run['height'])
    bounds, _ = ink(image, box)
    delta = bounds[1] - target[1]
    assert abs(delta) <= 4, ('element offset beyond acceptance', word, bounds, target, delta)
    if word == 'Glass':
        # A clipped CSS row's border remains below the viewport. It must not
        # be moved up beneath/through the last title when the row is clipped.
        for y in range(bounds[1], bounds[3] + 6):
            dark = sum(image.getpixel((x, y)) < 128 for x in range(34, 445))
            assert dark < 350, ('extra clipped-row divider', y, dark)
    return {'word': word, 'ink': bounds, 'mockup_ink': target, 'vertical_delta': delta}


def audit(reports, profile, only_suite=None, native_frame=False):
    results = []
    failures = []
    for item in json.loads(SPEC.read_text())['records']:
        if item['profile'] != profile:
            continue
        row = item['row']
        suite = 'catalog-surface' if row.startswith('download-') else 'series-surfaces'
        if only_suite and suite != only_suite:
            continue
        image = Image.open(reports / suite / (row + '.pgm')).convert('L')
        boxes = json.loads((reports / suite / (row + '.geometry.json')).read_text())
        if isinstance(boxes, dict):
            boxes = boxes['texts']
        try:
            values = measure(item, image, boxes, native_frame)
            results.append(dict(row=row, profile=profile, passed=True, **values))
        except AssertionError as error:
            failures.append(dict(row=row, profile=profile, error=str(error)))
    return {'measurements': results, 'failures': failures}


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('profile', choices=PROFILES)
    parser.add_argument('--reports', type=Path)
    parser.add_argument('--out', type=Path)
    args = parser.parse_args()
    reports = args.reports or ROOT / 'reports' / PROFILES[args.profile]
    result = audit(reports, args.profile)
    target = args.out or reports / 'audit3-elements.json'
    target.write_text(json.dumps(result, indent=2) + '\n')
    print(f"audit3 elements {args.profile}: {len(result['measurements'])} pass / {len(result['failures'])} fail")
    for error in result['failures']:
        print(error)
    raise SystemExit(bool(result['failures']))
