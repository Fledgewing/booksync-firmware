# 0.12 Library and Series parity (F36a / F36c)

PR #117 is stacked on unmerged typography PR #130, commit
`30303c1cbe03bb4ede38e9ceba923142ebbcd366`. Approved mockups are Orbify
`c8c514c5feb7a77d5e68748cb1677024d670465d`,
`docs/design/booksync-firmware/f36a-library.html` and `f36c-series.html`.
The current review follows `~/booksync-review/acceptance.md`; older blanket
match claims and strict typography/rule/viewport differences are superseded.

## Source corrections

- Keep the three compact Series groups, including the incomplete/count-unknown
  state. The X3 incomplete notice retains the complete word “downloading”.
  #130 supplies the shared two-line no-eligible heading metrics.
- Rasterize the approved SVG icons in `assets/booksync-icons/` through
  `scripts/generate_booksync_icons.py`. The same generator captures the three
  reading-order glyphs at the specimen's 13px size, including the larger
  half-disc symbol. Icon storage follows the renderer's reversed-column format.
- Use the approved “Couldn’t load this widget” translation.
- Preserve initial Cancel focus on Count. The specimen suppresses that action's
  normal focus decoration and outlines the numeric field instead. Confirm
  cancels until the number is edited; editing selects Review. Keep the explicit
  two-line button-device hint. Touch actions retain their own targets.
- Saved/unknown Series focus the downloads action while retaining the selected
  member's context outline. Modal input focus no longer changes the outline
  of the page behind it. X3 modal action labels are centered.
- Use lightest native gray level 2 for dimmed ink and visible light cover fills.
  The unsupported-panel backdrop fallback removes ink with a fine 1/16 pattern.
  Download modals retain their 5px #999 offset shadow, using the existing
  ordered cover dither; the shadow mask is excluded from backdrop dimming. Catalog download actions/options use the specimen's 22px radius;
  X3 actions retain square corners. Canceled queue rows are plain and the
  ten-book preview has no extra scroll indicator.
- Generate the synthetic Catalog artwork from the approved CSS patterns in
  `test/simulator/fixtures/catalog/covers.html`. Generate Series jacket fixtures
  from the existing approved SVG sources, using two-bit gray instead of dots.
  Dimmed light cover fills quantize to white so the gray digit/art mask remains
  distinguishable. The Series fixture now captures the presented SDL panel,
  rather than the restored BW working buffer.

Gray rendering reuses the existing framebuffer through the base/LSB/MSB
contract, then repaints the BW scene. Three S3 member-cover caches grow by
1,296 bytes inside the existing foreground activity allocation, preserving
four-level artwork without a second framebuffer or paint-time allocations.
The C3 excludes those caches. BookSync screens use only BookSync interfaces;
there are no plugin-specific calls or SDK pin changes.

## Remaining fixture inconsistency

The existing five-book pager derives both the header book count and the page
count from `QueryResult::matchedBooks`. The approved specimens disagree with
that relationship. Following the explicit requested footer totals, the fixture
uses 140 books for `scope`/`list-back` (28 pages) and 4,030 for `list-page`
(806 pages). This leaves visible header differences against the specimen's
84 and 10,020 books. The pager is unchanged. The coordinator accepted this as a mockup inconsistency on 2026-12-01.
Keep the requested footer totals and unchanged pager; this accepted discrepancy
is recorded in each affected gallery verdict and is not a remaining defect.

## December 1 cross-check

Rebased only #117 onto the new #130 head, retaining its font subset and shared
stroke/focus geometry. Changelog conflicts retained both entries; shared code
merged without conflicts. No other PR branch was changed.

The cited independent `font-strokes/pr117/images/lists-after-pro.png` already
contains the complete header “‹ Back” and separately aligned Short reads / 84
books labels, despite its review calling both absent. Production draws them in
`CatalogScreen.cpp::catalogHeader` and the Sources branch of `list()`. Fresh
captures are reviewed again rather than inheriting that verdict. The focused
`catalog_geometry.py` guard now checks actual ink for Back on lists/scope/list-back
and at least 12 pixels between each saved-list title/count pair. Negative tests
reject a chevron without Back and labels that run together.

Acceptance includes the 12-01 additions: annotations outside the frame are not
screen content and cross-PR rows are judged on the stacked screen owner. Every
#117 row uses the full #117 + #130 build.

## Evidence and verification

