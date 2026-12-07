"""Negative controls for native-pixel parity measurements."""
import importlib.util
from pathlib import Path
import unittest
import os
import subprocess
import tempfile
from PIL import Image, ImageDraw

ROOT = Path(__file__).resolve().parents[2]
spec = importlib.util.spec_from_file_location('elements', ROOT / 'test/simulator/parity_elements.py')
elements = importlib.util.module_from_spec(spec)
spec.loader.exec_module(elements)


class ParityElementsTest(unittest.TestCase):
    def test_offset_uses_pixel_ink_and_rejects_five_pixels(self):
        record = {'expected': {'word': 'skipped', 'mockup_ink_bbox': [138, 300, 181, 312]}}
        boxes = [{'text': 'skipped', 'x': 137, 'y': 297, 'width': 45, 'height': 25}]
        for delta in [0, 4, 5]:
            image = Image.new('L', (480, 800), 255)
            ImageDraw.Draw(image).rectangle((138, 300 + delta, 180, 311 + delta), fill=0)
            if delta <= 4:
                self.assertEqual(elements.measure(record, image, boxes)['vertical_delta'], delta)
            else:
                with self.assertRaisesRegex(AssertionError, 'offset beyond acceptance'):
                    elements.measure(record, image, boxes)

    def test_native_frame_keeps_four_pixel_word_limit(self):
        record = {'row': 'series-ready', 'profile': 'pro',
                  'expected': {'word': 'Download', 'mockup_ink_bbox': [138, 300, 181, 312]}}
        boxes = [{'text': 'Download', 'x': 137, 'y': 313, 'width': 45, 'height': 25}]
        for delta in (0, 4, 5):
            image = Image.new('L', (480, 800), 255)
            ImageDraw.Draw(image).rectangle((138, 316 + delta, 180, 327 + delta), fill=0)
            if delta <= 4:
                self.assertEqual(elements.measure(record, image, boxes, native_frame=True)['vertical_delta'], delta)
            else:
                with self.assertRaisesRegex(AssertionError, 'offset beyond acceptance'):
                    elements.measure(record, image, boxes, native_frame=True)

    def test_native_modal_reflow_keeps_four_pixel_center_limit(self):
        record = {'row': 'series-preview', 'profile': 'pro', 'expected': {
            'mockup_shadow': 5, 'mockup_modal_edges': [[223, 24, 456], [578, 24, 456]]}}
        for delta in (0, 4, 5):
            image = Image.new('L', (480, 800), 255)
            draw = ImageDraw.Draw(image)
            draw.rectangle((29, 255 + delta, 460, 609 + delta), fill=153)
            draw.rectangle((24, 250 + delta, 455, 604 + delta), fill=255, outline=0, width=2)
            if delta <= 4:
                self.assertEqual(elements.measure(record, image, [], native_frame=True)['shadow_width'], 5)
            else:
                with self.assertRaisesRegex(AssertionError, 'native panel center'):
                    elements.measure(record, image, [], native_frame=True)

    def test_shadow_requires_presence_lightness_and_five_pixel_extent(self):
        record = {'expected': {'mockup_shadow': 5, 'mockup_modal_edges': [[223, 24, 456], [578, 24, 456]]}}
        for width in [0, 5, 10]:
            image = Image.new('L', (480, 800), 255)
            draw = ImageDraw.Draw(image)
            if width:
                draw.rectangle((29, 226, 455 + width, 577 + width), fill=153)
            draw.rectangle((24, 221, 455, 577), fill=255, outline=0, width=2)
            if width == 5:
                self.assertEqual(elements.measure(record, image, [])['shadow_width'], 5)
            else:
                with self.assertRaisesRegex(AssertionError, 'shadow'):
                    elements.measure(record, image, [])

    def test_weight_uses_complete_word_density(self):
        record = {'expected': {'ratio': .788, 'mockup_density': 615 / (75 * 21)}}
        for stride in [2, 5]:
            image = Image.new('L', (480, 800), 255)
            for y in range(44, 66):
                for x in range(94, 169):
                    if (x + y) % stride == 0:
                        image.putpixel((x, y), 0)
            if stride == 2:
                self.assertGreaterEqual(elements.measure(record, image, [])['density_ratio'], .8)
            else:
                with self.assertRaisesRegex(AssertionError, 'weight below calibrated floor'):
                    elements.measure(record, image, [])

    def test_missing_non_text_outline_is_rejected(self):
        with self.assertRaisesRegex(AssertionError, 'missing modal outline'):
            elements.panel_bounds(Image.new('L', (480, 800), 255))

    def test_rounded_panel_bounds_include_the_outer_vertical_edges(self):
        image = Image.new('L', (480, 800), 255)
        ImageDraw.Draw(image).rounded_rectangle((16, 196, 463, 648), radius=13, outline=0, width=2)
        self.assertEqual(elements.panel_bounds(image), (16, 196, 464, 649))

    def test_clipped_row_does_not_move_its_divider_into_view(self):
        record = {'expected': {'word': 'Glass', 'mockup_ink_bbox': [60, 502, 99, 513]}}
        boxes = [{'text': '8 · Glass Sea', 'x': 39, 'y': 499, 'width': 110, 'height': 20}]
        image = Image.new('L', (480, 800), 255)
        draw = ImageDraw.Draw(image)
        draw.rectangle((60, 502, 99, 512), fill=0)
        self.assertEqual(elements.measure(record, image, boxes)['vertical_delta'], 0)
        draw.line((34, 514, 444, 514), fill=0)
        with self.assertRaisesRegex(AssertionError, 'extra clipped-row divider'):
            elements.measure(record, image, boxes)

    def test_production_rounded_masks_preserve_rectangle_defaults(self):
        source = (ROOT / 'src/components/BookSyncPresentation.cpp').read_text()
        body = 'bool containsRoundedPixel' + source.split('bool containsRoundedPixel', 1)[1].split('\nvoid encodePlane', 1)[0]
        harness = '''#include <algorithm>
#include <cassert>
struct Rect { int x,y,width,height; };
''' + body + '''
int main() {
  const Rect b{16,196,448,453};
  for (int y=195; y<=649; ++y) for (int x=15; x<=464; ++x) {
    const bool rectangle=x>=16 && x<464 && y>=196 && y<649;
    assert(containsRoundedPixel(b,0,x,y)==rectangle);
    assert(containsRoundedPixel(b,13,x,y)==containsRoundedPixel(b,13,479-x,844-y));
    if (!rectangle) assert(!containsRoundedPixel(b,13,x,y));
  }
  assert(!containsRoundedPixel(b,13,16,196));
  assert(containsRoundedPixel(b,13,40,648));
  assert(!containsRoundedPixel(Rect{0,0,0,0},0,0,0));
}
'''
        with tempfile.TemporaryDirectory() as directory:
            cpp = Path(directory) / 'mask.cpp'
            binary = Path(directory) / 'mask'
            cpp.write_text(harness)
            subprocess.run([os.environ.get('CXX', 'c++'), '-std=c++20', str(cpp), '-o', str(binary)], check=True)
            subprocess.run([str(binary)], check=True)


