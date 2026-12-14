"""Round-four checks: Download focus and the Series reading counter."""
import json
from PIL import Image

DOWNLOADS = ('download-options', 'download-offline', 'download-progress',
             'download-unknown', 'download-failed', 'download-canceled', 'download-login')
SERIES = ('series-ready', 'series-offline', 'series-incomplete', 'series-saved', 'series-unknown')


def check_download(image, data):
    background = [t for t in data['texts'] if t['layer'] == 0]
    assert not any(t['label'] == '>' for t in background), 'background selection marker'
    title = next(t for t in background if t['label'] == 'Glasswater')
    assert title['slot'][0] == (20 if image.width == 528 else 75), ('background selected-row indentation', title)
    # The left focus stroke is exposed above every Download sheet. Detect faded
    # gray ink too: checking only black would miss the original defect.
    assert all(image.getpixel((12, y)) == 255 for y in range(164, 216)), 'background focus outline'
    assert any(c['layer'] == 1 and c['focused'] for c in data['controls']), 'missing modal focus'


def check_counter(image, boxes):
    # x4-redesign: the counter follows the one BookSync header, so it is
    # checked relative to its own label rather than at mockup pixels.
    value = next(b for b in boxes if b['text'] == '1' and b['layer'] == 0)
    label = next(b for b in boxes if b['text'] == 'reading' and b['layer'] == 0)
    gap = label['x'] - (value['x'] + value['width'])
    assert 0 <= gap <= 24, ('reading counter label not beside its numeral', value, label)
    assert value['y'] <= label['y'] < value['y'] + value['height'], ('reading counter label off its numeral line', value, label)
    points = [(x, y) for y in range(value['y'], value['y'] + value['height'])
              for x in range(value['x'], value['x'] + value['width'] + 4) if image.getpixel((x, y)) == 0]
    assert points and min(x for x, _ in points) - value['x'] <= 2, 'reading counter ink missing at its origin'


def check(directory, profile, area):
    rows = DOWNLOADS if area == 'catalog-surface' and profile != 'x4-pro-simulator' else (
        SERIES if area == 'series-surfaces' and profile != 'simulator-X3' else ())
    for row in rows:
        image = Image.open(directory / (row + '.pgm')).convert('L')
        data = json.loads((directory / (row + '.geometry.json')).read_text())
        (check_download if area == 'catalog-surface' else check_counter)(image, data)
    return len(rows)
