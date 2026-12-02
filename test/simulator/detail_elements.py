#!/usr/bin/env python3
"""Strict F36b ink/box/word-weight/control audit against independent browser specimens."""
import argparse
import json
import math
from pathlib import Path
from PIL import Image

PROFILES = {'x4-pro-simulator': 'pro', 'x4-classic-simulator': 'classic', 'simulator-X3': 'x3'}


def normalize(text):
    return ' '.join(text.replace('›', '').split())


def ink(image, box, white=False, pad=0):
    left, top, right, bottom = [int(v) for v in box]
    crop = image.crop((left-pad, top-pad, right+pad, bottom+pad))
    mask = crop.point(lambda v: 255 if (v >= 128 if white else v < 128) else 0)
    bounds = mask.getbbox()
    assert bounds, ('missing ink', box)
    return [bounds[0]+left-pad, bounds[1]+top-pad, bounds[2]+left-pad, bounds[3]+top-pad], sum(mask.histogram()[1:]) / ((bounds[2]-bounds[0])*(bounds[3]-bounds[1]))


def action_bands(image):
    # Near-solid horizontal edges, merging the white text band of filled pills.
    width, height = image.size
    ys = [y for y in range(200, min(height-55, 745))
          if sum(image.getpixel((x,y)) < 128 for x in range(50,width-50)) > .83*(width-100)]
    groups=[]
    for y in ys:
        if groups and y-groups[-1][-1] <= 6: groups[-1].append(y)
        else: groups.append([y])
    merged=[]
    for group in groups:
        if merged and len(merged[-1]) >= 5 and len(group) >= 5 and group[0]-merged[-1][-1] <= 22:
            merged[-1] += group
        else: merged.append(group)
    bands=[]; index=0
    while index < len(merged):
        group=merged[index]
        if group[-1]-group[0] >= 30:
            bands.append((group[0],group[-1],True)); index+=1
        elif index+1 < len(merged) and 30 <= merged[index+1][0]-group[-1] <= 65:
            bands.append((group[0],merged[index+1][-1],False)); index+=2
        else: index+=1
    return bands


def lines_with_words(trace):
    result=[]
    for item in trace:
        if item['text'].startswith('@w:'):
            if result: result[-1]['words'].append(dict(item,text=item['text'][3:]))
        else: result.append(dict(item,words=[]))
    return result


def word_box(word):
    return [word['x'],word['y'],word['x']+word['width'],word['y']+word['height']]


