"""Caption approximation signs must use their native face, not a shrunken fallback."""
from pathlib import Path
import re
import unittest

ROOT = Path(__file__).resolve().parents[2]


class CaptionSymbolsTest(unittest.TestCase):
    def test_approximation_is_present_and_keeps_two_separate_strokes(self):
        for variant in ('', '_compact'):
            for style in ('regular', 'bold'):
                name = f'booksync_caption{variant}_{style}'
                with self.subTest(face=name):
                    header = (ROOT / 'lib/EpdFont/builtinFonts' / (name + '.h')).read_text()
                    match = re.search(r'\{([^{}]+)\}, // U\+2248\b', header)
                    self.assertIsNotNone(match, '≈ must not fall back to the tiny retained UI face')
                    width, height, advance, left, top, size, offset = map(int, match[1].split(','))
                    self.assertGreaterEqual(height, 5)
                    self.assertGreaterEqual(advance, 7 * 16)
                    payload = re.search(name + r'Bitmaps\[\d+\] = \{(.*?)\};', header, re.S)[1]
                    pixels = bytes(int(v, 16) for v in re.findall(r'0x([0-9a-fA-F]{2})\b', payload))
                    glyph = pixels[offset:offset + size]
                    rows = [any(glyph[(y * width + x) // 8] & (0x80 >> ((y * width + x) % 8))
                                for x in range(width)) for y in range(height)]
                    runs = sum(on and (y == 0 or not rows[y - 1]) for y, on in enumerate(rows))
                    self.assertEqual(runs, 2, '≈ must retain two distinct ink strokes')


if __name__ == '__main__':
    unittest.main()
