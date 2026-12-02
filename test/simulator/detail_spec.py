#!/usr/bin/env python3
"""Extract independent F36b CSS boxes, text/word ink and non-text specimens."""
import argparse
import hashlib
import json
from pathlib import Path
from PIL import Image
from detail_elements import action_bands


def mask_bounds(image, box, white=False, clip=None):
    left, top, width, height = box
    if clip:
        right, bottom = min(left+width, clip[0]+clip[2]), min(top+height, clip[1]+clip[3])
        left, top = max(left, clip[0]), max(top, clip[1])
        width, height = max(0,right-left), max(0,bottom-top)
    crop = image.crop((int(left), int(top), int(left + width + .999), int(top + height + .999))).convert('L')
    mask = crop.point(lambda v: 255 if (v >= 128 if white else v < 128) else 0)
    bounds = mask.getbbox()
    if not bounds:
        return None
    area = (bounds[2] - bounds[0]) * (bounds[3] - bounds[1])
    return {'ink': [bounds[0] + int(left), bounds[1] + int(top), bounds[2] + int(left), bounds[3] + int(top)],
            'density': sum(mask.histogram()[1:]) / area}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--mockup', required=True, type=Path)
    parser.add_argument('--out', required=True, type=Path)
    parser.add_argument('--references', required=True, type=Path)
    args = parser.parse_args()
    args.references.mkdir(parents=True, exist_ok=True)
    records = []
    from playwright.sync_api import sync_playwright
    with sync_playwright() as tool:
        browser = tool.chromium.launch()
        page = browser.new_page(viewport={'width': 1800, 'height': 1200}, device_scale_factor=1)
        page.goto(args.mockup.resolve().as_uri())
        page.add_style_tag(content='.frame{zoom:1}.devices{display:flex;flex-direction:column}.screen .cap{visibility:hidden}')
        # Approval prose is an annotation, not device content. The merged
        # stamp wraps; retain its original one-line spacer before hiding it.
        page.locator('.screen .cap').evaluate_all('(items)=>items.forEach(e=>e.textContent="APPROVED")')
        ids = page.locator('article[id]').evaluate_all('(elements)=>elements.map(e=>e.id)')
        for scene in ids:
            for device in ('pro', 'classic', 'x3'):
                screen = page.locator(f'#{scene} .{device}')
                shot = args.references / f'{scene}-{device}-mockup.png'
                screen.screenshot(path=str(shot))
                image = Image.open(shot).convert('L')
                elements = screen.evaluate('''screen => {
                  const origin=screen.getBoundingClientRect();
                  const box=e=>{const r=e.getBoundingClientRect();return [r.x-origin.x,r.y-origin.y,r.width,r.height]};
                  const result=[];
                  for(const selector of ['.hdr .back','.hdr strong','.hdr small','.title','.bookline h4',
                    '.bookline>div:last-child>div','.body','.action','.foot span']) {
                    for(const element of screen.querySelectorAll(selector)) {
                      const style=getComputedStyle(element), words=[], lines=[];
                      // Every current specimen element is a single text node except the X3 arrow pseudo-element.
                      const walker=document.createTreeWalker(element,NodeFilter.SHOW_TEXT);
                      let node;
                      while(node=walker.nextNode()) {
                        for(const match of node.textContent.matchAll(/\\S+/g)) {
                          const range=new Range();range.setStart(node,match.index);range.setEnd(node,match.index+match[0].length);
                          const r=range.getBoundingClientRect();words.push({text:match[0],box:[r.x-origin.x,r.y-origin.y,r.width,r.height]});
                        }
                        const range=new Range();range.selectNodeContents(node);
                        for(const r of range.getClientRects()) if(r.width)lines.push([r.x-origin.x,r.y-origin.y,r.width,r.height]);
                      }
                      result.push({selector,text:element.textContent.trim(),box:box(element),size:parseFloat(style.fontSize),
                        weight:style.fontWeight,primary:element.classList.contains('primary'),
                        white:screen.classList.contains('pro')&&element.classList.contains('primary'),lines,words});
                    }
                  }
                  return {elements:result,cover:screen.classList.contains('x3')?null:box(screen.querySelector('.cover')),
                    header:box(screen.querySelector('.hdr')),footer:box(screen.querySelector('.foot'))};
                }''')
                for element in elements['elements']:
                    for word in element['words']:
                        word.update(mask_bounds(image, word['box'], element['white'], element['box']) or {})
                    element['line_ink'] = [mask_bounds(image, box, element['white'], element['box']) for box in element['lines']]
                profiles=[]
                for top,bottom,filled in action_bands(image):
                    samples=[]
                    for offset in (0,1,2,4,8,12,(bottom-top)//2,bottom-top-2,bottom-top):
                        xs=[x for x in range(image.width)if image.getpixel((x,top+offset))<128]
                        samples.append({'offset':offset,'left':min(xs)if xs else None,'right':max(xs)+1 if xs else None})
                    profiles.append({'height':bottom-top+1,'samples':samples})
                elements['control_profiles']=profiles
                records.append(dict(scene=scene,device=device,width=image.width,height=image.height,
                                    reference_sha256=hashlib.sha256(shot.read_bytes()).hexdigest(),**elements))
        browser.close()
    args.out.parent.mkdir(parents=True, exist_ok=True)
    args.out.write_text(json.dumps({'source_sha256': hashlib.sha256(args.mockup.read_bytes()).hexdigest(),
                                   'records': records}, indent=2) + '\n')
    print(f'{len(records)} independent device specimens extracted')


if __name__ == '__main__':
    main()
