#!/usr/bin/env python3
"""The measured gate rejects moved ink, insufficient weight and missing controls."""
import copy
from pathlib import Path
import sys
import unittest
from PIL import Image, ImageDraw, ImageFont
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'simulator'))
from detail_elements import audit_frame, ink
from detail_spec import mask_bounds


class DetailElements(unittest.TestCase):
    def fixture(self):
        image=Image.new('L',(480,800),255)
        draw=ImageDraw.Draw(image)
        draw.line((0,57,479,57),fill=0)
        draw.line((0,750,479,750),fill=0)
        draw.text((20,120),'Word',font=ImageFont.load_default(size=18),fill=0)
        box=[18,118,85,145]
        bounds,_=ink(image,box)
        mask=image.crop(tuple(bounds)).point(lambda p:255 if p<128 else 0)
        density=sum(mask.histogram()[1:])/((bounds[2]-bounds[0])*(bounds[3]-bounds[1]))
        word=dict(text='Word',box=[20,120,65,25],ink=bounds,density=density)
        element=dict(selector='.body',text='Word',box=[18,118,100,27],size=18,weight='400',primary=False,
                     white=False,lines=[[20,120,65,25]],words=[word],line_ink=[dict(ink=bounds,density=density)])
        spec=dict(scene='detail-test',device='pro',width=480,height=800,elements=[element],cover=None,control_profiles=[],
                  header=[0,0,480,58],footer=[0,750,480,50])
        trace=[dict(x=18,y=118,width=67,height=27,text='Word',contained=True),
               dict(x=18,y=118,width=67,height=27,text='@w:Word',contained=True)]
        return spec,image,trace

    def test_reference_range_does_not_include_previous_line_descenders(self):
        image=Image.new('L',(100,100),255)
        draw=ImageDraw.Draw(image)
        draw.rectangle((20,49,22,49),fill=0)  # Prior line's descender overlaps Range, outside the element.
        draw.rectangle((20,55,50,65),fill=0)
        self.assertEqual(mask_bounds(image,[20,49,60,22])['ink'][1],49)
        self.assertEqual(mask_bounds(image,[20,49,60,22],clip=[20,50,60,21])['ink'][1],55)

    def test_unmodified_ink_passes(self):
        self.assertFalse(audit_frame(*self.fixture())['failures'])

    def test_six_pixel_shift_fails_but_four_pixels_is_allowed(self):
        for shift,expected in [(4,False),(6,True)]:
            spec,image,trace=self.fixture()
            shifted=Image.new('L',image.size,255)
            shifted.paste(image.crop((0,100,480,180)),(shift,100))
            draw=ImageDraw.Draw(shifted)
            draw.line((0,57,479,57),fill=0);draw.line((0,750,479,750),fill=0)
            for record in trace:record['x']+=shift
            self.assertEqual(bool(audit_frame(spec,shifted,trace)['failures']),expected)

    def test_regularized_pixels_below_weight_floor_fail(self):
        spec,image,trace=self.fixture()
        for y in range(118,145):
            for x in range(18,85):
                if (x+y)%3==0:image.putpixel((x,y),255)
        failures=audit_frame(spec,image,trace)['failures']
        self.assertTrue(any('weight' in str(f)for f in failures))

    def test_missing_native_word_trace_cannot_pass(self):
        spec,image,trace=self.fixture()
        self.assertTrue(audit_frame(spec,image,trace[:1])['failures'])

    def test_missing_control_and_moved_footer_fail(self):
        spec,image,trace=self.fixture()
        control=copy.deepcopy(spec['elements'][0]);control['selector']='.action';control['primary']=True
        spec['elements'].append(control)
        failures=audit_frame(spec,image,trace)['failures']
        self.assertTrue(any(f.get('element')=='actions'for f in failures))
        spec,image,trace=self.fixture()
        ImageDraw.Draw(image).line((0,750,479,750),fill=255)
        ImageDraw.Draw(image).line((0,756,479,756),fill=0)
        self.assertTrue(any(f['element']=='footer rule'for f in audit_frame(spec,image,trace)['failures']))


if __name__=='__main__':unittest.main()
