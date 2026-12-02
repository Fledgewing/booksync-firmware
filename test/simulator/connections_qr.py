#!/usr/bin/env python3
"""Decode pairing captures and verify the centered caption and QR quiet zone.

Run after connections.py (or parity gallery): requires Pillow and zxing-cpp.
"""
import argparse
import hashlib
import json
from pathlib import Path

from PIL import Image
import zxingcpp


def verify(path, longest):
    image = Image.open(path).convert("L")
    decoded = zxingcpp.read_barcode(image, formats=zxingcpp.BarcodeFormat.QRCode,
                                   try_downscale=False)
    assert decoded and decoded.valid, f"QR does not decode: {path}"
    expected = "https://login.tailscale.com/a/synthetic-approval"
    if longest:
        expected += "x" * (255 - len(expected))
    assert decoded.text == expected, f"Decoded approval link changed: {path}"
    version = int(decoded.extra["Version"])
    assert version == 17, (path, version)
    assert decoded.extra["ECLevel"] == "H", (path, "caption requires high error correction")
    modules = 17 + version * 4
    scale = round((decoded.position.top_right.x - decoded.position.top_left.x) / modules)
    # Two outline pixels per edge leave a 190px square. Choose the largest
    # integer modules that fit, counting the four-module quiet zone per edge.
    assert scale == 190 // (modules + 8), (path, "not the largest fitting modules", scale)
    assert scale >= 2, (path, "modules below two physical pixels")
    left, top = decoded.position.top_left.x, decoded.position.top_left.y
    right, bottom = left + modules * scale, top + modules * scale
    quiet = 4 * scale
    for box in ((left - quiet, top - quiet, right + quiet, top),
                (left - quiet, bottom, right + quiet, bottom + quiet),
                (left - quiet, top, left, bottom),
                (right, top, right + quiet, bottom)):
        assert image.crop(box).getextrema() == (255, 255), (path, "quiet zone contains ink", box)
    panel_left = (image.width - 194) // 2
    panels = []
    for y in range(image.height - 194):
        borders = ((panel_left, y, panel_left + 194, y + 2),
                   (panel_left, y + 192, panel_left + 194, y + 194),
                   (panel_left, y, panel_left + 2, y + 194),
                   (panel_left + 192, y, panel_left + 194, y + 194))
        if all(image.crop(box).getextrema() == (0, 0) for box in borders):
            panels.append((panel_left, y, panel_left + 194, y + 194))
    assert len(panels) == 1, (path, "missing or ambiguous 194px outlined panel", panels)
    panel = panels[0]
    assert panel[0] + 2 <= left - quiet and right + quiet <= panel[2] - 2
    assert panel[1] + 2 <= top - quiet and bottom + quiet <= panel[3] - 2
    # The caption must be centered INSIDE the panel, with a solid 114x44
    # backing and 14px bold text. Checking the actual framebuffer catches both
    # pending states and prevents a return to the former below-panel label.
    cx, cy = panel[0] + 40, panel[1] + 75
    caption = image.crop((cx, cy, cx + 114, cy + 44))
    for box in ((0, 0, 114, 2), (0, 42, 114, 44),
                (0, 0, 2, 44), (112, 0, 114, 44)):
        assert caption.crop(box).getextrema() == (0, 0), (path, "caption border", box)
    interior = caption.crop((2, 2, 112, 42))
    ink = interior.point(lambda pixel: 255 - pixel).getbbox()
    assert ink and 10 <= ink[3] - ink[1] <= 14, (path, "caption text size", ink)
    assert abs((ink[0] + ink[2]) - interior.width) <= 4, (path, "caption horizontal center", ink)
    assert abs((ink[1] + ink[3]) - interior.height) <= 6, (path, "caption vertical center", ink)
    # No QR ink is allowed into the backing around the caption's text.
    assert interior.crop((0, 0, 110, ink[1])).getextrema() == (255, 255)
    assert interior.crop((0, ink[3], 110, 40)).getextrema() == (255, 255)
    assert image.crop((18, panel[3], image.width - 18, panel[3] + 14)).getextrema() == (255, 255), (
        path, "caption remains below panel")
    return {"capture": str(path), "sha256": hashlib.sha256(path.read_bytes()).hexdigest(),
            "version": version, "module_pixels": scale, "decoded_bytes": len(decoded.text),
            "panel": panel, "caption": [cx, cy, cx + 114, cy + 44], "quiet_modules": 4, "decode": "PASS"}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--gallery", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True)
    args = parser.parse_args()
    results = []
    for profile in ("simulator-X3", "x4-pro-simulator", "x4-classic-simulator"):
        for state in ("pair-scan", "pair-unapproved", "pair-scan-long-link", "pair-unapproved-long-link"):
            path = args.gallery / "after" / profile / "connections" / (state + ".pgm")
            row = verify(path, state.endswith("long-link"))
            results.append(row)
            print(profile, state, row["module_pixels"], "px modules / decode PASS")
    args.out.parent.mkdir(parents=True, exist_ok=True)
    args.out.write_text(json.dumps(results, indent=2) + "\n")


if __name__ == "__main__":
    main()
