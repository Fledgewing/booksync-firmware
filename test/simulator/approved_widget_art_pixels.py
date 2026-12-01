"""Frozen 21px raster references for Orbify c8c514c5 i-quote/i-calendar.

The masks retain open quote hooks and both calendar day dashes. They are
independent of the generated firmware header and catch its placement too.
"""
APPROVED = {
    'battery': bytes.fromhex('ffffff ffffff ffffff ffffff ffffff 80003f bfffbf b003bf b0038f b7f38f b7f38f b7f38f b0038f b003bf bfffbf 80003f ffffff ffffff ffffff ffffff ffffff'),
    'quote': bytes.fromhex('ffffff ffffff ffffff ffffff ffffff e0703f ff7fbf ff7fbf ff7fbf ff7fbf ff7f3f f8783f f3f9ff f3fbff e7f3ff cfe7ff ffffff ffffff ffffff ffffff ffffff'),
    'calendar': bytes.fromhex('ffffff fdfdff f9fcff f9fcff c0001f d9fcdf d9fcdf ddfddf c0001f cfff9f dfffdf dfffdf dc71df dfffdf dfffdf dfffdf dfffdf cfff9f c0001f ffffff ffffff'),
}
def assert_approved_art(capture, x, y, name):
    header = capture.read_bytes().split(b'\n', 3)
    width = int(header[1].split()[0]); pixels = header[3]
    mask = APPROVED[name]
    assert len(mask) == 63
    for dy in range(21):
        for dx in range(21):
            expected = not (mask[dy * 3 + dx // 8] & (128 >> (dx % 8)))
            actual = pixels[(y + dy) * width + x + dx] < 128
            assert expected == actual, (capture, name, dx, dy)
