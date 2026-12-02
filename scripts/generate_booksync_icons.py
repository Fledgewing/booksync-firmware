#!/usr/bin/env python3
"""Rasterize the approved SVG sources; Playwright/Pillow, no firmware dependency."""
from pathlib import Path
from io import BytesIO
from PIL import Image
from playwright.sync_api import sync_playwright
root = Path(__file__).resolve().parents[1]
manifest = root / 'src/components/icons/booksyncIcons.manifest'
lines = ['#pragma once', '#include "Icon.h"', '// Generated from booksyncIcons.manifest by scripts/generate_booksync_icons.py. Do not edit.']
with sync_playwright() as p:
    browser = p.chromium.launch()
    page = browser.new_page(viewport={'width':64,'height':64}, device_scale_factor=1)
    for entry in manifest.read_text().splitlines():
        if not entry or entry.startswith('#'): continue
        alias, name = map(str.strip, entry.split('='))
        source = (root/'assets/booksync-icons'/f'{name}.svg').read_text()
        for size in (22,23,25):
            page.set_content(f'<style>body{{margin:0;background:white}}svg{{width:{size}px;height:{size}px}}</style>'+source)
            im=Image.open(BytesIO(page.screenshot(clip={'x':0,'y':0,'width':size,'height':size}))).convert('L')
            data=[]
            for column in range(size):
                x = size - 1 - column
                for yb in range(0,size,8):
                    byte=0
                    for bit in range(8):
                        y=yb+bit
                        if y>=size or im.getpixel((x,y))>=128: byte|=128>>bit
                    data.append(byte)
            key=f'icon_{alias}_{size}'
            lines.append(f'static const uint8_t {key}_bits[] = {{'+','.join(map(str,data))+'};')
            lines.append(f'static const freeink::Icon {key} = {{{size},{size},{size//2},{key}_bits}};')
    # The reading-order legend uses Arial 13px, including its symbol fallback.
    # Keep the approved glyphs' distinct size (the half disc is larger).
    for name, glyph in [('read', '●'), ('reading', '◐'), ('unread', '○')]:
        page.set_content('<style>body{margin:0;background:white}span{font:13px Arial;line-height:16px}</style><span>'+glyph+'</span>')
        mask = Image.open(BytesIO(page.screenshot())).convert('L').point(lambda v: 255 if v < 128 else 0)
        mask = mask.crop(mask.getbbox())
        data = []
        for column in range(mask.width):
            for yb in range(0, mask.height, 8):
                byte = 0
                for bit in range(8):
                    y = yb + bit
                    if y >= mask.height or not mask.getpixel((mask.width - 1 - column, y)):
                        byte |= 128 >> bit
                data.append(byte)
        key = f'icon_booksync_{name}'
        lines.append(f'static const uint8_t {key}_bits[] = {{'+','.join(map(str,data))+'};')
        lines.append(f'static const freeink::Icon {key} = {{{mask.width},{mask.height},{mask.height//2},{key}_bits}};')
    browser.close()
(root/'src/components/icons/booksyncIcons.h').write_text('\n'.join(lines)+'\n')
