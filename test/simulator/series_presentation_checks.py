"""Check approved Series emphasis and footer text in actual renderer output."""

SECONDARY = {
    'series-ready': 'Download next…',
    'series-offline': 'Download next…',
    'series-incomplete': 'Saved membership incomplete',
    'series-saved': 'Series downloads…',
    'series-unknown': 'Series downloads…',
    'series-not-saved': 'Retry',
    'series-error': 'Retry',
    'series-preview': 'Review files',
    'series-offline-preview': 'Connect and download 3',
    'series-gap': 'Review files',
    'series-preview-ten': 'Review files',
    'series-count': 'Review',
    'series-count-invalid': 'Review',
    'series-review': 'Start downloads',
}
PAGED = {'series-ready', 'series-offline', 'series-incomplete', 'series-saved', 'series-unknown'}


def read_pixels(capture):
    with capture.open('rb') as image:
        assert image.readline().strip() == b'P5'
        width, height = map(int, image.readline().split())
        assert image.readline().strip() == b'255'
        pixels = image.read()
    assert len(pixels) == width * height
    return width, height, pixels


def check_header(capture, boxes):
    title = min((b for b in boxes if b['text'] in ('Series', 'Library')), key=lambda b: b['y'])
    links = [b for b in boxes if b['text'] == 'Back' and b['x'] < title['x']
             and b['y'] < title['y'] + title['height']]
    assert len(links) == 1, (capture.stem, 'plain Back link missing')
    back = links[0]
    for label in ('22:00', '100%'):
        values = [b for b in boxes if b['text'] == label]
        assert len(values) == 1 and values[0]['y'] + values[0]['height'] < back['y'], (capture.stem, label)
    width, height, pixels = read_pixels(capture)
    assert back['x'] + back['width'] < title['x']
    # Same-word specimen: Back has 95 ink pixels in 28x9 tight bounds.
    # The old Value role renders only 101/(31*11), below the 0.8 floor.
    ink = [(x, y) for y in range(back['y'], back['y'] + back['height'])
           for x in range(back['x'], back['x'] + back['width']) if pixels[y * width + x] < 128]
    assert ink, (capture.stem, 'Back label ink missing')
    density = len(ink) / ((max(x for x, y in ink) - min(x for x, y in ink) + 1) *
                          (max(y for x, y in ink) - min(y for x, y in ink) + 1))
    assert density / (95 / (28 * 9)) >= .8, (capture.stem, 'Back label weight', density)
    # Only the link's measured glyph ink belongs in this part of the header.
    # A surrounding capsule leaves black pixels in the whitespace and fails.
    arrow_ink = False
    for y in range(max(0, back['y'] - 16), min(height, back['y'] + back['height'] + 16)):
        for x in range(max(0, back['x'] - 30), title['x'] - 4):
            if back['x'] - 1 <= x <= back['x'] + back['width'] and back['y'] - 1 <= y <= back['y'] + back['height']:
                continue
            if back['x'] - 26 <= x <= back['x'] - 10 and back['y'] - 4 <= y <= back['y'] + back['height'] + 4:
                arrow_ink |= pixels[y * width + x] == 0
                continue
            assert pixels[y * width + x] == 255, (capture.stem, 'Back link has surrounding ink', x, y)
    assert arrow_ink, (capture.stem, 'Back chevron missing')


def check_emphasis(capture, boxes, profile):
    state = capture.stem
    label = SECONDARY.get(state)
    if label is None:
        return
    box = [b for b in boxes if b['text'].lstrip('› ') == label][-1]
    # Sample blank button interior below the measured text, not a glyph or
    # outline. Every approved preview and page action here is secondary.
    x, y = box['x'] + box['width'] // 2, box['y'] + box['height'] + 4
    width, height, pixels = read_pixels(capture)
    assert 0 <= x < width and 0 <= y < height
    assert pixels[y * width + x] == 255, (profile, state, 'secondary button emphasis')


def check_footer(state, boxes, profile):
    # The device branch uses the native kit policy: touch screens reserve no
    # footer; bezel screens paint one centered, fitted hint instead of the old
    # pair of separate specimen labels. Geometry is still checked per glyph.
    if profile == 'x4-pro-simulator':
        assert not any(b['text'] == 'BookSync · Series' for b in boxes), (state, 'unexpected touch footer')
        return
    leading = '‹ 1–3 of 8 ›' if state in PAGED else 'Back · Select · Previous · Next'
    bottom = max(b['y'] for b in boxes)
    labels = [b['text'] for b in boxes if b['y'] >= bottom - 2]
    assert len(labels) == 1 and labels[0].startswith(leading), (profile, state, 'native footer', labels)
    assert labels[0].endswith('BookSync · Series') or labels[0].endswith('…'), (profile, state, labels)


def check_download_layout(capture, boxes):
    """Check specimen insets and alignment from actual rendered ink."""
    state = capture.stem
    width, height, pixels = read_pixels(capture)

    def ink(box):
        points = [(x, y) for y in range(box['y'], min(height, box['y'] + box['height']))
                  for x in range(box['x'], min(width, box['x'] + box['width']))
                  if pixels[y * width + x] == 0]
        assert points, (state, box)
        return (min(x for x, y in points), min(y for x, y in points),
                max(x for x, y in points) + 1, max(y for x, y in points) + 1)

    if state in PAGED:
        heading = next(b for b in boxes if b['text'] in ('Download the next 3', 'Series downloads'))
        # Native headers have a different height from the retired specimen.
        # Retain the card's own approved inset rather than an absolute screen Y.
        border = max(y for y in range(heading['y'] - 40, heading['y'])
                     if sum(pixels[y * width + x] == 0 for x in range(32, width - 32)) >= width - 72)
        assert 23 <= ink(heading)[1] - border <= 32, (state, 'card heading inset', ink(heading), border)
        if state in ('series-saved', 'series-unknown'):
            helper = next(b for b in boxes if b['y'] > heading['y'] and
                          b['text'] in ('Every remaining book is on this device.',
                                        'Device state not saved'))
            bounds = ink(helper)
            assert 50 <= bounds[1] - ink(heading)[1] <= 62, (state, 'helper position', bounds)
            assert bounds[3] - bounds[1] >= 13, (state, 'body helper size', bounds)
    if state in ('series-count', 'series-count-invalid'):
        # The download icon shares the Count heading's 30px inset, not the
        # generic modal's 18px inset. This crop contains only icon ink.
        title = next(b for b in boxes if b['layer'] == 1 and b['text'].startswith('Download how many?'))
        points = [(x, y) for y in range(title['y'] - 2, title['y'] + 34) for x in range(width - 49, width - 20)
                  if pixels[y * width + x] == 0]
        assert points and 0 <= min(y for x, y in points) - title['y'] <= 8, (state, 'count icon alignment', points[:1])
    if state == 'series-review':
        value = next(b for b in boxes if b['layer'] == 1 and b['text'] == 'Configured Books folder')
        previous = next(b for b in boxes if b['layer'] == 1 and b['text'] == 'No supported file · will fail')
        assert abs(value['y'] - previous['y'] - 49) <= 1, (state, 'destination row spacing', value, previous)
        # Same right inset as the three file-value rows (16+18+5).
        assert abs(value['x'] + value['width'] - (width - 39)) <= 1, (state, 'destination right alignment', value)
        divider_y = value['y'] + 29
        assert all(pixels[divider_y * width + x] == 0 for x in range(34, width - 33)), (state, 'destination divider')
