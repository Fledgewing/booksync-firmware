#!/usr/bin/env python3
"""Decode real pairing captures and verify the specimen-sized QR/quiet zone.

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
    assert version == (10 if longest else 3), (path, version)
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
    # The only text below the panel is the short sign-in label, centered in
    # its width. The old tiny raw URL extended well outside this rectangle.
    label_top = panel[3] + 1
    label_bottom = panel[3] + 26
    for y in range(label_top, label_bottom):
        if image.crop((panel_left, y, panel_left + 194, y + 1)).getextrema() == (0, 0):
            label_bottom = y  # The button/focus stroke is not label ink.
            break
    label_band = image.crop((18, label_top, image.width - 18, label_bottom))
    ink = label_band.point(lambda pixel: 255 - pixel).getbbox()
    assert ink and ink[2] - ink[0] <= 194, (path, "missing label or extra raw URL")
    assert 10 <= ink[3] - ink[1] <= 14, (path, "label is not readable 14px text")
    assert image.crop((18, panel[3], image.width - 18, panel[3] + 1)).getextrema() == (255, 255), (
        path, "label touches panel")
    assert ink[3] < label_band.height, (path, "label touches action focus stroke")
    return {"capture": str(path), "sha256": hashlib.sha256(path.read_bytes()).hexdigest(),
            "version": version, "module_pixels": scale, "decoded_bytes": len(decoded.text),
            "panel": panel, "quiet_modules": 4, "decode": "PASS"}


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
