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
    # Series pages share the BookSync header: one large outlined Back capsule
    # at the top left, the page title once beside it, and no small status
    # strip above it. The catalog-owned grouped page is checked by
    # catalog_geometry.py instead.
    if capture.stem == 'series-group-context':
        return
    titles = [b for b in boxes if b['text'] == 'Series' and b['layer'] == 0]
    assert titles, (capture.stem, 'Series title missing')
    title = min(titles, key=lambda b: b['y'])
    links = [b for b in boxes if b['text'].endswith('Back') and b['layer'] == 0 and b['x'] < title['x']
             and b['y'] < title['y'] + title['height']]
    assert len(links) == 1, (capture.stem, 'Back capsule label missing')
    back = links[0]
    # Ink height of the bold Label face (no descenders), same as every other Back.
    assert back['height'] >= 15, (capture.stem, 'Back label too small', back)
    assert back['y'] >= 24, (capture.stem, 'Back crammed against the top edge', back)
    assert not [b for b in boxes if b['text'] in ('22:00', '100%')], (capture.stem, 'small status strip')
    width, height, pixels = read_pixels(capture)
    # The capsule outline crosses the column under the label's centre, just
    # above and below the label box.
    cx = back['x'] + back['width'] // 2
    above = [y for y in range(max(0, back['y'] - 16), back['y']) if pixels[y * width + cx] == 0]
    below = [y for y in range(back['y'] + back['height'], min(height, back['y'] + back['height'] + 16))
             if pixels[y * width + cx] == 0]
    assert above and below, (capture.stem, 'Back capsule outline missing')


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
        # The card heading's ink starts near the top of its own line box,
        # wherever the page header leaves the card.
        top = ink(heading)[1]
        assert heading['y'] <= top <= heading['y'] + 10, (state, 'card heading inset', ink(heading))
        if state in ('series-saved', 'series-unknown'):
            helper = next(b for b in boxes if b['y'] > heading['y'] and
                          b['text'] in ('Every remaining book is on this device.',
                                        'Device state not saved'))
            bounds = ink(helper)
            assert 48 <= bounds[1] - top <= 62, (state, 'helper position', bounds, top)
            assert bounds[3] - bounds[1] >= 13, (state, 'body helper size', bounds)
    if state in ('series-count', 'series-count-invalid'):
        # The download icon shares the Count heading's 30px inset, not the
        # generic modal's 18px inset. This crop contains only icon ink.
        title = next(b for b in boxes if b['layer'] == 1 and b['text'].startswith('Download how many?'))
        points = [(x, y) for y in range(title['y'] - 2, title['y'] + 34) for x in range(width - 49, width - 20)
                  if pixels[y * width + x] == 0]
        # The icon top sits level with the heading's first line, wherever the
        # page header leaves the modal.
        assert points and title['y'] <= min(y for x, y in points) <= title['y'] + 10, (state, 'count icon inset', points[:1])
    if state == 'series-review':
        value = next(b for b in boxes if b['layer'] == 1 and b['text'] == 'Configured Books folder')
        previous = next(b for b in boxes if b['layer'] == 1 and b['text'] == 'No supported file · will fail')
        assert abs(value['y'] - previous['y'] - 49) <= 1, (state, 'destination row spacing', value, previous)
        # Same right inset as the three file-value rows (16+18+5).
        assert abs(value['x'] + value['width'] - (width - 39)) <= 1, (state, 'destination right alignment', value)
        divider_y = value['y'] + 29
        assert all(pixels[divider_y * width + x] == 0 for x in range(34, width - 33)), (state, 'destination divider')
