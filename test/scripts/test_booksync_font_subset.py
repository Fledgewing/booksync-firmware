"""Fail on new UI copy outside the subset or a missing generated native glyph."""
import importlib.util
import json
from pathlib import Path
import re
import unittest
import tempfile
import subprocess
import sys
from fontTools.ttLib import TTFont

ROOT = Path(__file__).resolve().parents[2]
SPEC = importlib.util.spec_from_file_location('subset', ROOT / 'scripts/booksync_font_subset.py')
subset = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(subset)
FONT_DIR = ROOT / 'lib/EpdFont/builtinFonts'


def coverage(text):
    block = text.split('Intervals[] = {', 1)[1].split('};', 1)[0]
    return {cp for a, b in re.findall(r'\{\s*0x([0-9A-Fa-f]+),\s*0x([0-9A-Fa-f]+),', block)
            for cp in range(int(a, 16), int(b, 16) + 1)}


class BookSyncSubsetTest(unittest.TestCase):
    def test_every_supported_copy_character_is_in_manifest(self):
        manifest = set(json.loads(subset.MANIFEST.read_text())['codepoints'])
        self.assertFalse(set(subset.required_codepoints()) - manifest, 'Run scripts/booksync_font_subset.py --write and regenerate')
        self.assertTrue(set(range(32, 127)) <= manifest)
        self.assertTrue(set(map(ord, '●◐○↻›‹…·≈')) <= manifest)

    def test_every_role_has_all_requested_native_glyphs(self):
        wanted = set(json.loads(subset.MANIFEST.read_text())['codepoints'])
        for path in FONT_DIR.glob('booksync_*.h'):
            with self.subTest(font=path.name):
                text = path.read_text()
                command = next(line for line in text.splitlines() if 'Command used:' in line)
                ranges = [tuple(int(value, 16) for value in match) for match in re.findall(r'--additional-intervals 0x([0-9a-fA-F]+),0x([0-9a-fA-F]+)', command)]
                source = command.split()[-1]
                font = TTFont((ROOT / 'lib/EpdFont/scripts' / source).resolve())
                available = set(font.getBestCmap())
                font.close()
                expected = {cp for cp in wanted & available if any(a <= cp <= b for a, b in ranges)}
                actual = coverage(text)
                self.assertFalse(expected - actual, f'missing native glyphs: {expected - actual}')
                self.assertFalse(actual - wanted, 'unused role glyphs should not ship')

    def test_role_assets_have_the_requested_source_weight(self):
        # Check the actual source face, not the generated filename: the old
        # Bitter-Regular.ttf is a weight-500 Medium instance.
        roles = {'row_bold': 700, 'row_compact_bold': 700,
                 'label_bold': 700, 'label_compact_bold': 700,
                 'widget_label_bold': 700, 'widget_title_bold': 700,
                 'widget_count_semibold': 600, 'clock_semibold': 600, 'widget_eyebrow_semibold': 600, 'widget_action_semibold': 600,
                 'cover_caption_medium': 500, 'cover_caption_compact_medium': 500,
                 'serif_regular': 400, 'body_regular': 400,
                 'caption_regular': 400, 'value_regular': 400}
        for role, expected in roles.items():
            with self.subTest(role=role):
                command = next(line for line in (FONT_DIR / ('booksync_' + role + '.h')).read_text().splitlines()
                               if 'Command used:' in line)
                font = TTFont((ROOT / 'lib/EpdFont/scripts' / command.split()[-1]).resolve())
                self.assertEqual(font['OS/2'].usWeightClass, expected)
                font.close()

    def test_clock_is_native_digits_only_and_small_faces_are_hinted(self):
        clock = (FONT_DIR / 'booksync_clock_semibold.h').read_text()
        self.assertEqual(coverage(clock), set(map(ord, '0123456789:')))
        self.assertIn('34 --dpi 72', clock)
        roles = ['caption_regular', 'caption_bold', 'caption_compact_regular', 'caption_compact_bold',
                 'value_regular', 'value_compact_regular', 'back_bold', 'back_compact_bold',
                 'surface_caption_regular', 'surface_caption_bold', 'widget_eyebrow_semibold', 'widget_action_semibold', 'widget_count_semibold']
        roles += ['micro8_regular']
        roles += [f'micro{size}_{weight}' for size in (9, 10, 11, 13) for weight in ('regular', 'bold')]
        for role in roles:
            text = (FONT_DIR / f'booksync_{role}.h').read_text()
            self.assertIn('--monochrome', text, role)
            self.assertIn(ord('δ'), coverage(text), role)
            if role.startswith(('micro', 'caption', 'widget_count')):
                self.assertIn(ord('≈'), coverage(text), role)
    def test_count_digits_keep_distinct_regular_and_bold_sources(self):
        for name, expected in [('inter_16_numbers_regular', 400), ('inter_16_numbers', 700)]:
            with self.subTest(face=name):
                text = (FONT_DIR / (name + '.h')).read_text()
                command = next(line for line in text.splitlines() if 'Command used:' in line)
                source = next(token for token in command.split() if token.endswith('.ttf'))
                with TTFont((ROOT / 'lib/EpdFont/scripts' / source).resolve()) as font:
                    self.assertEqual(font['OS/2'].usWeightClass, expected)
                self.assertEqual(coverage(text), set(range(ord('0'), ord('9') + 1)))

    def test_guard_rejects_missing_copy_character(self):
        manifest = json.loads(subset.MANIFEST.read_text())
        manifest['codepoints'].remove(ord('é'))
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder) / 'broken.json'
            path.write_text(json.dumps(manifest))
            result = subprocess.run([sys.executable, str(ROOT / 'scripts/booksync_font_subset.py'),
                                     '--manifest', str(path)], capture_output=True, text=True)
            self.assertNotEqual(result.returncode, 0)
            self.assertIn('U+00E9', result.stderr)


if __name__ == '__main__':
    unittest.main()