The regenerated gallery is `~/booksync-review/captures/all/pr117/index.html`.
`manifest.json` and `reviews.json` bind each visual verdict to its exact images;
`acceptance-sheets/` contains the inspected device pairs. All 62 rows and every
mapped device are reviewed, with font shapes, proportional X3 reflow, thin black
rules and offsets up to four pixels exempted as acceptance.md specifies.
Counts come from that image review, not runner success.

The gallery tool is PR #129 at
`ab56eca3f75e9fea8970969e069369e2350bcf36`, in its own worktree. Its bundled
PR117 mapping aliases `series-groups` and `list-incomplete` to the newer two-card
scene. The corrected external `rows.json` maps them to their retained F36a
captures. Tool implementation is unchanged; the mapping bug is reported here.

Run the complete Library/Series host suite (no case filters):

```sh
python3 test/host/run_library_series.py --build-dir build/host
```

The command configures and builds all 14 area executables, runs every case in
Catalog, Catalog jobs/surface, device index, queries, Series UI/flow/plan/queue,
downloads, covers and live adapter/HTTP, then runs all four stack contracts,
the complete subset/I18n/shared-table/compact-glyph Python suites and the
geometry guard's complete self-test. It also runs all three mandatory guards:
`python3 tools/test/test-ui-boundary.py`,
`python3 tools/test/test-server-boundary.py`, and
`python3 tools/test/test-library-contract.py`. The UI entry point retains all
22 rejection cases and its nested isolated Library check; the standalone
Library check still runs separately. The summary and per-executable XML are
under `<build-dir>/library-series-results/`. Python needs FontTools and Pillow; simulator capture checks also use Pillow. CMake dependencies and OpenSSL must
be available as described by the normal host harness. Existing offline CMake
source locations can be passed with repeated `--configure-arg=-DNAME=path`.
No GTest filter or sharding environment is inherited by the runner.

Then run the Catalog/Series/Presentation Kit capture checks on X3/Pro/Classic,
regenerate the gallery using the pinned tool and compare every owner image
with the previous head. Build firmware `default`, `x4-pro`, `x4-classic` and run
the unchanged size-report checks. Each profile must retain at least 131,072
bytes in the 6,553,600-byte app slot. No devices are used.
Final build sizes and honest remaining-row counts are recorded in the PR body
and gallery validation receipts.

Maintainer hardware follow-up (not performed): on X3/Classic, open Library,
error/incomplete states, grouped Series, Count, download dialogs and canceled
queues; verify icons, complete copy, initial focus, centered actions, light
backdrops and plain canceled rows. Repeat by touch on Pro, including the
keypad and ten-book preview. No cache reset is needed. No flashing or release
is part of this review.

## Weight follow-up (12-01)

Stacked on #130 `e77f6b391ef2704ff6dd65a63570fd94505c23a0`. The shared
weight helper wins the rebase conflict: row Label selects Bold, while body,
value, caption and serif roles remain Regular. The older local helper that
classified Label as Regular is removed. Screen-specific title/action calls
keep their explicit bold selection and metadata stays regular. Font weight
is now checked on every pair; only face/glyph shape is exempt. Final evidence
is in `weights-sheets/` and the hash-bound gallery reviews.

The weight audit found three real differing rows before the source fix:
`series-count` and `series-count-invalid` used a bold numbers-only face for
CSS Regular 400 entry values; `series-group-context` used Regular 400 for
CSS Medium 500 cover captions (12px Pro/Classic, 15px X3 text rows). Chromium
CDP resolves the latter to HelveticaNeue-Medium. Both now have their own
correct source weights. Number entry is centered by actual ink bounds; totals
keep the existing bold face. No shared #130 role is overridden.

The new digit face is numeric-only. The caption faces reuse the copy-derived
subset. All data and font/family descriptors are static; one bounded renderer
map entry is added at startup, with no per-paint allocation or new framebuffer.
The C3 links only its compact 15px face; S3 links only the 12px caption face.
Source-weight/coverage tests and all three physical reserve checks cover this
addition. Reader font assets and settings are unchanged.

## Per-screen action alignment and error copy

The pinned Series mockups show centered actions in all 29 X3 rows named by
the second combined-integration audit. `ActionAlignment::DeviceDefault` uses
`!frame.textDevice`, preserving other screens’ left-aligned X3 actions and
centered Pro/Classic actions. The Series action adapter explicitly requests
`ActionAlignment::Centered`; prefix construction is unchanged, so a focused
› stays part of the centered label. Both actionPills and drawActions expose
the parameter. No compatibility switch, guard exemption or frame inference.

