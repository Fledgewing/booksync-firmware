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
    parser.add_argument('--check', action='store_true', help='Verify the retained fixture matches a fitted regeneration')
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix='f36b-jacket-') as directory:
        png = Path(directory) / 'jacket.png'
        with sync_playwright() as p:
            browser = p.chromium.launch()
            page = browser.new_page(viewport={'width': 1200, 'height': 1000})
            page.goto(args.mockup.resolve().as_uri())
            page.add_style_tag(content='.frame{zoom:1}')
            cover = page.locator('#detail-local .pro .cover')
            # A jacket must stay readable at its final native size. Preserve
            # the full title by wrapping words, never by shrinking the font.
            fit = cover.evaluate('''element => {
                const size = 14;
                element.style.fontSize = `${size}px`;
                // The 2px border remains the guard; use its full inner width
                // so LANTERN stays a whole word at the readable minimum.
                element.style.paddingLeft = element.style.paddingRight = '0px';
                element.style.lineHeight = '1.2';
                const style = getComputedStyle(element);
                const width = element.clientWidth - parseFloat(style.paddingLeft) - parseFloat(style.paddingRight);
                const canvas = document.createElement('canvas').getContext('2d');
                canvas.font = `${style.fontWeight} ${size}px ${style.fontFamily}`;
                const lines = [];
                for (const word of element.innerText.split(/\\s+/)) {
                    let line = '';
                    for (const letter of word) {
                        if (line && canvas.measureText(line + letter).width > width) {
                            lines.push(line); line = '';
                        }
                        line += letter;
                    }
                    if (line) lines.push(line);
                }
                element.replaceChildren(...lines.flatMap((line, i) =>
                    i ? [document.createElement('br'), document.createTextNode(line)] : [document.createTextNode(line)]));
                return {size: parseFloat(getComputedStyle(element).fontSize), width, inkWidth: Math.max(...lines.map(line => canvas.measureText(line).width)), lines};
            }''')
            assert fit['size'] >= 14, fit
            assert fit['lines'] == ['THE', 'LANTERN', 'ROOM'], fit
            assert fit['inkWidth'] <= fit['width'], fit
            # Check actual DOM text rectangles too, rather than trusting only
            # advance widths (glyph ink may extend beyond their advances).
            assert cover.evaluate('''element => {
                const box = element.getBoundingClientRect();
                const walker = document.createTreeWalker(element, NodeFilter.SHOW_TEXT);
                let node;
                while (node = walker.nextNode()) {
                    const range = document.createRange(); range.selectNodeContents(node);
                    for (const rect of range.getClientRects())
                        if (rect.left < box.left + 2 || rect.right > box.right - 2 ||
                            rect.top < box.top + 2 || rect.bottom > box.bottom - 2) return false;
                }
                return true;
            }'''), 'Jacket text crosses its border'
            cover.screenshot(path=str(png))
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
    generated = ('// Synthetic approved F36b cover; regenerate with generate_detail_jacket.py.\n'
                        '#pragma once\n#include <cstdint>\nstatic constexpr uint8_t DetailJacket[] = {\n  ' +
                        ',\n  '.join(lines) + '\n};\n')
    if args.check:
        assert args.out.read_text() == generated, 'Regenerate DetailJacket.h: fitted jacket differs'
    else:
        args.out.write_text(generated)


if __name__ == '__main__':
    main()
