"""Intern byte-identical built-in font tables without changing the source faces.

Immutable metadata is interned across faces. BookSync 1-bit glyph payloads also
share profile-local byte pools; metric records use a lossless nine-byte encoding
in build outputs.
Canonical assets, reader faces, metrics, IDs and .cpfont records stay untouched.
"""

import argparse
import hashlib
from pathlib import Path
import re
import tempfile
import subprocess
import sys

# Match fontconvert.py's static arrays, not arbitrary C++ objects. Keep the
# declared element type and the entire normalized initializer in the key.
TABLE = re.compile(
    r"^static const (EpdUnicodeInterval|EpdLigaturePair|(?:u?int(?:8|16)_t)) "
    r"(\w+(?:Intervals|Kern(?:Left|Right)(?:Codepoints|ClassIds)|"
    r"KernRowOffsets|KernSparse(?:Cols|Values)|LigaturePairs))"
    r"\[\] = \{\n(.*?)^\};",
    re.MULTILINE | re.DOTALL,
)
FACE_INCLUDE = re.compile(r"^#include <builtinFonts/(\w+\.h)>$", re.MULTILINE)
COMMENT = re.compile(r"//[^\n]*|/\*.*?\*/", re.DOTALL)


def write_changed(path, text):
    if not path.exists() or path.read_text(encoding="utf-8") != text:
        with tempfile.NamedTemporaryFile(
            mode="w", encoding="utf-8", dir=path.parent, delete=False
        ) as output:
            temp_path = Path(output.name)
            try:
                output.write(text)
                output.close()
                temp_path.replace(path)
            finally:
                temp_path.unlink(missing_ok=True)


BITMAP = re.compile(r"static const uint8_t (booksync_\w+Bitmaps)\[\d+\] = \{\n(.*?)^\};", re.M | re.S)
GLYPHS = re.compile(r"static const EpdGlyph ((?:booksync|inter)_\w+Glyphs)\[\] = \{\n(.*?)^\};", re.M | re.S)
GLYPH_ROW = re.compile(r"\{\s*(-?\d+(?:\s*,\s*-?\d+){6})\s*\}")


def pool_booksync_bitmaps(faces):
    """Use EpdGlyph.dataOffset to intern exact packed bytes without runtime work.

    Separate C3/S3 pools keep linker GC from pulling S3-only glyphs into C3.
    Large fragments are inserted first so short punctuation can reuse substrings.
    No compressed-font alignment, metrics or kerning data is changed.
    """
    groups = {"c3": {}, "s3": {}}
    for name, face in faces.items():
        if not name.startswith("booksync_") or "* mode: 1-bit\n" not in face:
            continue
        bitmap, glyphs = BITMAP.search(face), GLYPHS.search(face)
        if not bitmap or not glyphs:
            raise ValueError(f"Cannot pool BookSync bitmap face {name}")
        data = bytes(int(value, 16) for value in re.findall(r"0x([0-9A-Fa-f]{2})", bitmap[2]))
        rows = [tuple(map(int, row.split(','))) for row in GLYPH_ROW.findall(glyphs[2])]
        fragments = [data[row[6]:row[6] + row[5]] for row in rows]
        if any(len(fragment) != row[5] for fragment, row in zip(fragments, rows)):
            raise ValueError(f"Invalid BookSync bitmap offset in {name}")
        groups["c3" if "_compact_" in name else "s3"][name] = bitmap, glyphs, rows, fragments
    declarations = []
    result = dict(faces)
    for profile, entries in groups.items():
        if not entries:
            continue
        pool = bytearray()
        offsets = {b"": 0}
        fragments = {value for entry in entries.values() for value in entry[3] if value}
        for fragment in sorted(fragments, key=lambda value: (-len(value), value)):
            offset = pool.find(fragment)
            if offset < 0:
                offset = len(pool)
                pool.extend(fragment)
            offsets[fragment] = offset
        symbol = f"booksync_{profile}_bitmaps"
        lines = ["    " + ", ".join(f"0x{value:02X}" for value in pool[i:i + 16]) + "," for i in range(0, len(pool), 16)]
        declarations.append(f"static const uint8_t {symbol}[] = {{\n" + "\n".join(lines) + "\n};\n")
        for name, (bitmap, glyphs, rows, pieces) in entries.items():
            replacements = iter(offsets[value] for value in pieces)
            def rewrite_row(match):
                values = list(map(int, match[1].split(',')))
                values[6] = next(replacements)
                return "{ " + ", ".join(map(str, values)) + " }"
            updated = GLYPH_ROW.sub(rewrite_row, glyphs[0])
            face = faces[name].replace(glyphs[0], updated)
            face = face.replace(bitmap[0], f"static constexpr auto& {bitmap[1]} = booksync_font_bitmaps::{symbol};")
            result[name] = face
    header = "#pragma once\n#include <stdint.h>\nnamespace booksync_font_bitmaps {\n" + "\n".join(declarations) + "}\n"
    return result, header


