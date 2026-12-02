#!/usr/bin/env python3
"""Keep synthetic sleep captions readable without changing unrelated artwork."""
import importlib.util
from pathlib import Path
import unittest
from PIL import Image, ImageChops

ROOT = Path(__file__).resolve().parents[2]
spec = importlib.util.spec_from_file_location('sleep_scenes', ROOT / 'test/simulator/sleep_scenes.py')
scenes = importlib.util.module_from_spec(spec)
spec.loader.exec_module(scenes)


class SleepArtTest(unittest.TestCase):
    def test_caption_counters_have_solid_backing_and_art_stays_dithered(self):
        for asset in ('current', 'bar', 'two-line'):
            with self.subTest(asset=asset), Image.open(ROOT / f'test/fixtures/f42/art-{asset}.png') as source:
                gray = source.convert('L')
                actual = scenes.cached_art(source)
                original = gray.convert('1')
                for box in scenes.ART_CAPTIONS:
                    expected = gray.crop(box).convert('1', dither=Image.Dither.NONE)
                    self.assertIsNone(ImageChops.difference(actual.crop(box), expected).getbbox())
                    # Prove the test catches the previous noisy conversion.
                    self.assertIsNotNone(ImageChops.difference(original.crop(box), expected).getbbox())
                    # Remove allowed changes before checking the rest of the art.
                    original.paste(actual.crop(box), box)
                self.assertIsNone(ImageChops.difference(actual, original).getbbox())


if __name__ == '__main__':
    unittest.main()