class Audit4Test(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        import sys
        sys.path.insert(0, str(ROOT / 'test/simulator'))
        import audit4_checks
        cls.checks = audit4_checks

    def test_modal_rejects_background_marker_indentation_and_faded_outline(self):
        for defect in ('none', 'marker', 'indentation', 'outline', 'lost-modal-focus'):
            with self.subTest(defect=defect):
                image = Image.new('L', (528, 792), 255)
                data = {'texts': [{'label': 'Glasswater', 'layer': 0, 'slot': [20, 173, 400, 28]}],
                        'controls': [{'layer': 1, 'focused': True}]}
                if defect == 'marker':
                    data['texts'].append({'label': '>', 'layer': 0})
                if defect == 'indentation':
                    data['texts'][0]['slot'][0] = 44
                if defect == 'outline':
                    ImageDraw.Draw(image).line((12, 164, 12, 215), fill=200)
                if defect == 'lost-modal-focus':
                    data['controls'][0]['focused'] = False
                if defect == 'none':
                    self.checks.check_download(image, data)
                else:
                    with self.assertRaises(AssertionError):
                        self.checks.check_download(image, data)

    def test_reading_counter_rejects_original_eight_pixel_offset(self):
        for delta in (0, 8):
            image = Image.new('L', (480, 800), 255)
            ImageDraw.Draw(image).rectangle((189 + delta, 168, 198 + delta, 190), fill=0)
            boxes = [{'text': '1', 'x': 188 + delta, 'y': 160},
                     {'text': 'reading', 'x': 206 + delta, 'y': 181}]
            if delta == 0:
                self.checks.check_counter(image, boxes)
            else:
                with self.assertRaisesRegex(AssertionError, 'reading counter position'):
                    self.checks.check_counter(image, boxes)


if __name__ == '__main__':
    unittest.main()