Library uses `STR_LIBRARY_LOAD_ERROR` (“Couldn’t load this widget”). Home’s
`STR_HOME_WIDGET_ERROR` is restored to “Could not load this widget”. Generated
lookups are regenerated from English YAML. Renderer probes check both action
alignments with the focused prefix, and the I18n test checks independent keys
through the compiled generated lookup. Final gallery images are regenerated
and reviewed under acceptance.md; final counts/build receipts stay with the
gallery and PR body. No device access is part of this verification.


### Series layout corrections from independent review

The five Series page states now place Download card heading ink alongside the icon instead of 12px above it. Saved/unknown helpers use the shared regular body face rather than the small caption face; ready/offline/incomplete retain their approved small caption. Count icons use the heading's 30px inset. Review destination values share the other file-value rows' right inset and spacing, measured using the rendered text width, and retain the same bottom divider.

Focused Series capture checks examine actual rendered heading/helper ink, Count icon position and Destination right alignment on every profile, in addition to the unchanged strict geometry/focus/state checks. Verify manually on X3, Pro and Classic by opening those five Series states, Count (valid/invalid) and Review: card headings align with the icon, saved-state helper copy is body sized, Count icons align with the title, and Destination aligns with the file values. No cache reset is needed. No devices were accessed for this fix.


### Native small-text stack (12-01)

Stacked on #130 `b09a6e2f8f94dcfca86260a100d81e126968fbf0`. Preserve its native hinted small faces, Clock/WidgetCount roles, native resolver and probe contracts. Series retains Regular 400 count entry, Medium 500 cover captions and explicit centered actions. Both cached-cover and numbered-placeholder gray replay paths remain active.

Strict inspection found a pre-existing lowercase “size unknown” caption in preview, offline preview, ten-book preview and review. The Series-specific translation now uses the specimens’ “Size unknown”; generated translations come from the ordinary generator. The focused Series capture check rejects the old capitalization. Verify those four states on Pro, Classic and X3 for the complete caption and retained focus; no cache reset is needed.


### Lossless metric packing follow-up

Rebased onto #130 `b735ff767de190522463a8bc78a19ca955803a45`, preserving
its nine-byte glyph-metric storage and decoder. The full host command above
replaces the earlier focused-only verification instruction. It never filters,
deletes or skips a test case. Capture equality and final reserve receipts are
recorded with the gallery rather than inferred from unchanged UI source.


### Public geometry and boundary follow-up

Rebased onto #130 `30303c1cbe03bb4ede38e9ceba923142ebbcd366`; shared
geometry remains in public `booksync/interface/Style.h` with native compatibility
wrappers. #117 explicitly classifies its eight additional font, icon and cover
raster inputs and refreshes its two changed retained include lists. The private
`ditherBlack` / `seriesCanvas` helper names avoid collisions with isolated UI
paint-value names; no UI widget implementation changes. The cover capacity
assertion uses equivalent division of positive compile-time constants so it
remains a concrete public-value check rather than looking like an opaque pointer.

The Library contract's native offline-boot compilation reuses the existing index
host seams for board capability configuration, native cache paths and EPUB file
classification, plus real bitmap helpers. Covers stay enabled. The isolated
UI/public-header compile/link flags and all rejection fixtures remain unchanged;
no boundary checker or exemption is changed. The full command above includes
all three guards in addition to every area host case. Final per-guard results,
pixel-identity proof and device reserve receipts are recorded with the gallery.


### Audit3: measured element acceptance

The independent combo5 audit3 found 56 differing profile captures in 24 rows.
All 56 reproduce pixel-identically on this PR's prior owner head. Its findings
are stored as mockup-derived expected boxes in
`test/simulator/fixtures/catalog-series-audit3.json`; `parity_elements.py`
measures native capture pixels, rather than trusting layout traces or role names.
Both capture runners enforce their own subset after every state is rendered.
The full host command includes seven checks, including negative controls for missing/oversized
shadows, a five-pixel offset, insufficient weight density missing outlines and an extra clipped-row divider, plus a production C++ rounded-mask check.

My previous audit relied on role selection and visual whole-screen inspection,
without recording each element's coordinates, lightness and calibrated density.
That missed 5–10px offsets and the grouped heading's 0.78847 ratio; later byte
identity checks propagated those incorrect match verdicts. I also carried the
earlier shadow-removal instruction forward as a match instead of recording an
instruction-driven deviation and rechecking the current specimen. The new audit
uses actual ink boxes, complete-word density, five-pixel shadow extent/lightness,
and a non-text element ledger, then opens native-resolution before/mockup/after
crops for every changed profile pair. Every capture outside the enumerated
changed set must remain byte-identical; old captures must fail all 56 new checks.

