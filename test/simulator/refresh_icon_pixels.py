"""Pixel references for approved F40w i-sync (Orbify c8c514c5).

These fixed masks cover the exact two-arc SVG path at the specimen's 13/21px
sizes (1.8px rounded stroke). They are independent of the firmware header,
so reverting the shared artwork or rotating its packed bytes fails captures.
Dust's single-arrow Next glyph is intentionally a separate asset.
"""
from pathlib import Path

# Row-major, MSB first, zero = ink; padded pixels are white.
APPROVED = {
    13: bytes.fromhex("ffff b33f af9f 9fdf 87ff ffff ffff ffff ff0f dfcf cfaf e66f ffff"),
    21: bytes.fromhex("ffffff ff03ff dc78ff d9fe7f d3ff7f c7ff3f c1ffbf c1ffff "
                      "ffffff ffffff ffffff ffffff ffffff fffc1f effc1f e7ff1f "
                      "f7fe5f f3fcdf f8f1df fe07ff ffffff"),
}


def assert_refresh_icon(capture: Path, x: int, y: int, size: int):
    header = capture.read_bytes().split(b"\n", 3)
    width = int(header[1].split()[0])
    pixels = header[3]
    mask = APPROVED[size]
    stride = (size + 7) // 8
    assert len(mask) == size * stride
    for dy in range(size):
        for dx in range(size):
            expected_ink = not (mask[dy * stride + dx // 8] & (128 >> (dx % 8)))
            actual_ink = pixels[(y + dy) * width + x + dx] < 128
            assert actual_ink == expected_ink, (capture, "circular refresh", size, dx, dy)
