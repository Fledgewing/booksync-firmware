#!/usr/bin/env python3
"""Pair all 93 pinned F37c mockups/native captures with a human-reviewed audit.

Requires Pillow; --export-mockups additionally requires Playwright Chromium.
No captures are resized, retouched or generated from mockup pixels.
"""
import argparse
import hashlib
import html
import json
from pathlib import Path
import shutil
import subprocess
from PIL import Image

ROOT = Path(__file__).resolve().parents[2]
PROFILES = {'pro': 'x4-pro-simulator', 'classic': 'x4-classic-simulator', 'x3': 'simulator-X3'}
p = argparse.ArgumentParser(description=__doc__)
p.add_argument('--orbify', type=Path)
p.add_argument('--ref', default='origin/docs/f37c-account-approval')
p.add_argument('--export-mockups', action='store_true')
p.add_argument('--out', type=Path, required=True)
p.add_argument('--audit', type=Path)
a = p.parse_args()
out = a.out.resolve()
out.mkdir(parents=True, exist_ok=True)
if a.export_mockups:
    from playwright.sync_api import sync_playwright
    if not a.orbify:
        p.error('--export-mockups requires the read-only --orbify repository')
    source = out / 'source'
    (source / 'frames').mkdir(parents=True, exist_ok=True)
    for name in ('f37c-account.html', 'F37c-account.md', 'frames/x4-pro.webp', 'frames/x4-classic.webp', 'frames/x3.webp'):
        (source / name).write_bytes(subprocess.check_output([
            'git', '-C', str(a.orbify), 'show', a.ref + ':docs/design/booksync-firmware/' + name]))
    (out / 'orbify-head.txt').write_text(subprocess.check_output([
        'git', '-C', str(a.orbify), 'rev-parse', a.ref], text=True))
    (out / 'mockups').mkdir(exist_ok=True)
    rows = []
    with sync_playwright() as playwright:
        browser = playwright.chromium.launch()
        page = browser.new_page(viewport={'width': 2200, 'height': 1200}, device_scale_factor=1)
        page.goto((source / 'f37c-account.html').as_uri())
        page.add_style_tag(content='.frame,.frame.x3{zoom:1!important}.devices{display:block}.screen{border-radius:0!important}')
        for article in page.locator('article').all():
            state = article.get_attribute('id')
            for device in PROFILES:
                screen = article.locator('.frame.' + device + ' .screen')
                name = f'mockups/{state}-{device}.png'
                screen.screenshot(path=str(out / name))
                rows.append({'state': state, 'device': device, 'mockup': name})
        browser.close()
    assert len(rows) == 93
    (out / 'mockup-inventory.json').write_text(json.dumps(rows, indent=2) + '\n')
if not a.audit:
    if a.export_mockups:
        raise SystemExit(0)
    p.error('Pairing requires --audit with an explicit reviewed result for every view')
rows_path = out / 'mockup-inventory.json'
if not rows_path.exists():
    rows_path = out / 'mockup-geometry.json'
rows = json.loads(rows_path.read_text())
audit = json.loads(a.audit.read_text())
assert len(rows) == len(audit) == 93
(out / 'captures').mkdir(exist_ok=True)
counts = {key: 0 for key in ('match', 'differ', 'blocked')}
visual = {key: 0 for key in ('match', 'differ')}
cards, manifest = [], []
for row in rows:
    state, device = row['state'], row['device']
    key = f'{state}-{device}'
    review = audit[key]
    assert review['visual'] in visual and review['status'] in counts and review['notes']
    source = out / 'native' / device / (state + '.pgm')
    target = out / 'captures' / (key + '.png')
    with Image.open(source) as capture:
        capture.save(target)
        dimensions = list(capture.size)
    expected = [528, 792] if device == 'x3' else [480, 800]
    assert dimensions == expected, (key, dimensions)
    counts[review['status']] += 1
    visual[review['visual']] += 1
    capture_path = f'captures/{key}.png'
    mockup_path = row['mockup']
    manifest.append(dict(id=key, state=state, device=device, profile=PROFILES[device],
                         mockup=mockup_path, capture=capture_path, dimensions=dimensions,
                         mockup_sha256=hashlib.sha256((out / mockup_path).read_bytes()).hexdigest(),
                         capture_sha256=hashlib.sha256(source.read_bytes()).hexdigest(), **review))
    cards.append(f'<article id="{key}"><h2>{html.escape(key)} · {review["status"]}</h2>'
                 f'<p>Visual: {review["visual"]}. {html.escape(review["notes"])}</p><div class="pair">'
                 f'<figure><figcaption>Approved mockup</figcaption><img src="{mockup_path}"></figure>'
                 f'<figure><figcaption>Native firmware capture</figcaption><img src="{capture_path}"></figure></div></article>')
head = subprocess.check_output(['git', 'rev-parse', 'HEAD'], cwd=ROOT, text=True).strip()
result = dict(head=head, orbify=(out / 'orbify-head.txt').read_text().strip(), counts=counts,
              visual_counts=visual, rows=manifest,
              note='Blocked means required live capability or contract decision is absent; visual classification remains explicit. Device frames/captions are excluded. No hardware accessed.')
(out / 'manifest.json').write_text(json.dumps(result, indent=2) + '\n')
(out / 'index.html').write_text('<!doctype html><meta charset="utf-8"><title>F37c parity</title>'
    '<style>body{font:16px system-ui;margin:24px;background:#eee}article{border-top:1px solid;padding:18px 0}'
    '.pair{display:flex;gap:20px;align-items:start}figure{margin:0}img{max-width:44vw;width:auto;height:auto;border:1px solid #999}'
    'figcaption{padding:8px}p{max-width:1000px}</style><h1>F37c · 31 states / 93 views</h1>'
    f'<p>Acceptance: {html.escape(str(counts))}; visual: {html.escape(str(visual))}. Head {head}.</p>'
    '<p>Blocked rows still include native captures. Their notes identify unavailable live capability separately from visual differences.</p>' + ''.join(cards))
print(json.dumps(dict(counts=counts, visual_counts=visual), indent=2))
