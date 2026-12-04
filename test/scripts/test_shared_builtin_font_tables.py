"""Validate deduplication without the ESP toolchain or font source dependencies."""

import importlib.util
from pathlib import Path
import re
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]
FONT_DIR = ROOT / "lib/EpdFont/builtinFonts"
SCRIPT = ROOT / "lib/EpdFont/scripts/share_builtin_tables.py"
SPEC = importlib.util.spec_from_file_location("share_builtin_tables", SCRIPT)
share = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(share)

ALIAS = re.compile(r"static constexpr auto& (\w+) = builtin_font_tables::(\w+);")
PAYLOAD = re.compile(r"static const (\w+) (\w+)\[\] = \{\n(.*?)^\};", re.MULTILINE | re.DOTALL)


def normalize(initializer):
    return re.sub(r"\s+|//[^\n]*|/\*.*?\*/", "", initializer, flags=re.DOTALL)


class BuiltinFontTablesTest(unittest.TestCase):
    def test_inter_ui_faces_include_azerbaijani_and_persian_coverage(self):
        for face in ("inter_8_regular", "inter_10_regular", "inter_10_bold", "inter_12_regular", "inter_12_bold"):
            with self.subTest(face=face):
                header = (FONT_DIR / f"{face}.h").read_text()
                intervals = header.split(f"{face}Intervals[] = {{", 1)[1].split("};", 1)[0]
                ranges = [
                    (int(start, 16), int(end, 16))
                    for start, end in re.findall(r"\{\s*(0x[0-9A-Fa-f]+),\s*(0x[0-9A-Fa-f]+),", intervals)
                ]
                for cp in (0x018F, 0x0259, 0x064B, 0x0650, 0x0654, 0x066A):
                    self.assertTrue(any(start <= cp <= end for start, end in ranges), f"missing U+{cp:04X}")

    def test_real_header_payloads_and_inputs_are_preserved(self):
        source = {entry.name: entry.read_text() for entry in FONT_DIR.glob("*.h")}
        ids_before = (ROOT / "src/fontIds.h").read_bytes()
        with tempfile.TemporaryDirectory() as temp:
            out = Path(temp)
            unique_shared = share.generate(FONT_DIR, out)
            self.assertGreater(unique_shared, 0)
            shared_header = (out / "BuiltinFontTables.generated.h").read_text()
            tables = {
                symbol: (kind, initializer)
                for kind, symbol, initializer in PAYLOAD.findall(shared_header)
            }
            self.assertEqual(unique_shared, len(tables))
            self.assertEqual(len(tables), len({(kind, normalize(value)) for kind, value in tables.values()}))

            pooled, bitmap_header = share.pool_booksync_bitmaps({name: source[name] for name in share.FACE_INCLUDE.findall(source["all_faces.h"])})
            self.assertEqual((out / "BookSyncBitmapPools.generated.h").read_text(), bitmap_header)
            compact = share.compact_booksync_glyphs(pooled)
            for filename in share.FACE_INCLUDE.findall(source["all_faces.h"]):
                generated = (out / filename).read_text()
                original_matches = {match[2]: match for match in share.TABLE.finditer(compact[filename])}

                def undo_alias(match):
                    name, alias = match.groups()
                    kind, initializer = tables[alias]
                    original = original_matches[name]
                    self.assertEqual((kind, normalize(initializer)), (original[1], normalize(original[3])))
                    return original[0]

                # Metadata sharing changes only aliases. BookSync byte-pool changes
                # are checked independently by decoding every glyph below.
                self.assertEqual(ALIAS.sub(undo_alias, generated), compact[filename])

            expected_manifest = source["all_faces.h"].replace("<builtinFonts/", '"').replace(".h>", '.h"')
            aggregate = (out / "BuiltinFontsShared.generated.h").read_text()
            self.assertEqual(
                aggregate.replace('#include "BuiltinFontTables.generated.h"\n', "").replace('#include "BookSyncBitmapPools.generated.h"\n', ""),
                expected_manifest,
            )

            mtimes = {entry.name: entry.stat().st_mtime_ns for entry in out.iterdir()}
            self.assertEqual(share.generate(FONT_DIR, out), unique_shared)
            self.assertEqual({entry.name: entry.stat().st_mtime_ns for entry in out.iterdir()}, mtimes)

        self.assertEqual({entry.name: entry.read_text() for entry in FONT_DIR.glob("*.h")}, source)
        self.assertEqual((ROOT / "src/fontIds.h").read_bytes(), ids_before)

    def test_every_pooled_glyph_retains_metrics_and_exact_pixels(self):
        faces = {path.name: path.read_text() for path in FONT_DIR.glob("booksync_*.h")}
        pooled, header = share.pool_booksync_bitmaps(faces)
        pools = {name: bytes(int(value, 16) for value in re.findall(r"0x([0-9A-F]{2})", body))
                 for name, body in re.findall(r"static const uint8_t (\w+)\[\] = \{\n(.*?)\n\};", header, re.S)}
        for name, original in faces.items():
            with self.subTest(face=name):
                bitmap = bytes(int(value, 16) for value in re.findall(r"0x([0-9A-F]{2})", share.BITMAP.search(original)[2]))
                old = [tuple(map(int, row.split(','))) for row in share.GLYPH_ROW.findall(share.GLYPHS.search(original)[2])]
                new = [tuple(map(int, row.split(','))) for row in share.GLYPH_ROW.findall(share.GLYPHS.search(pooled[name])[2])]
                pool_name = 'booksync_c3_bitmaps' if '_compact_' in name else 'booksync_s3_bitmaps'
                self.assertIn('booksync_font_bitmaps::' + pool_name, pooled[name])
                self.assertEqual(len(old), len(new))
                for a, b in zip(old, new):
                    self.assertEqual(a[:6], b[:6])
                    self.assertEqual(bitmap[a[6]:a[6] + a[5]], pools[pool_name][b[6]:b[6] + b[5]])
        for profile in ['c3', 's3']:
            raw = sum(len(bytes(int(value, 16) for value in re.findall(r"0x([0-9A-F]{2})", share.BITMAP.search(text)[2])))
                      for name, text in faces.items() if ('_compact_' in name) == (profile == 'c3'))
            self.assertLess(len(pools['booksync_' + profile + '_bitmaps']), raw)

    def test_type_is_part_of_identity_and_bitmap_is_not_eligible(self):
        with tempfile.TemporaryDirectory() as temp:
            source = Path(temp)
            output = source / "out"
            (source / "all_faces.h").write_text(
                "#pragma once\n#include <builtinFonts/one.h>\n#include <builtinFonts/two.h>\n"
            )
            (source / "one.h").write_text(
                "static const uint8_t oneKernLeftClassIds[] = {\n    0, 1,\n};\n"
                "static const uint16_t oneKernLeftCodepoints[] = {\n    0, 1,\n};\n"
                "static const uint8_t oneBitmaps[] = {\n    0, 1,\n};\n"
            )
            (source / "two.h").write_text(
                "static const uint8_t twoKernLeftClassIds[] = {\n    0,1, // comment\n};\n"
                "static const uint8_t twoBitmaps[] = {\n    0, 1,\n};\n"
            )
            self.assertEqual(share.generate(source, output), 1)
            self.assertIn("static constexpr auto& oneKernLeftClassIds", (output / "one.h").read_text())
            self.assertIn("static constexpr auto& twoKernLeftClassIds", (output / "two.h").read_text())
            self.assertIn("static const uint16_t oneKernLeftCodepoints", (output / "one.h").read_text())
            self.assertIn("static const uint8_t twoBitmaps", (output / "two.h").read_text())


if __name__ == "__main__":
    unittest.main()
