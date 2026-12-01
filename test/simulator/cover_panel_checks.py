"""Independent panel checks for the approved hero's small A NOVEL lettering."""

def check_hero_cover(path):
    magic, dimensions, maximum, pixels = path.read_bytes().split(b'\n', 3)
    assert (magic, dimensions, maximum) == (b'P5', b'480 800', b'255')
    cover = [pixels[y * 480 + x] for y in range(96, 268) for x in range(26, 140)]
    assert set(cover) <= {0, 96, 200, 255}, 'capture must be the actual four-level HAL panel'
    assert {96, 200} <= set(cover), 'cover lost grayscale before display'
    # Six separate glyphs, with a larger word gap after A. The old 1-bit
    # pre-dithered fixture left disconnected noise here. This checks the panel,
    # rather than predicting pixels with the implementation under test.
    columns = [any(pixels[y * 480 + x] <= 200 for y in range(250, 264))
               for x in range(60, 108)]
    runs = []
    start = None
    for x, ink in enumerate(columns + [False]):
        if ink and start is None:
            start = x
        if not ink and start is not None:
            runs.append((start, x))
            start = None
    assert len(runs) == 6, ('A NOVEL must retain six separate letters', runs)
    assert runs[1][0] - runs[0][1] >= 3, 'A NOVEL lost its word gap'
    assert all(end - start >= 3 for start, end in runs), 'cover letters collapsed into dots'


def check_small_cover_panel(path, box):
    """A real thumbnail must retain coverage grays; a rejected cache is BW only."""
    magic, dimensions, maximum, pixels = path.read_bytes().split(b'\n', 3)
    assert (magic, dimensions, maximum) == (b'P5', b'480 800', b'255')
    x0, y0, x1, y1 = box
    levels = {pixels[y*480+x] for y in range(y0,y1) for x in range(x0,x1)}
    assert levels <= {0,96,200,255}, ('unexpected panel palette',levels)
    assert {0,96,200,255} <= levels, 'small cover lost area coverage or prepared cache was rejected'
