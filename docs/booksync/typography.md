# Shared BookSync typography

Source: Orbify `c8c514c5feb7a77d5e68748cb1677024d670465d`,
`docs/design/booksync-firmware/mockups.html`, `f36a-library.html`,
`f36c-series.html`, and the Home widget specimens. Source assets and capture
provenance remain in the parity gallery, not the firmware image.

| Shared role | Mockup | Firmware |
| --- | --- | --- |
| Pro/Classic title | Iowan Old Style, 28px bold, 32.48px line, 0 tracking | Bitter 28px bold; 33px line |
| X3 title | Avenir Next 25px bold, 30px line | retained Inter 25px bold; 30px line |
| Body | Avenir Next 18px regular, 26.1px line | BookSync Inter 18px regular, 0.98 horizontal scale; 26px line |
| Row title | Avenir Next 17px bold (`.row b`) | Inter 17px bold; 22px line |
| Value | Avenir Next 14px regular | Inter 14px regular; 18px line |
| Button | Avenir Next 16px bold, 20.8px line | Inter 16px bold; 21px line |
| Back | Avenir Next 14px bold | Inter 14px bold; 18px line |
| Brand | Avenir Next 18px bold | BookSync Inter 18px bold, 0.98 horizontal scale; 23px line |
| Footer | Avenir Next 12px regular, 15.6px line | Inter 12px regular; 16px line |
| Section | Avenir Next 12px bold, 1.08px tracking | Inter 12px bold, 1.078125px tracking; 16px line |
| Library/Series sans | Arial / Helvetica Neue, various CSS pixel sizes | Liberation Sans regular/bold, scaled from 12/18/23px; C3 reuses Inter for body/captions |
| Widget book title | Avenir Next 21px bold, 24.15px line | Inter 21px bold; 24px line (S3 only) |
| Widget progress value | Avenir Next 18px bold, 22.5px line | shared Inter body 18px bold; native line/ink fitting |
| Widget action | Avenir Next 12px weight 600, 18px line | retained Inter 12px semibold 600; 18px line |
| Widget eyebrow | Avenir Next 11px weight 600, 13.75px line, 0.55px tracking | Inter 11px semibold 600; 14px line, 0.546875px tracking (S3 only) |
| Widget label | Avenir Next 15px bold, 18.75px line | Inter 15px bold; 19px line (C3: retained 16px) |
| Word term | Iowan regular 24px, 26.4px line | BookSync Bitter weight 400 regular 24px, 0.94 horizontal scale; 26px line (S3 only) |
| Library/Series action | Helvetica Neue/Arial 15px bold | Liberation Sans 15px bold |
| Series notice | Helvetica Neue 23px weight 800, 27.6px line, -0.4px tracking | Liberation Sans Bold 23px, 28px line, -0.40625px tracking |

Unlisted tracking is zero, matching CSS normal tracking. Fractional line heights
round to panel pixels. The kit opts into CSS tracking at 1/64px, including
spaces: 69/64px for the section's 1.08px, and -26/64px for the notice's -0.4px.
Existing reader callers retain half-pixel letter-pair tracking. The notice uses
the mockup's 380px text width, 18px inset and 32px icon/gap reservation.
The X3 text title retains its registered 25px UI face. Older C3 X4 serif
screens also use the dedicated 28px role; they no longer borrow the 29.17px
reader face.

## Face choice and redistribution