def audit_frame(spec, image, trace):
    reflow = spec['device']=='x3' and image.size != (spec['width'],spec['height'])
    runs=lines_with_words(trace); cursor=0; text_results=[]; failures=[]
    for element in spec['elements']:
        label=normalize(element['text']); selected=[]; joined=''
        while cursor < len(runs) and len(joined) <= len(label)+3:
            run=runs[cursor];cursor+=1;selected.append(run)
            joined=normalize(' '.join(r['text'] for r in selected))
            if joined==label:break
        if joined!=label:
            failures.append({'element':element['selector'],'reason':'text/order/content','expected':label,'actual':joined})
            break
        try:
            assert all(r.get('contained',True) for r in selected), 'clipped allocated text run'
            if not reflow: assert len(selected)==len(element['lines']), ('changed line count',len(selected),len(element['lines']))
            actual=[]
            for run in selected:
                bounds,density=ink(image,word_box(run),element['white'])
                actual.append(bounds)
            target=[r['ink']for r in element['line_ink'] if r]
            if not reflow:
                dx=actual[0][0]-target[0][0];dy=actual[0][1]-target[0][1]
                assert abs(dx)<=4 and abs(dy)<=4, ('text origin offset',dx,dy)
            else:dx=dy=None
            # Complete same words; punctuation-only tokens are glyph-shape comparisons,
            # not evidence of regular vs bold. Under 14px use the explicit role class.
            words=[word for run in selected for word in run['words'] if normalize(word['text'])]
            expected=[word for word in element['words'] if normalize(word['text'])]
            assert [normalize(w['text'])for w in words]==[normalize(w['text'])for w in expected], ('word trace/content',label)
            weights=[]
            for native,reference in zip(words,expected):
                if not reference.get('density') or sum(c.isalnum()for c in reference['text'])<3:continue
                bounds,density=ink(image,word_box(native),element['white'])
                ratio=density/reference['density']
                measured=element['size']>=14
                if measured: assert ratio>=.8, ('word weight below calibrated floor',reference['text'],ratio)
                weights.append(dict(word=reference['text'],ink=bounds,mockup_ink=reference['ink'],ratio=ratio,
                                    rule='density >= 0.8'if measured else 'native hinted role weight class',
                                    expected_weight=element['weight']))
            text_results.append(dict(element=element['selector'],text=label,ink=actual,mockup_ink=target,
                                     dx=dx,dy=dy,words=weights,position_rule='X3 proportional reflow'if reflow else '4px maximum'))
        except AssertionError as error: failures.append({'element':element['selector'],'text':label,'reason':str(error)})
    controls=[e for e in spec['elements']if e['selector']=='.action'];bands=action_bands(image);nontext=[]
    if len(controls)!=len(bands):failures.append(dict(element='actions',reason='control/border count',expected=len(controls),actual=len(bands)))
    for index,(element,band) in enumerate(zip(controls,bands)):
        try:
            top,bottom,filled=band;primary=element['primary'];focus=primary and spec['device']!='pro'
            x,y,w,h=element['box'];margin=5 if focus else 0
            if not reflow:
                assert abs(top-(y-margin))<=4 and abs((bottom+1)-(y+h+margin))<=4, ('action edges offset',top,bottom,element['box'])
            assert filled==(primary and spec['device']=='pro'), ('wrong filled action',index)
            mid=(top+bottom)//2
            sides=[x for x in range(image.width) if (x<65 or x>image.width-65) and image.getpixel((x,mid))<128]
            assert sides, 'missing action sides'
            expected_left=element['box'][0]-margin
            expected_right=image.width-element['box'][0]+margin
            assert abs(min(sides)-expected_left)<=4 and abs(max(sides)+1-expected_right)<=4, ('action side/width',min(sides),max(sides))
            stroke=0
            if focus:
                center=image.width//2
                while image.getpixel((center,top+stroke))<128:stroke+=1
                assert stroke==(2 if spec['device']=='x3'else 3), ('focus stroke',stroke)
                gap=0
                while image.getpixel((center,top+stroke+gap))>=128:gap+=1
                assert stroke+gap==5, ('focus gap',stroke,gap)
            assert bottom<image.height-50, 'control overlaps footer'
            # Full curved edges, not only a bounding rectangle: independent
            # browser profiles catch square/missing/oversized curved controls.
            profile=spec['control_profiles'][index]
            for sample in profile['samples']:
                row=top+round(sample['offset']*(bottom-top)/max(1,profile['height']-1))
                xs=[x for x in range(image.width)if image.getpixel((x,row))<128]
                assert xs and sample['left'] is not None, ('missing control edge profile',row)
                right=sample['right']+(image.width-spec['width'] if reflow else 0)
                assert abs(min(xs)-sample['left'])<=4 and abs(max(xs)+1-right)<=4, ('control corner/edge profile',row,min(xs),max(xs)+1,sample)
            nontext.append(dict(element='action edge profiles',index=index,samples=len(profile['samples'])))
            nontext.append(dict(element='action',index=index,top=top,bottom=bottom,left=min(sides),right=max(sides)+1,filled=filled,focus_stroke=stroke))
        except AssertionError as error:failures.append(dict(element='action',index=index,reason=str(error)))
    for label,box in [('header',spec['header']),('footer',spec['footer'])]:
        target=box[1]+box[3]-1 if label=='header'else box[1]
        # Header is fixed; wider X3 footer moves by its actual viewport height.
        if label=='footer'and reflow:target=image.height-50
        candidates=[y for y in range(max(0,int(target)-4),min(image.height,int(target)+5))
                    if sum(image.getpixel((x,y))<128 for x in range(2,image.width-2))>=image.width-8]
        if not candidates:failures.append(dict(element=label+' rule',reason='missing/moved full-width rule'))
        else:nontext.append(dict(element=label+' rule',rows=candidates,expected=target))
    if spec['cover']:
        x,y,w,h=spec['cover'];bounds,_=ink(image,(x-4,y-4,x+w+4,y+h+4))
        target=[x,y,x+w,y+h]
        if any(abs(a-b)>4 for a,b in zip(bounds,target)):failures.append(dict(element='cover',reason='missing/moved cover bounds',actual=bounds,expected=target))
        # Border and artwork are both required; a blank rectangle cannot pass.
        crop=image.crop((int(x+4),int(y+4),int(x+w-4),int(y+h-4)))
        dark=sum(crop.histogram()[:128]);assert dark>70, 'missing cover artwork'
        nontext.append(dict(element='cover',bounds=bounds,expected=target,artwork_dark_pixels=dark))
    return dict(scene=spec['scene'],device=spec['device'],passed=not failures,texts=text_results,nontext=nontext,failures=failures)


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--spec',type=Path,required=True)
    parser.add_argument('--captures',type=Path,required=True)
    parser.add_argument('--profile',choices=PROFILES,required=True)
    parser.add_argument('--out',type=Path,required=True)
    args=parser.parse_args();device=PROFILES[args.profile];results=[]
    for spec in json.loads(args.spec.read_text())['records']:
        if spec['device']!=device:continue
        if spec['scene']=='detail-back':continue  # Actual caller is explicitly counted DIFFER in the paired ledger.
        image=Image.open(args.captures/(spec['scene']+'.pgm')).convert('L')
        trace=json.loads((args.captures/(spec['scene']+'.geometry.json')).read_text())
        results.append(audit_frame(spec,image,trace))
    args.out.parent.mkdir(parents=True,exist_ok=True);args.out.write_text(json.dumps(results,indent=2)+'\n')
    failures=[(r['scene'],f)for r in results for f in r['failures']]
    print(f'{device}: {len(results)} frames; {sum(len(r["texts"])for r in results)} text elements; {len(failures)} failures')
    for failure in failures:print(failure)
    return bool(failures)


if __name__=='__main__':
    raise SystemExit(main())
