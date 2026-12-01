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
    assert actual==expected,(path,'prefix must use shared regular 400 serif')
