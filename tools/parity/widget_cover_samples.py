#!/usr/bin/env python3
"""Capture the pinned mockup covers before any 1-bit dither or resize."""
import argparse,hashlib,io,json
from pathlib import Path
from PIL import Image
from playwright.sync_api import sync_playwright
p=argparse.ArgumentParser();p.add_argument('--source',type=Path,required=True);p.add_argument('--out',type=Path,required=True);a=p.parse_args()
assert hashlib.sha256(a.source.read_bytes()).hexdigest()=='4bd78ab97cfd43d66b2f0c0e9ff6609db3523d90b381bd9f5f6ab13f2017945c'
a.out.mkdir(parents=True,exist_ok=True)
with sync_playwright() as pw:
 b=pw.chromium.launch(headless=True);page=b.new_page(viewport={'width':1800,'height':1200},device_scale_factor=1)
 page.route('http://**',lambda r:r.abort());page.route('https://**',lambda r:r.abort())
 page.goto(a.source.resolve().as_uri());page.add_style_tag(content='.frame{zoom:1!important}.devices{grid-template-columns:repeat(3,516px)!important}main{max-width:none!important}nav{position:static!important}')
 page.evaluate('document.fonts.ready')
 for kind,section in [('book','finished'),('personal','discover'),('recommended','recommended')]:
  for i in range(1 if kind=='recommended' else 4):
   selector=f'#{section} .screen.pro .cover';raw=page.locator(selector).nth(i).screenshot(animations='disabled')
   im=Image.open(io.BytesIO(raw)).convert('L');im=im.crop((1,1,im.width-1,im.height-1));name=kind if kind=='recommended' else f'{kind}-{i}'
   out=a.out/(name+'.pgm');im.save(out)
   (a.out/(name+'-gray.json')).write_text(json.dumps(dict(source=f'f40w-widgets.html {selector} nth({i}) interior',orbifyCommit='c8c514c5feb7a77d5e68748cb1677024d670465d',width=im.width,height=im.height,format='8-bit grayscale PGM; no resize or dither',sha256=hashlib.sha256(out.read_bytes()).hexdigest()),indent=2)+'\n')
 b.close()