Series page and the two named notice action labels use an explicit -6px offset
on Pro/Classic; shared/default actions and X3 retain their prior label placement.
Queue captions move up 6px only on Pro/Classic. The clipped final long-preview row
retains full-row vertical alignment instead of centering in its remaining slice.
The grouped Library heading retains its bold face and gains a local one-pixel
horizontal stroke to meet the measured density floor. No font coverage, fixture
value, navigation control, guard, prior assertion or reserve floor is relaxed.


The non-text ledger also found the shared F36c dialog's 3px / #0003 bottom
shadow missing in 20 Series variants, beyond the independent list. Those
shadows and the specified 13px Pro/Classic dialog corners are restored at the
shared Series sheet source; Count layers retain their explicit shadow-free,
square form. Rounded foreground and shadow masks use one common predicate so
the existing gray planes dim only the backdrop, including the clipped corners.
The predicate's production C++ rectangle default, reflection symmetry and edge
bounds are tested without a renderer dependency. No framebuffer or heap buffer
is added. The existing ordered cover dither renders gray on 1-bit panels.

The expanded measurement ledger has 116 element checks in 94 changed profile
pairs, including all 56 independent findings. Every other owner capture must
remain byte-identical to head 979d90e84. Native crops and full-frame comparison
sheets cover all changed pairs; default kit component captures must also remain
identical. The measured CSS fixtures are independently extracted from the pinned
Orbify source, and every non-text change is included in the ledger rather than
being hidden by a blanket match verdict.


Three-pixel strips can alias a single phase of the 4x4 cover dither. Shadow
sampling rotates that existing matrix's vertical phase across four-pixel groups,
so every horizontal scanline samples its full gray distribution. Pixel tests
retain the same tone bound; the renderer is fixed rather than accepting a
nearly white shadow. The native X3 viewport's safe reflow remains exempt as in
acceptance.md; its actual panel coordinate deltas are recorded, while shadow
presence, extent/lightness and all existing strict-frame checks still apply.


Rounded-panel auditing recovers the true outer x edges from long vertical
strokes; the first horizontal black span is shorter by the corner radius and
must not be mistaken for the panel bounds. A regression test covers that case.
This correction strengthens the non-text change-region ledger without changing
any rendering tolerance or native UI pixel.

### Audit round 4: inactive Library focus and Series counter spacing

The 24 `pr == 117` / `verdict == differs` entries from the independent combo6
round-four audit all reproduce on owner head `7a3e27155`. Their native frames
are pixel-identical to the combined captures; no other PR causes these defects.
Seven Download states retain the list's focus on X3/Classic, and five Series
page states place the reading counter eight pixels too far right on Pro/Classic.

`CatalogScreen.cpp` now separates painting the inactive page from painting the
modal's controls. Each BW/gray replay resets the paint phase before drawing the
page, then enables modal focus when drawing the sheet. Input and return focus
remain in the controller. One boolean lives in the existing activity allocation;
there is no new allocation, framebuffer, or per-paint buffer.

`SeriesScreen.cpp` moves only the active page's third counter and its label eight
logical pixels left on Pro/Classic, from numeral ink x197 to x189. The audit’s
absolute x195/x187 coordinates are two pixels left of the actual ink; direct
50%-threshold measurement of the supplied mockup confirms x189. The first two
counters, X3 reflow and inactive sheet backdrops retain their prior pixels.

`test/simulator/audit4_checks.py` checks every affected production frame, including
faded gray background ink, X3 selection markers/indentation, retained modal focus,
and the counter's actual ink position. Both surface runners invoke it. Two new
host regression cases reject each old defect, including loss of foreground focus;
the documented full host command includes them. No existing check or guard is
relaxed. Capture evidence, all 24 individual verdicts, full-frame/crop triptychs,
byte-identity receipts and firmware measurements are under
`~/booksync-review/captures/a4fix-117/`.

Hardware follow-up, only if separately authorized: on X3/Classic open each
Download choice/offline/progress/unknown/failed/canceled/login dialog and check
that only the modal has focus; close it and confirm the list selection returns.
On Pro/Classic open ready/offline/incomplete/saved/unknown Series pages and check
that the complete “1 reading” counter aligns with the specimen. No cache reset
is needed. This audit uses no devices.
