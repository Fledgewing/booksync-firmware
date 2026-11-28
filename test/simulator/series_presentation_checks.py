"""Check approved Series emphasis and footer text in actual renderer output."""

SECONDARY = {
    'series-ready': 'Download next…',
    'series-offline': 'Download next…',
    'series-incomplete': 'Saved membership incomplete',
    'series-saved': 'Series downloads…',
    'series-unknown': 'Series downloads…',
    'series-not-saved': 'Retry',
    'series-error': 'Retry',
}
PRIMARY = {'series-preview': 'Review files', 'series-offline-preview': 'Connect and download 3'}
PAGED = {'series-ready', 'series-offline', 'series-incomplete', 'series-saved', 'series-unknown'}


def check_emphasis(capture, boxes, profile):
    state = capture.stem
    label = SECONDARY.get(state) or PRIMARY.get(state)
    if label is None:
        return
    box = [b for b in boxes if b['text'].lstrip('› ') == label][-1]
    # Sample blank button interior below the measured text, not a glyph or
    # outline. A touch primary is filled; secondary and button profiles aren't.
    x, y = box['x'] + box['width'] // 2, box['y'] + box['height'] + 4
    with capture.open('rb') as image:
        assert image.readline().strip() == b'P5'
        width, height = map(int, image.readline().split())
        assert image.readline().strip() == b'255'
        pixels = image.read()
    assert len(pixels) == width * height and 0 <= x < width and 0 <= y < height
    filled = state in PRIMARY and profile == 'x4-pro-simulator'
    assert pixels[y * width + x] == (0 if filled else 255), (profile, state, 'button emphasis')


def check_footer(state, boxes, profile):
    bottom = max(b['y'] for b in boxes)
    # Caption glyph ascenders can shift measured ink within the same footer line.
    labels = {b['text'] for b in boxes if b['y'] >= bottom - 2}
    leading = ('‹ 1–3 of 8 ›' if state in PAGED else 'Tap to choose'
               if profile == 'x4-pro-simulator' else 'Back · Select · Previous · Next')
    assert labels == {leading, 'BookSync · Series'}, (profile, state, 'footer', labels)
