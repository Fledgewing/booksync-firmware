"""Check actual Retry strokes, including the gap to the containing card."""
def assert_retry_border(path, box):
    header, width_height, maximum, pixels = path.read_bytes().split(b"\n", 3)
    assert header == b"P5" and maximum == b"255"
    width, height = map(int, width_height.split())
    left, top, right, bottom = box
    x, y = right - 70, bottom - 48
    black = lambda px, py: pixels[py * width + px] < 128
    assert all(black(px, y) for px in range(x + 8, x + 52)), (path, "Retry top border")
    assert all(black(px, y + 39) for px in range(x + 8, x + 52)), (path, "Retry bottom border")
    assert all(not black(px, bottom - 5) for px in range(x + 8, x + 52)), (path, "Retry must not touch card")
