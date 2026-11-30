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
    bottom = max(b['y'] for b in boxes)
    # Caption glyph ascenders can shift measured ink within the same footer line.
    labels = {b['text'] for b in boxes if b['y'] >= bottom - 2}
    leading = ('‹ 1–3 of 8 ›' if state in PAGED else 'Tap to choose'
               if profile == 'x4-pro-simulator' else 'Back · Select · Previous · Next')
    assert labels == {leading, 'BookSync · Series'}, (profile, state, 'footer', labels)