def compact_booksync_glyphs(faces):
    """Pack exact metrics, preserving canonical assets and every bitmap byte."""
    result = dict(faces)
    for name, face in faces.items():
        if not name.startswith(("booksync_", "inter_")) or "* mode: 1-bit\n" not in face:
            continue
        glyphs = GLYPHS.search(face)
        if not glyphs:
            raise ValueError(f"Missing glyphs: {name}")
        rows = [tuple(map(int, row.split(','))) for row in GLYPH_ROW.findall(glyphs[2])]
        if len(rows) > 65535:
            raise ValueError(f"Too many compact glyphs: {name}")
        data = bytearray()
        for w, h, advance, left, top, length, offset in rows:
            if not (0 <= w <= 255 and 0 <= h <= 255 and 0 <= advance <= 65535
                    and -128 <= left <= 127 and -128 <= top <= 127
                    and length == (w * h + 7) // 8 and 0 <= offset < 1 << 24):
                raise ValueError(f"Unrepresentable compact glyph in {name}")
            data.extend(bytes((w, h)) + advance.to_bytes(2, 'little')
                        + bytes((left & 255, top & 255)) + offset.to_bytes(3, 'little'))
        symbol = glyphs[1].removesuffix('Glyphs')
        lines = ['    ' + ', '.join(f'0x{v:02X}' for v in data[i:i+18]) + ','
                 for i in range(0, len(data), 18)]
        replacement = (f'static const uint8_t {symbol}PackedGlyphs[] = {{\n'
                       + '\n'.join(lines) + '\n};\n'
                       + f'static EpdCompactGlyphCache {symbol}GlyphCache{{}};\n'
                       + f'static const EpdCompactGlyphStorage {symbol}CompactGlyphs = '
                       + f'{{{symbol}PackedGlyphs, &{symbol}GlyphCache, {len(rows)}}};')
        face = face.replace(glyphs[0], replacement)
        start = f'static constexpr EpdFontData {symbol} = {{'
        if start not in face:
            raise ValueError(f'Missing font data: {name}')
        face = face.replace(start, f'static constexpr EpdFontData {symbol} = EpdFontData{{')
        face = face.replace('    ' + glyphs[1] + ',', '    nullptr, // metrics use compactGlyphs')
        # Font record is the last declaration emitted by fontconvert.py.
        end = face.rfind('};')
        face = face[:end] + f'}}.withCompactGlyphs(&{symbol}CompactGlyphs);' + face[end+2:]
        result[name] = face
    return result


def generate(source, output):
    """Generate a profile-local aggregate and return the number of shared tables."""
    manifest = (source / "all_faces.h").read_text(encoding="utf-8")
    names = FACE_INCLUDE.findall(manifest)
    if not names:
        raise ValueError("no built-in font faces in all_faces.h")
    faces = {name: (source / name).read_text(encoding="utf-8") for name in names}
    faces, bitmap_header = pool_booksync_bitmaps(faces)
    faces = compact_booksync_glyphs(faces)
    tables = {}
    keys = {}

    for name, face in faces.items():
        for match in TABLE.finditer(face):
            element_type, symbol, initializer = match.groups()
            normalized = re.sub(r"\s+", "", COMMENT.sub("", initializer))
            key = element_type, normalized
            keys[name, symbol] = key
            count, _ = tables.get(key, (0, initializer))
            tables[key] = count + 1, initializer

    shared = {}
    declarations = []
    for key, (count, initializer) in sorted(tables.items()):
        if count < 2:
            continue
        element_type, normalized = key
        digest = hashlib.sha256(f"{element_type}:{normalized}".encode()).hexdigest()
        symbol = f"table_{digest[:24]}"
        shared[key] = symbol
        declarations.append(f"static const {element_type} {symbol}[] = {{\n{initializer}}};\n")

    output.mkdir(parents=True, exist_ok=True)
    write_changed(output / "BookSyncBitmapPools.generated.h", bitmap_header)
    write_changed(
        output / "BuiltinFontTables.generated.h",
        "#pragma once\n#include <EpdFontData.h>\n\n"
        "namespace builtin_font_tables {\n\n"
        + "\n".join(declarations)
        + "\n}  // namespace builtin_font_tables\n",
    )
    for name, face in faces.items():
        def replace(match):
            symbol = match[2]
            shared_symbol = shared.get(keys[name, symbol])
            if shared_symbol is None:
                return match[0]
            return f"static constexpr auto& {symbol} = builtin_font_tables::{shared_symbol};"

        write_changed(output / name, TABLE.sub(replace, face))

    # Preserve the manifest's existing scalable/bitmap profile gate. Both
    # common declarations and transformed faces stay private to this include.
    manifest = FACE_INCLUDE.sub(r'#include "\1"', manifest)
    write_changed(
        output / "BuiltinFontsShared.generated.h",
        '#pragma once\n#include "BuiltinFontTables.generated.h"\n#include "BookSyncBitmapPools.generated.h"\n'
        + manifest.removeprefix("#pragma once\n"),
    )
    return len(shared)


try:
    Import("env")  # PlatformIO/SCons
except NameError:
    if __name__ == "__main__":
        parser = argparse.ArgumentParser(description=__doc__)
        parser.add_argument("source", type=Path)
        parser.add_argument("output", type=Path)
        args = parser.parse_args()
        print(f"Shared {generate(args.source, args.output)} built-in font tables")
else:
    if (env.GetProjectOption("custom_firmware_device_type", "") == "x3-x4"
            or env.GetProjectOption("board_build.mcu", "") == "esp32s3"):
        subprocess.run([sys.executable, str(Path(env.subst("$PROJECT_DIR")) / "scripts/booksync_font_subset.py")], check=True)
        source = Path(env.subst("$PROJECT_DIR")) / "lib/EpdFont/builtinFonts"
        output = Path(env.subst("$BUILD_DIR")) / "crossink_builtin_fonts"
        count = generate(source, output)
        env.Append(CPPPATH=[str(output)], CPPDEFINES=["CROSSINK_SHARED_BUILTIN_FONT_TABLES"])
        print(f"Shared {count} built-in font tables")
