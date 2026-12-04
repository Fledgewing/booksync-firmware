# Lossless built-in UI metrics

`share_builtin_tables.py` transforms BookSync's and native Inter UI uncompressed 1-bit
built-ins at build time. Canonical font assets remain unchanged. Each glyph's
16-byte native record becomes nine explicit little-endian bytes: width and
height (one byte each), fp4 advance (two), signed left and top (one each), and
bitmap offset (three). Bitmap length is exactly `(width * height + 7) / 8`.
The generator rejects records outside these bounds. Bitmap pools, codepoint
intervals and kerning are unchanged; no glyphs or locales are removed.

`EpdFont::findGlyph` decodes into four static slots per face (76 bytes on both
ESP32 targets). This avoids heap allocation or expanding a whole face in RAM.
Consume or copy the returned metric record before further lookups, as with
on-demand fonts. Rendering uses the existing renderer lock; these UI-only
caches are not a concurrent font service. Other faces cannot evict these slots.
The five Inter UI faces add five 76-byte static caches (380 bytes); no heap allocation
is introduced. Retained Bitter/Lexend reader fonts, compressed font groups and SD `.cpfont` serialization retain
their native records and existing paths.

Run `python3 test/scripts/test_compact_builtin_glyphs.py` to compare the
production C++ decoder against every canonical glyph: metrics, bitmap bytes,
coverage and all reachable kerning pairs, with scalable fonts on and off.
The existing subset and presentation-kit guards still apply.

For optional hardware verification, open the Home widgets, Library list and
paged footer on Pro, Classic and X3. Small text, clock digits, bold buttons and
pagination should retain the same pixels. No cache reset is required; these
are firmware-resident assets. This change was validated without device access.
