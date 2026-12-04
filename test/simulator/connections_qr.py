#!/usr/bin/env python3
"""Decode pairing captures and verify the maintainer-approved external caption.

Run after connections.py (or parity gallery): requires Pillow and zxing-cpp.
"""
import argparse
import hashlib
import json
import subprocess
from pathlib import Path

from PIL import Image
import zxingcpp


ACCEPTANCE = "accepted: maintainer decision 12-02, QR scannability over mockup"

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
    assert decoded.extra["ECLevel"] == "L", (path, "original low error correction required")
    modules = 17 + version * 4
    scale = round((decoded.position.top_right.x - decoded.position.top_left.x) / modules)
    # Two outline pixels per edge leave a 190px square. Choose the largest
    # integer modules that fit, counting the four-module quiet zone per edge.
    assert scale == 190 // (modules + 8), (path, "not the largest fitting modules", scale)
    # The audited ordinary-link rows enforce the maintainer's new minimum.
    # Preserve the original 255-byte fallback: version 10 plus quiet zone is
    # 65 modules wide, so the unchanged 194px tile can only fit 2px modules.
    minimum = 2 if longest else (3 if "simulator-X3" in path.parts else 4)
    assert scale >= minimum, (path, "modules below maintainer minimum", scale, minimum)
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
    # The QR must remain intact: decode and white quiet-zone checks above also
    # reject the former in-code caption. The external caption stays within the
    # 194px width, with 8..12px between tile and ink and >=10px before Check.
    cx, cy = panel[0], panel[3] + 8
    caption = image.crop((cx, cy, cx + 194, panel[3] + 28))
    ink = caption.point(lambda pixel: 255 - pixel).getbbox()
    assert ink and 10 <= ink[3] - ink[1] <= 14, (path, "caption size", ink)
    assert 8 <= 8 + ink[1] <= 12, (path, "caption gap", ink)
    assert abs((ink[0] + ink[2]) - caption.width) <= 4, (path, "caption center", ink)
    caption_bottom = cy + ink[3]
    action_top = next((y for y in range(caption_bottom, panel[3] + 90)
                       if image.crop((12, y, image.width - 12, y + 1)).getextrema()[0] == 0), None)
    assert action_top is not None and action_top - caption_bottom >= 10, (
        path, "caption crowds Check", caption_bottom, action_top)
    assert image.crop((18, panel[3], image.width - 18, cy + ink[1])).getextrema() == (255, 255)
    return {
        "capture": str(path), "sha256": hashlib.sha256(path.read_bytes()).hexdigest(),
        "version": version, "error_correction": "L", "module_pixels": scale,
        "decoded_bytes": len(decoded.text), "panel": panel,
        "caption": [cx + ink[0], cy + ink[1], cx + ink[2], caption_bottom],
        "caption_gap": 8 + ink[1], "action_gap": action_top - caption_bottom,
        "minimum_module_pixels": minimum,
        "acceptance": None if longest else ACCEPTANCE,
        "module_policy": "original 255-byte fallback" if longest else "maintainer ordinary-link minimum",
        "quiet_modules": 4, "decode": "PASS",
    }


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
    head = subprocess.check_output(["git", "rev-parse", "HEAD"], cwd=Path(__file__).resolve().parents[2], text=True).strip()
    rows = [{"id": state, "verdict": "accepted", "reason": ACCEPTANCE,
             "captures": [row for row in results if Path(row["capture"]).stem == state]}
            for state in ("pair-scan", "pair-unapproved")]
    assert all(len(row["captures"]) == 3 for row in rows)
    manifest_path = args.gallery / "manifest.json"
    manifest = json.loads(manifest_path.read_text()) if manifest_path.exists() else {"schema": 1, "rows": []}
    for row in rows:
        existing = next((item for item in manifest["rows"] if item["id"] == row["id"]), None)
        if existing is None:
            manifest["rows"].append(row)
        else:
            existing.update(row)
        row["review"] = {"status": "accepted", "basis": ACCEPTANCE}
        if existing is not None:
            existing["review"] = row["review"]
    manifest.update(head=head, qr_regressions=results)
    manifest_path.write_text(json.dumps(manifest, indent=2) + "\n")


if __name__ == "__main__":
    main()
