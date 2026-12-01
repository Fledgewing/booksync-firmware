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
