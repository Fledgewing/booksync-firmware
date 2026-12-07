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
            # Native header: 24px status band + 7px inset + a 44px
            # Back target, with the same full 25px chevron as the device.
            if back['x'] - 28 <= x < back['x'] - 3 and 41 <= y < 66:
                arrow_ink |= pixels[y * width + x] == 0
                continue
            assert pixels[y * width + x] == 255, (capture.stem, 'Back link has surrounding ink', x, y)
    assert arrow_ink, (capture.stem, 'Back chevron missing')


def check_emphasis(capture, boxes, profile):
    state = capture.stem
    label = SECONDARY.get(state)
    if label is None:
        return
    matches = [b for b in boxes if b['text'].lstrip('› ') == label]
    assert matches, (profile, state, 'complete action label missing', label)
    box = matches[-1]
    # Sample blank button interior below the measured text, not a glyph or
    # outline. Every approved preview and page action here is secondary.
    x, y = box['x'] + box['width'] // 2, box['y'] + box['height'] + 4
    width, height, pixels = read_pixels(capture)
    assert 0 <= x < width and 0 <= y < height
    assert pixels[y * width + x] == 255, (profile, state, 'secondary button emphasis')


def check_footer(state, boxes, profile, capture):
    if profile == 'x4-pro-simulator':
        # Touch has a zero-height footer and lends that space to content
        # (including the numeric keypad). Explicitly reject old footer copy.
        assert not any('BookSync · Series' in b['text'] or b['text'] == 'Tap to choose' or
                       b['text'].startswith('‹ 1–3 of 8 ›') for b in boxes), (state, 'touch footer hints returned')
        return
    bottom = max(b['y'] for b in boxes)
    # Caption glyph ascenders can shift measured ink within the same footer line.
    labels = {b['text'] for b in boxes if b['y'] >= bottom - 2}
    leading = ('‹ 1–3 of 8 ›' if state in PAGED else 'Tap to choose'
               if profile == 'x4-pro-simulator' else 'Back · Select · Previous · Next')
    assert labels == {leading + ' · BookSync · Series'}, (profile, state, 'footer', labels)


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
        # Specimen card-heading ink begins at 248..251 on all profiles.
        assert 261 <= ink(heading)[1] <= 271, (state, 'card heading inset', ink(heading))
        if state in ('series-saved', 'series-unknown'):
            helper = next(b for b in boxes if b['y'] > heading['y'] and
                          b['text'] in ('Every remaining book is on this device.',
                                        'Device state not saved'))
            bounds = ink(helper)
            assert 315 <= bounds[1] <= 326, (state, 'helper position', bounds)
            assert bounds[3] - bounds[1] >= 13, (state, 'body helper size', bounds)
    if state in ('series-count', 'series-count-invalid'):
        # The download icon shares the Count heading's 30px inset, not the
        # generic modal's 18px inset. This crop contains only icon ink.
        title = next(b for b in boxes if b['layer'] == 1 and b['text'].startswith('Download how many?'))
        points = [(x, y) for y in range(title['y'] - 2, title['y'] + 34) for x in range(width - 49, width - 20)
                  if pixels[y * width + x] == 0]
        assert points and 130 <= min(y for x, y in points) <= 138, (state, 'count icon inset', points[:1])
    if state == 'series-review':
        value = next(b for b in boxes if b['layer'] == 1 and b['text'] == 'Configured Books folder')
        previous = next(b for b in boxes if b['layer'] == 1 and b['text'] == 'No supported file · will fail')
        assert abs(value['y'] - previous['y'] - 49) <= 1, (state, 'destination row spacing', value, previous)
        # Same right inset as the three file-value rows (16+18+5).
        assert abs(value['x'] + value['width'] - (width - 39)) <= 1, (state, 'destination right alignment', value)
        divider_y = value['y'] + 29
        assert all(pixels[divider_y * width + x] == 0 for x in range(34, width - 33)), (state, 'destination divider')
