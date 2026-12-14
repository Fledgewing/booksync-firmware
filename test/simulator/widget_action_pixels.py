"""Compare actual widget ink with its independently painted shared role and scale."""
def shape(path, box):
    header, size, maximum, data = path.read_bytes().split(b'\n', 3)
    width, height = map(int, size.split())
    x0, y0, x1, y1 = box
    ink = {(x,y) for y in range(y0,y1) for x in range(x0,x1) if data[y*width+x]<128}
    assert ink, (path, box)
    left, top = min(x for x,y in ink), min(y for x,y in ink)
    return {(x-left,y-top) for x,y in ink}
def assert_widget_action(path, box, reference):
    assert shape(path,box)==shape(reference,(0,0,456,96)), (path, 'widget ink must use the expected shared role and pixel size')

def assert_widget_prefix(path,box,reference):
    expected=shape(reference,(0,0,456,96))
    width=max(x for x,y in expected)+1
    actual=shape(path,box)
    actual={(x,y) for x,y in actual if x<width}
    assert actual==expected,(path,'prefix must use the expected native excerpt face and regular weight')


def assert_widget_subtitle(path, box, reference):
    # Fractional tracking may close spare gaps, but must retain every glyph's
    # ink, the 12px regular face, and exactly one line. Compare every ink row.
    actual=shape(path,box)
    expected=shape(reference,(0,0,456,96))
    def ink_rows(pixels):
        return tuple(sum(y==row for _,y in pixels) for row in range(max(y for _,y in pixels)+1))
    assert ink_rows(actual)==ink_rows(expected), (path,'complete one-line 12px regular sentence, including punctuation')
    assert max(x for x,y in actual)<box[2]-box[0], (path,'state sentence clips at card edge')
