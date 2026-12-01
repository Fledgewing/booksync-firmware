"""Compare actual widget-label ink with the shared 600 reference face."""
def shape(path, box):
    header, size, maximum, data = path.read_bytes().split(b'\n', 3)
    width, height = map(int, size.split())
    x0, y0, x1, y1 = box
    ink = {(x,y) for y in range(y0,y1) for x in range(x0,x1) if data[y*width+x]<128}
    assert ink, (path, box)
    left, top = min(x for x,y in ink), min(y for x,y in ink)
    return {(x-left,y-top) for x,y in ink}
def assert_widget_action(path, box, reference):
    assert shape(path,box)==shape(reference,(0,0,128,24)), (path, 'widget action must use shared 600 role')
