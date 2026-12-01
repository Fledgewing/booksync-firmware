# Shared style and input inventory integration

Resolved upstream by #130 `30303c1c`: canonical geometry is now in
`booksync/interface/Style.h`, with the native compatibility wrapper and full
input inventory. #128 uses that canonical header and keeps its earlier public
`PresentationStyle.h` only as a forwarding include. Do not reapply the historical
move below or duplicate the geometry definitions when stacking this head.

The complete #128 host command found an existing integration failure after
stacking #130 `b735ff767`: all 267 CTest cases passed, but the unchanged UI
boundary guard rejected upstream inputs missing from `module-layers.json` and
`src/booksync/ui/widgets/Continue.cpp` including a native component header.
This is a code/inventory fix, not an assertion or guard relaxation.

Applied only on #128; no other PR branch is edited. Shared consumers can adopt
the following exact change upstream, without applying it twice:

1. Move the definitions of `BookSyncStyle` from
   `src/components/BookSyncStyle.h` into
   `src/booksync/interface/PresentationStyle.h`. They are immutable scalar,
   enum and value-struct geometry with pure constexpr calculations. No native,
   service, storage or protocol dependency belongs in this header. Express the
   existing boolean conditions as equivalent nested ternaries, avoiding `&&`
   in the public value header; the unchanged pointer/reference guard rejects
   ampersands. Keep every style value and calculation result identical.
2. Keep `src/components/BookSyncStyle.h` as a compatibility wrapper including
   only `booksync/interface/PresentationStyle.h`. Native controls retain their
   existing include path and consume the same canonical definitions.
3. Change Continue.cpp's include to
   `booksync/interface/PresentationStyle.h`, preserving isolated public-header
   compilation and the existing symbol-closure contract.
4. Inventory the actual new font headers, source fonts/licenses, subset data
   and generator, scaled-glyph helper and style bridge. Refresh the exact
   includes for all_faces.h, GfxRenderer.cpp, BookSyncPresentation.cpp and
   TouchActionButtons.h, with explicit dependency rationales. Do not change
   boundary.py, its allowed includes, symbol scanner or rejection fixtures.

Reproduce and verify with `python3 tools/test/test-update-host.py --jobs 6`.
The full runner builds all 24 area executables and runs every registered case,
the entire boundary rejection suite, UI/public include and symbol closure, and
both offline Library boots, as well as the complete changed Python suites.
Pixels and geometry must remain identical; all style values are preserved.
