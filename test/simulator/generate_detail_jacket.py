#!/usr/bin/env python3
"""Rasterize only the approved synthetic F36b jacket for native simulator fixtures."""
import argparse
from pathlib import Path
import tempfile
from PIL import Image
from playwright.sync_api import sync_playwright


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--mockup', type=Path, required=True,
                        help='Local git-show export of the approved f36b-detail.html')
    parser.add_argument('--out', type=Path, default=Path(__file__).with_name('DetailJacket.h'))
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix='f36b-jacket-') as directory:
        png = Path(directory) / 'jacket.png'
        with sync_playwright() as p:
            browser = p.chromium.launch()
            page = browser.new_page(viewport={'width': 1200, 'height': 1000})
            page.goto(args.mockup.resolve().as_uri())
            page.add_style_tag(content='.frame{zoom:1}')
            page.locator('#detail-local .pro .cover').screenshot(path=str(png))
            browser.close()
        # Browser clipping can include one extra fractional-origin edge pixel.
        # This is fixture raster generation, never editing a device capture.
        image = Image.open(png).convert('L').crop((0, 0, 78, 108))
        stride = (78 + 7) // 8
        pixels = [0] * (stride * 108)
        for y in range(108):
            for x in range(78):
                if image.getpixel((x, y)) >= 128:
                    pixels[y * stride + x // 8] |= 0x80 >> (x % 8)
    lines = [', '.join(str(v) for v in pixels[i:i + 24]) for i in range(0, len(pixels), 24)]
    args.out.write_text('// Synthetic approved F36b cover; regenerate with generate_detail_jacket.py.\n'
                        '#pragma once\n#include <cstdint>\nstatic constexpr uint8_t DetailJacket[] = {\n  ' +
                        ',\n  '.join(lines) + '\n};\n')


if __name__ == '__main__':
    main()
