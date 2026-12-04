# FK shared presentation kit

`src/components/BookSyncPresentation.{h,cpp}` is stateless presentation over the
retained renderer. Callers supply translated labels and cached Library values;
paint never reads Library, network or device status. Geometry uses oriented
bezel-safe bounds and the profile width. X4 Pro uses filled rounded primary
buttons, Classic uses rounded focus outlines, and X3 uses square text actions
and a focus chevron, matching the approved profile distinction.

Reuse: `TouchActionButtons::vertical` and `indexAt` remain the shared action
geometry/hit-test seam; `horizontal` and opt-in appearances extend it without
changing existing callers. `GfxRenderer::drawRoundedRect`, `fillRoundedRect`,
`getTextWidth` and `getTextVerticalBounds` supply drawing and measurement.
The header uses a bold “‹ Back” capsule with a two-pixel outline. The footer
places “Tap a choice” at the left and “BookSync 0.12” at the right.
The kit intentionally avoids `CompactHeader`/theme status reads because these
Library screens must render cached presentation values only.

Pro/Classic titles use a dedicated bold Bitter face at 28px (14pt at 144 DPI),
generated with `--booksync-title-only`. Previously `BITTER_14_FONT_ID` used the
reader's 150-DPI conversion (29.17px), enough to wrap mockup headings. Both CSS
and the kit use zero title tracking; the mockup content is 444px and native
bezel-safe content can be slightly narrower. The mockup browser resolves its
serif stack to Iowan Old Style; Bitter remains the existing firmware serif,
so glyph shapes are not an exact face match. Do not label that as an approved
deviation. Reader fonts and converter defaults are unchanged.
X3 retains its installed sans title. The older X4 in the bundled C3 image
retains its existing Bitter reader title; the new title asset is S3-only.
The component test checks that this non-X3 C3 role still resolves a registered
font instead of returning an ID excluded from C3 startup. Six compact Inter
role faces come from the retained TTF/converter (`--booksync-only`): body/brand
18px, labels/actions about 17px, values 14px, and captions/sections 12px. An explicit 144-DPI
conversion maps 9pt/6pt to the mockup's 18px/12px; labels use the retained 150-DPI
8pt scale. Kit-only half-coverage 1-bit threshold (8/15) avoids thick light edges.
The converter's existing 150-DPI and 2/15 defaults remain unchanged.

Latin/punctuation glyphs are generated once. Existing UI fallback faces retain
international-script coverage without duplicating those tables. Seven immutable
glyph tables stay in flash on Pro/Classic (six on X3). Five startup font-family
registrations on Pro/Classic (four on X3) add the corresponding renderer-map nodes (one shared lifetime, rather than per-screen ownership).
The title family reuses the existing UI fallback for other scripts. Its single
map node is allocated once at renderer startup because registrations must live
for the renderer's lifetime; no per-screen allocation is needed.
No font cache, additional framebuffer or task is introduced.
Text scratch is bounded to 128 bytes. The dormant linker anchor retains all
components in physical size measurements before screen migration. The existing
131,072-byte minimum application-slot reserve remains unchanged.

Run `python3 test/simulator/presentation_kit.py PROFILE` after building each of
`x4-pro-simulator`, `x4-classic-simulator`, and `simulator-X3`. It captures the
header/footer/icon, separator/value/chevron rows, stacked actions, horizontal
actions, type hierarchy and sections. The geometry log records actual measured
ink **before** clipping; tests reject text outside its container or screen and
intersecting text runs within a frame. Hardware heap/stack acceptance cannot be
inferred from native simulation.

When hardware verification is later authorized: on X4 Pro, Classic and X3 open
Your server via the service picker, move focus through rows/actions and use
Back. Expect the same rounded/square profile treatment and unchanged navigation.
No EPUB cache reset is needed. This slice uses simulator/build validation only.

The component scenario also measures the pinned queue-full, update-space,
update-board and search-unsupported headings with the production font and
`paragraphHeight`: all must fit one line in native content, and must wrap in a
half-width negative control. The Series no-eligible dialog uses its own sans
`UI_12_FONT_ID`, not this title role; its parity difference needs a separate fix.

Hardware follow-up (not performed): on Pro and Classic open the full saved-change
queue and Settings → Updates space/board errors. Expect each long heading to
remain on one line and controls to remain reachable; verify X3 headings and
navigation are unchanged. No EPUB cache reset is needed.