The installed Apple Avenir Next / Iowan copies are not licensed for shipping in
this firmware. Both have OS/2 `fsType=4` (preview/print embedding); this does not
grant firmware redistribution. Apple's macOS licence permits font display and
printing under its terms, and Monotype treats embedded product use as a separate
licence. A private local size audit found 108,613 bytes of standalone sections for
the eight Avenir roles and 22,581 for Iowan 28px, before linker table sharing.
This is not a linked replacement/reserve proof; licensing already disqualifies
shipping those installed copies. No proprietary font data is added. See
[Apple macOS licence](https://www.apple.com/legal/sla/docs/macOSSequoia.pdf),
[Monotype embedded licensing](https://support.monotype.com/en/articles/7872341-licensing),
and [Iowan licensing](https://www.myfonts.com/collections/iowan-old-style-font-paratype?tab=licensing).

Bitter/Inter retain their existing OFL sources. Liberation Sans 2.1.5 is OFL 1.1,
from the official liberation-fonts release; original TTFs and licence accompany
it under `lib/EpdFont/builtinFonts/source/LiberationSans/`. Generated bitmap
assets use BookSync names, not the OFL reserved family names.

At the CSS sizes, source advance measurements (font units, before native pixel
rounding) give these representative gaps:

| Sample | Mockup face | Chosen face | Gap |
| --- | ---: | ---: | ---: |
| Existing changes are kept. New changes cannot be queued for sending., 18px | Avenir Next 588.92px | BookSync Inter 588.61px | -0.05% |
| Keep current version, 16px bold | Avenir Next 162.05px | Inter 162.44px | +0.24% |
| BookSync 0.12, 12px | Avenir Next 81.01px | Inter 82.39px | +1.70% |
| No room for more saved changes, 28px bold | Iowan 441.29px | Bitter 434.53px | -1.53% |

Uncalibrated Inter body advance is 600.62px (+1.99%). The BookSync body
converter scales raster outlines, advances and kerning together by 0.98 at
generation time. CSS height, weight and zero tracking remain unchanged; no
runtime scaling state or buffer is added. The rollback body now retains its
approved two lines. The Word term likewise uses a separate 24px regular serif at threshold 8, rather
than reducing the retained 29.17px reader face. Its 0.94 horizontal factor gives
101.38px for “luminous” versus Iowan’s 101.33px (+0.05%); uncalibrated Bitter
is 107.86px. Retained reader/UI faces stay intact.

Native Bitter advance is 430px after per-glyph pixel rounding, inside the
444px design content width. Inter was closer than the available Noto Sans and
Lexend for the body sample. Liberation Sans is the available metric-compatible
Arial alternative. These are measured substitutions, not exact face parity.

## Source fixes

The old UI10 bold `i` has no empty row between dot and stem: the converter's
2/15 coverage threshold joins low-coverage pixels. It is not a missing Unicode
subset or clipped ascender. BookSync faces use 8/15 and their actual pixel size;
reader font assets and converter defaults remain intact. Scaled bitmap sampling
uses area coverage so reductions retain thin strokes; it resolves fallback glyph
and owning face together. The renderer change is shared with #125.

The design canvas starts at logical panel zero. Bezel-safe bounds constrain
controls; they must not inset the entire canvas a second time. Library/Series frames select their own caption and action faces, including the
Classic focused-action chevron, while account buttons retain their 16px role.
`Flow` owns the
caption/title/body/rows/actions margins. Consumer migrations for controllers
absent from main are supplied beside this document. Dialogs use their own sans
role, header/footer extent, title width and action spacing. Missing covers use a
1/16 black ordered pattern (mean 239/255) in the existing 1-bit framebuffer,
matching the mockup's light grey without another framebuffer or allocation.

New faces use static font/family objects and immutable flash arrays. The existing
font registry adds a bounded entry per role at startup; sharing that registry
avoids per-screen face loading or paint-time allocations.

## Reserve and verification

C3 uses Latin-1 and U+2000–203F punctuation subsets for the body/caption/button/value
faces. Extended Latin and other scripts continue through their existing UI
fallbacks, verified by rendering Ł and the fraction slash. This avoids repeating extended glyphs in
every role and admits #128’s tighter temporary composition without changing
English glyphs or adding RAM. Pro/Classic retain the fuller role sets.

C3 uses compact ASCII serif-title and dialog sets, plus ASCII/chevrons for
its 15px Library/Series action face. The compact C3 serif falls back to its
retained Bitter reader face for other characters, preserving the previous
glyph coverage; an actual-pixel comparison checks U+0149. Other roles retain
their registered UI fallbacks. S3 retains the fuller Latin-1/punctuation dialog.
The C3 row/back roles also ship compact Latin-1/punctuation faces, so the
17px labels and 14px Back metrics match the shared roles on every profile.
Their two bounded startup registrations add immutable family objects and map
entries; there is no paint-time allocation. The additional Library/Series body and caption faces remain S3-only; C3
uses its existing Inter roles for them. Standalone section
sums are not final linked-image costs; the final firmware and temporary #128
composition reserve gates decide.

Run `test/simulator/presentation_kit.py` on the three matching built profiles.
It measures four known long headings, a two-line notice, and renders lowercase
`i` at 18/20px, requiring separate dot/stem pixel bands. The component geometry
check verifies bounded ink and controls. Rebuild the selected parity rows using
#129's pinned tool, then inspect the actual paired images.

Maintainer hardware follow-up: on an X4 Pro open Library → Series groups and
Series → Download next at the final position; verify dotted `i`, grey missing
covers and the two-line notice. Open the saved-change queue-full and update
space/board warnings and check actions beneath the body. Repeat via buttons on
X3 for fallback readability. No reader cache reset is required. This work uses
native captures and firmware builds only; it does not access a device.

Footer and missing-cover follow-up: footer width must use the selected caption
role, including the S3 Library face. The render regression requires the complete
`‹ 1 / 6 ›` label on Pro, Classic and X3, rather than accepting an ellipsis.
Missing numbered covers use the existing four-level overlay contract where
supported, at native light gray (level 2, displayed as 200/255 by the simulator;
the mockup's #eee is between native levels). Monochrome fallback uses staggered single-pixel 1/16 coverage with a
white number halo. Bounded eight-tile metadata lives in the foreground activity;
repainting its cheap BW scene restores the sole framebuffer after overlays.
No font assets, device access, or reader-cache reset are involved in this follow-up.

## Copy-derived subsets and immutable bitmap sharing

`scripts/booksync_font_subset.py` derives the Unicode inventory from every
supported UI copy table, the frozen language names, printable ASCII for dynamic
titles/values, and approved mockup symbols. Generation intersects that inventory
with each role's existing native coverage. Other scripts continue through the
unchanged retained UI/reader fallback fonts. The copy guard runs during physical
font-table generation; new copy cannot silently introduce a missing inventory
glyph. `test_booksync_font_subset.py` also verifies every requested native glyph
against the source face and the generated intervals, with a failing-copy control.

The renderable glyph bitmaps, sizes, advances, baselines, threshold and kerning
remain unchanged. All registered sizes/weights have consumers; none is removed
by aliasing it to a visually different role. Unused glyphs and control records
are removed instead. `share_builtin_tables.py` also interns exact 1-bit glyph
byte strings, including identical substrings, across BookSync roles. It rewrites
only their dataOffset values in build outputs. Separate C3/S3 pools let linker
GC discard S3-only bytes on X3. Every pooled glyph is checked byte-for-byte with
its original metrics, and canonical generated assets are not edited by pooling.

This keeps the renderer's native 1-bit path: immutable flash pointers, no new
codec, no decompression buffers, no paint-time allocation and no additional RAM.
The renderer's compressed format is 2-bit with runtime group/scanline scratch;
it is not a compressed 1-bit path. Retained fonts, font IDs, the SDK and reader
resources are unchanged. Regenerate using the three existing `--booksync-*`
converter entry points, then run the two touched Python font targets and the
Presentation Kit scenario on all three profiles.

`BookSyncStyle.h` records main Action, WidgetAction and Card outline geometry.
Main actions quantize the CSS 1.5px border to 2px. Classic actions have a 3px
black ring after a 2px white gap, with the outer capsule radius expanded by 5px.
X3 keeps square 2px rings after a 3px gap. Widget actions/cards retain their
distinct CSS stroke, gap and radii. Host tests check submitted draw geometry;
the Presentation Kit checks the actual border/ring/gap pixels.

F36c Series actions keep their own 1.2px border (1-bit width 1), 24px
radius and 2px focus after a 2px gap. Their style remains separate from the
main Classic action shadow; the regression covers both CSS contracts.


## Weight audit, 2026-12-01

Weight is a parity requirement; the face/glyph-shape exemption does not waive it.
Computed styles from the pinned Orbify main mockup and widget specimens confirm:

| Role | Pro CSS → native | Classic CSS → native | X3 CSS → native |
|---|---|---|---|
| Eyebrow / cap | 700 → 700 | 700 → 700 | 700 → 700 |
| Screen title | 700 → 700 | 700 → 700 | 700 → 700 |
| Subtitle | 400 → 400 | 400 → 400 | 400 → 400 |
| Body | 400 → 400 | 400 → 400 | 400 → 400 |
| Row title | 700 → 700 | 700 → 700 | 700 → 700 |
| Row meta / trailing value | 400 → 400 | 400 → 400 | 400 → 400 |
| Button label | 700 → 700 | 700 → 700 | 700 → 700 |
| Footer | 400 → 400 | 400 → 400 | 400 → 400 |
| Card title / book title | 700 → 700 | 700 → 700 | retained bold; rich widget excluded |
| Large numeric value | 700 → 700 | 700 → 700 | 700 → 700 |
| Widget eyebrow / action / All header link | 600 → 600 | 600 → 600 | rich widget excluded |
| Word serif term | 400 → 400 | 400 → 400 | rich widget excluded |

`Type::Label` was incorrectly mapped to REGULAR and its Row family contained
only Inter Regular. Replace that unused regular-only row asset with Bold 17px
on both C3 and S3, and use BOLD consistently for row measurement and painting.
This is independent of subsetting: the bold UI action glyphs were never dropped.

The main action helper already selected BOLD on a family backed by Inter Bold
700 at the reported head, including Pro/Classic. The new regression verifies
both actual row and button B glyph ink (85 and 73 pixels respectively), role
selection and registration on each profile, alongside the source TTF weight
check. It does not infer font weight from a header filename. Ordinary filter
chips remain regular, as their CSS requires; they are not primary actions.

The audit also replaces the former 700 approximation for widget 600 roles with
real OFL Semibold instances, and the mislabeled Bitter Medium 500 Word source
with a separate UI Regular 400 instance. All (…) widget header links also use
the existing shared 12px semibold role instead of a generic bold scaled face.
Reader sources stay unchanged. See
`lib/EpdFont/builtinFonts/source/BookSync-weight-instances.md` for reproducible
instance parameters and checksums. No render-time buffers or allocations are added. The distinct 12px semibold action face adds one bounded renderer-registry entry at startup, using the existing map, plus static font/family descriptors; no per-screen or per-paint ownership is introduced.

The browser's platform-font receipts also resolve the actual specimen faces:
main rows/actions use AvenirNext-Bold, body uses AvenirNext-Regular, widget
600 roles use AvenirNext-DemiBold, and titles use IowanOldStyle-Bold (X3 sans).
Series CSS requests 800, but Chromium actually selects HelveticaNeue-Bold for
both .series-title and .dialog strong. The native Liberation Sans Bold 700
therefore matches the specimen's resolved bold weight; it is not an exemption
for rendering regular text. The pinned CSS and CDP font receipts accompany
this audit's capture artifacts.

### Tiny-panel legibility

Small Inter roles are rendered at their native CSS pixel sizes with FreeType's
monochrome auto-hinter, then stored in the existing packed 1-bit format. This
preserves the t crossbar, digit counters and one-pixel stems; it does not rescale
an 18px/12px bitmap. The converter unpacks FreeType's byte-padded MONO rows by
pitch before packing the renderer's continuous bits. This option is opt-in;
reader font rasterization is unchanged. Caption 12px, value/back 14px and
Library caption 12px use it too. Native 8px chart labels, 9/10/11/13px regular/bold faces and the
34px semibold clock are S3-only; X3 clamps legacy micro requests to its native
12px caption, preserving its reserve. All faces use the copy-derived subset;
probe delta is explicitly included and clock contains only 0123456789:.

Lists uses a native 10px semibold count caption; Library storage is native 9px,
so the complete free-space caption fits beside its track.

There are seven new fixed S3 font-registry entries and immutable flash bitmaps,
with no per-paint allocation or additional framebuffer. X3 has no new entries.
The actual-render presentation scenario compares t/r, 6/delta, 8/B, rn/m,
cl/d and 1/l, checks x-height and t stem/crossbar, and exports review probes.
The Year text fixture on X3 is a typography test, not an enabled rich widget.

For eventual hardware verification (not performed by this task): open Home's
Year in reading and overview clock on Pro/Classic, check 186 h known, unknown
dates and known total at normal viewing distance; on X3 inspect Library row
metadata and the full page footer. No cache reset is needed for built-in fonts.

Small families retain the existing regular/bold language fallbacks outside
their native Latin interval. A Cyrillic actual-ink regression checks all six
new text families. The semibold count keeps a bold-class fallback for both
style slots; clock remains digits/colon-only without a text fallback.

Inline approximation signs stay native in the micro/count faces too. The
regression distinguishes native symbol data from a larger language fallback.

## Complete #130 verification command

Run `python3 tools/ci/typography.py --jobs 6` with Python 3 plus fontTools,
PlatformIO, CMake/CTest and a C++ compiler installed. Initialize the pinned SDK
and microlink submodules first. `--pio-core PATH` selects an isolated PlatformIO
core; optional repeated `--cmake-arg=-DFETCHCONTENT_SOURCE_DIR_NAME=PATH` arguments
may reuse the exact pinned dependency sources. These options do not filter tests
or change guard/budget policy. Logs and a command-by-command failure ledger are
written under `reports/typography-complete` (or `--out PATH`).

This is the complete typography gate: UI and server boundaries, the isolated
Library/UI compile/link and two-boot contract, all 22 unchanged boundary rejection
cases, every CMake/CTest host test without a filter, the retained Python host/CI
checks, all font subset/sharing/decoder tests, three native builds and their real
framebuffer legibility/geometry probes, and all three firmware builds with the
unchanged reserve/partition/map checks. Independent checks continue after a
failure; dependent checks are explicitly blocked if configure/build failed. Any
failure or blocked check makes the command fail. It never accesses devices.

Capture equality remains a separate evidence step: rebuild the mapped #130 and
frozen combined-stack galleries with the unmodified parity tool and compare
PNG bytes/hashes. Record any frozen simulator inputs, including the Storage
capacity replay described in the storage evidence. No tolerance or image edits.

The focus constants now live in public `booksync/interface/Style.h`; the native
`components/BookSyncStyle.h` is a compatibility include. Values and namespace are
unchanged. Equivalent ternary conditions avoid ampersands rejected by the public
value guard; the guard and rejection fixtures remain untouched. The production
inventory records every new face/source/license/subset/renderer input and exact
retained include edges. Maintainers can inspect the same focus and footer views
on Pro/Classic/X3; no reader cache reset is needed. No hardware was used here.

Earlier typography reports said the focused guards passed: those runs exercised
the font subset/source-weight and sharing/decoder tests, Presentation Kit, and
firmware reserve checks. They did **not** run the UI boundary or isolated Library
contract. Calling that general guard coverage was incorrect; it missed the
unclassified inputs and private Continue include. Use the complete command above
for #130 acceptance.

## F42 sleep text

The sleep gallery uses SF system text at 20px regular (19px for its saved-cover
hint, 24px bold for the notice title). The kit reuses its existing body family,
scaling the glyphs to those sizes; no additional faces or font buffers are added.
Regular 19/20px text uses cumulative fixed-point advances with a 0.965 advance
calibration for SF's narrower metrics. Glyph shape and weight remain the existing
Inter roles. Per-glyph integer rounding made the approved 339px first line exceed
its 340px column and moved “reading” to the next line. The native scene runner
now checks both approved lines, rather than accepting a two-line paragraph with
a different break. Small hinted roles and all existing callers are unchanged.

Action-weight regression: the presentation kit measures both filled and outlined
`Try` labels in screen/surface roles on every profile, and compact `Filter` pills.
It uses tight foreground ink bounds and the same 0.8 floor against immutable
mockup word densities; a bold registry entry alone cannot satisfy this check.
All action polarities receive the same bounded reinforcement; compact pills opt
in explicitly so ordinary values and captions retain their weight.
