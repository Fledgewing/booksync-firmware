# 0.12 Library and Series parity (F36a / F36c)

Base: `origin/main` = `06e66e2fd`. Approved source: Orbify
`origin/feature/0.12.1:docs/design/booksync-firmware/f36{a-library,c-series}.html`.
All 30 F36a and 32 F36c articles were read before building; the initial gap
table was committed as `59bbd7dd3` before any build or implementation.
**Current visual review: 61 presentation matches; 1 heading-metrics difference; 0 blocked.** A match means the
production renderer presents the normalized Library fixture with the approved
content, controls and layout within device-safe bounds. Live-provider captures additionally prove synced dashboard/author/Series/on-card
publication; capture approval remains with the maintainer.
See the cross-cutting live-data and approval blockers below.

## Existing work reviewed before implementation

Local `feat/*` / `checkpoint/*` branches and the latest 120 repository PRs were
inspected. No open Library/Series PR was returned. Reuse the merged renderers,
controllers and scenarios from [#60](https://github.com/Fledgewing/booksync-firmware/pull/60),
[#78](https://github.com/Fledgewing/booksync-firmware/pull/78),
[#58](https://github.com/Fledgewing/booksync-firmware/pull/58),
[#61](https://github.com/Fledgewing/booksync-firmware/pull/61),
[#67](https://github.com/Fledgewing/booksync-firmware/pull/67) and
[#74](https://github.com/Fledgewing/booksync-firmware/pull/74).
The similarly named local feature branches predate these merged fixes; do not
cherry-pick their older complete implementations over main.

The approved `library-missing`, `library-loading`, and `library-error` states
explicitly contain unknown counts. A missing catalog must not be relabeled as
an empty catalog or filled with invented counts/books. A complete zero-result
list uses the approved real empty state. The reported device photo alone does
not establish which Library publication was available.

## Gap table (current capture audit)

| Mockup id | Production drawing owner | Verdict | Device notes |
| --- | --- | --- | --- |
| `library` | `src/booksync/system/CatalogScreen.cpp:461` | matches (layout; live-provider after shot; capture approval pending) | X4 Pro: touch. X3: text-only covers, Prev/Next focus, Select and Back. |
| `library-browse` | `src/booksync/system/CatalogScreen.cpp:725` | matches (normalized fixture; capture approval pending) | X4 Pro: touch. X3: text-only covers, Prev/Next focus, Select and Back. |
| `library-offline` | `src/booksync/system/CatalogScreen.cpp:461` | matches (normalized fixture; capture approval pending) | X4 Pro: touch. X3: text-only covers, Prev/Next focus, Select and Back. |
| `library-missing` | `src/booksync/system/CatalogScreen.cpp:461` | matches (normalized fixture; capture approval pending) | X4 Pro: touch. X3: text-only covers, Prev/Next focus, Select and Back. |
| `library-loading` | `src/booksync/system/CatalogScreen.cpp:461` | matches (normalized fixture; capture approval pending) | X4 Pro: touch. X3: text-only covers, Prev/Next focus, Select and Back. |
| `library-error` | `src/booksync/system/CatalogScreen.cpp:461` | matches (normalized fixture; capture approval pending) | X4 Pro: touch. X3: text-only covers, Prev/Next focus, Select and Back. |
| `authors` | `src/booksync/system/CatalogScreen.cpp:725` | matches (layout; live-provider after shot; capture approval pending) | X4 Pro: touch. X3: text-only covers, Prev/Next focus, Select and Back. |
| `series-groups` | `src/booksync/system/CatalogScreen.cpp:836` | matches (restored compact grouping; all three profile pairs re-reviewed) | X4 Pro: touch. X3: text-only covers, Prev/Next focus, Select and Back. |
| `on-card` | `src/booksync/system/CatalogScreen.cpp:725` | matches (layout; live-provider after shot; capture approval pending) | X4 Pro: touch. X3: text-only covers, Prev/Next focus, Select and Back. |
| `lists` | `src/booksync/system/CatalogScreen.cpp:725` | matches (normalized fixture; capture approval pending) | X4 Pro: touch. X3: text-only covers, Prev/Next focus, Select and Back. |
| `scope` | `src/booksync/system/CatalogScreen.cpp:725` | matches (normalized fixture; capture approval pending) | X4 Pro: touch. X3: text-only covers, Prev/Next focus, Select and Back. Page count follows published total and actual five-row capacity; mockup sample arithmetic is illustrative. |
| `list-page` | `src/booksync/system/CatalogScreen.cpp:725` | matches (normalized fixture; capture approval pending) | X4 Pro: touch. X3: text-only covers, Prev/Next focus, Select and Back. Page count follows published total and actual five-row capacity; mockup sample arithmetic is illustrative. |
| `list-back` | `src/booksync/system/CatalogScreen.cpp:725` | matches (normalized fixture; capture approval pending) | X4 Pro: touch. X3: text-only covers, Prev/Next focus, Select and Back. Page count follows published total and actual five-row capacity; mockup sample arithmetic is illustrative. |
| `list-empty` | `src/booksync/system/CatalogScreen.cpp:725` | matches (normalized fixture; capture approval pending) | X4 Pro: touch. X3: text-only covers, Prev/Next focus, Select and Back. |
| `list-missing` | `src/booksync/system/CatalogScreen.cpp:725` | matches (normalized fixture; capture approval pending) | X4 Pro: touch. X3: text-only covers, Prev/Next focus, Select and Back. |
| `list-incomplete` | `src/booksync/system/CatalogScreen.cpp:836` | matches (restored compact grouping; all three profile pairs re-reviewed) | X4 Pro: touch. X3: text-only covers, Prev/Next focus, Select and Back. |
| `list-error` | `src/booksync/system/CatalogScreen.cpp:725` | matches (normalized fixture; capture approval pending) | X4 Pro: touch. X3: text-only covers, Prev/Next focus, Select and Back. |
| `lists-unsupported` | `src/booksync/system/CatalogScreen.cpp:725` | matches (normalized fixture; capture approval pending) | X4 Pro: touch. X3: text-only covers, Prev/Next focus, Select and Back. |
| `download-options` | `src/booksync/system/CatalogScreen.cpp:920` | matches (normalized fixture; capture approval pending) | X4 Pro: touch. X3: text-only covers, Prev/Next focus, Select and Back. |
| `download-offline` | `src/booksync/system/CatalogScreen.cpp:920` | matches (normalized fixture; capture approval pending) | X4 Pro: touch. X3: text-only covers, Prev/Next focus, Select and Back. |
| `download-preparing` | `src/booksync/system/CatalogScreen.cpp:725` | matches (normalized fixture; capture approval pending) | X4 Pro: touch. X3: text-only covers, Prev/Next focus, Select and Back. |
| `download-progress` | `src/booksync/system/CatalogScreen.cpp:920` | matches (normalized fixture; capture approval pending) | X4 Pro: touch. X3: text-only covers, Prev/Next focus, Select and Back. |
| `download-unknown` | `src/booksync/system/CatalogScreen.cpp:920` | matches (normalized fixture; capture approval pending) | X4 Pro: touch. X3: text-only covers, Prev/Next focus, Select and Back. |
| `download-failed` | `src/booksync/system/CatalogScreen.cpp:920` | matches (normalized fixture; capture approval pending) | X4 Pro: touch. X3: text-only covers, Prev/Next focus, Select and Back. |
| `download-canceled` | `src/booksync/system/CatalogScreen.cpp:920` | matches (normalized fixture; capture approval pending) | X4 Pro: touch. X3: text-only covers, Prev/Next focus, Select and Back. |
| `download-unsupported` | `src/booksync/system/CatalogScreen.cpp:725` | matches (normalized fixture; capture approval pending) | X4 Pro: touch. X3: text-only covers, Prev/Next focus, Select and Back. |
| `download-login` | `src/booksync/system/CatalogScreen.cpp:920` | matches (normalized fixture; capture approval pending) | X4 Pro: touch. X3: text-only covers, Prev/Next focus, Select and Back. |
| `download-space` | `src/booksync/system/CatalogScreen.cpp:725` | matches (normalized fixture; capture approval pending) | X4 Pro: touch. X3: text-only covers, Prev/Next focus, Select and Back. |
| `download-access` | `src/booksync/system/CatalogScreen.cpp:725` | matches (normalized fixture; capture approval pending) | X4 Pro: touch. X3: text-only covers, Prev/Next focus, Select and Back. |
| `list-saved` | `src/booksync/system/CatalogScreen.cpp:725` | matches (normalized fixture; capture approval pending) | X4 Pro: touch. X3: text-only covers, Prev/Next focus, Select and Back. |
| `series-group-context` | `src/booksync/system/CatalogScreen.cpp:589` | matches (layout; live-provider after shot; capture approval pending) | X4 Pro: touch. X3: text-only covers, Prev/Next focus, Select and Back. |
| `series-ready` | `src/booksync/system/SeriesScreen.cpp:440` | matches (normalized fixture; capture approval pending) | X4 Pro: touch. X3: text-only covers, Prev/Next focus, Select and Back. |
| `series-offline` | `src/booksync/system/SeriesScreen.cpp:440` | matches (normalized fixture; capture approval pending) | X4 Pro: touch. X3: text-only covers, Prev/Next focus, Select and Back. |
| `series-incomplete` | `src/booksync/system/SeriesScreen.cpp:440` | matches (normalized fixture; capture approval pending) | X4 Pro: touch. X3: text-only covers, Prev/Next focus, Select and Back. |
| `series-saved` | `src/booksync/system/SeriesScreen.cpp:440` | matches (normalized fixture; capture approval pending) | X4 Pro: touch. X3: text-only covers, Prev/Next focus, Select and Back. |
| `series-unknown` | `src/booksync/system/SeriesScreen.cpp:440` | matches (normalized fixture; capture approval pending) | X4 Pro: touch. X3: text-only covers, Prev/Next focus, Select and Back. |
| `series-loading` | `src/booksync/system/SeriesScreen.cpp:440` | matches (normalized fixture; capture approval pending) | X4 Pro: touch. X3: text-only covers, Prev/Next focus, Select and Back. |
| `series-not-saved` | `src/booksync/system/SeriesScreen.cpp:440` | matches (normalized fixture; capture approval pending) | X4 Pro: touch. X3: text-only covers, Prev/Next focus, Select and Back. |
| `series-empty` | `src/booksync/system/SeriesScreen.cpp:440` | matches (normalized fixture; capture approval pending) | X4 Pro: touch. X3: text-only covers, Prev/Next focus, Select and Back. |
| `series-error` | `src/booksync/system/SeriesScreen.cpp:440` | matches (normalized fixture; capture approval pending) | X4 Pro: touch. X3: text-only covers, Prev/Next focus, Select and Back. |
| `series-preview` | `src/booksync/system/SeriesScreen.cpp:711` | matches (normalized fixture; capture approval pending) | X4 Pro: touch. X3: text-only covers, Prev/Next focus, Select and Back. |
| `series-offline-preview` | `src/booksync/system/SeriesScreen.cpp:711` | matches (normalized fixture; capture approval pending) | X4 Pro: touch. X3: text-only covers, Prev/Next focus, Select and Back. |
| `series-gap` | `src/booksync/system/SeriesScreen.cpp:711` | matches (normalized fixture; capture approval pending) | X4 Pro: touch. X3: text-only covers, Prev/Next focus, Select and Back. |
| `series-preview-ten` | `src/booksync/system/SeriesScreen.cpp:711` | matches (normalized fixture; capture approval pending) | X4 Pro: touch. X3: text-only covers, Prev/Next focus, Select and Back. |
| `series-count` | `src/booksync/system/SeriesScreen.cpp:711` | matches (normalized fixture; capture approval pending) | X4 Pro: touch. X3: text-only covers, Prev/Next focus, Select and Back. |
| `series-count-invalid` | `src/booksync/system/SeriesScreen.cpp:711` | matches (normalized fixture; capture approval pending) | X4 Pro: touch. X3: text-only covers, Prev/Next focus, Select and Back. |
| `series-files` | `src/booksync/system/SeriesScreen.cpp:711` | matches (normalized fixture; capture approval pending) | X4 Pro: touch. X3: text-only covers, Prev/Next focus, Select and Back. |
| `series-review` | `src/booksync/system/SeriesScreen.cpp:711` | matches (normalized fixture; capture approval pending) | X4 Pro: touch. X3: text-only covers, Prev/Next focus, Select and Back. |
| `series-connect-failed` | `src/booksync/system/SeriesScreen.cpp:711` | matches (normalized fixture; capture approval pending) | X4 Pro: touch. X3: text-only covers, Prev/Next focus, Select and Back. |
| `series-file-unavailable` | `src/booksync/system/SeriesScreen.cpp:711` | matches (normalized fixture; capture approval pending) | X4 Pro: touch. X3: text-only covers, Prev/Next focus, Select and Back. |
| `series-preview-error` | `src/booksync/system/SeriesScreen.cpp:711` | matches (normalized fixture; capture approval pending) | X4 Pro: touch. X3: text-only covers, Prev/Next focus, Select and Back. |
| `series-incomplete-notice` | `src/booksync/system/SeriesScreen.cpp:711` | matches (normalized fixture; capture approval pending) | X4 Pro: touch. X3: text-only covers, Prev/Next focus, Select and Back. |
| `series-unavailable` | `src/booksync/system/SeriesScreen.cpp:711` | matches (normalized fixture; capture approval pending) | X4 Pro: touch. X3: text-only covers, Prev/Next focus, Select and Back. |
| `series-no-eligible` | `src/booksync/system/SeriesScreen.cpp:711` | differs: Pro/Classic warning uses three lines; shared heading worker owns the excluded fix | X4 Pro: touch. X3: text-only covers, Prev/Next focus, Select and Back. |
| `series-queue` | `src/booksync/system/SeriesScreen.cpp:711` | matches (normalized fixture; capture approval pending) | X4 Pro: touch. X3: text-only covers, Prev/Next focus, Select and Back. |
| `series-paused` | `src/booksync/system/SeriesScreen.cpp:711` | matches (normalized fixture; capture approval pending) | X4 Pro: touch. X3: text-only covers, Prev/Next focus, Select and Back. |
| `series-auth` | `src/booksync/system/SeriesScreen.cpp:711` | matches (normalized fixture; capture approval pending) | X4 Pro: touch. X3: text-only covers, Prev/Next focus, Select and Back. |
| `series-resume` | `src/booksync/system/SeriesScreen.cpp:711` | matches (normalized fixture; capture approval pending) | X4 Pro: touch. X3: text-only covers, Prev/Next focus, Select and Back. |
| `series-file-error` | `src/booksync/system/SeriesScreen.cpp:711` | matches (normalized fixture; capture approval pending) | X4 Pro: touch. X3: text-only covers, Prev/Next focus, Select and Back. |
| `series-row-canceled` | `src/booksync/system/SeriesScreen.cpp:711` | matches (normalized fixture; capture approval pending) | X4 Pro: touch. X3: text-only covers, Prev/Next focus, Select and Back. |
| `series-canceled` | `src/booksync/system/SeriesScreen.cpp:711` | matches (normalized fixture; capture approval pending) | X4 Pro: touch. X3: text-only covers, Prev/Next focus, Select and Back. |
| `series-complete` | `src/booksync/system/SeriesScreen.cpp:711` | matches (normalized fixture; capture approval pending) | X4 Pro: touch. X3: text-only covers, Prev/Next focus, Select and Back. |

## Coordinator decisions and acceptance

1. **Series entry and compact grouping are separate routes.** The Library Series
   tile and Series widget retain F36c cover cards. Browse → Series retains F36a
   compact groups, including count-unknown incomplete membership. The earlier
   coordinator-only supersession did not document user approval and is withdrawn.
2. **Live counts implemented.** The adapter normalizes catalog-wide server totals
   after metadata enumeration. It accepts only a complete, bounded summary whose
   book total matches the synced enumeration. Projection v4 publishes its checksummed
   trailer with the same atomic scoped generation and recovers it offline; v2/v3
   retain unknown totals until a successful sync. Library publishes books, authors,
   series, collections, libraries, saved lists, reading, local files, and verified
   linked books independently. Linked means an independently bound identity with
   a currently existing local path; unrelated SD files are excluded.
   Primary-series membership remains explicitly partial even when the independent
   server-wide series entity total is exact. F36c uses **“N+ books”** and
   **“Some books not saved yet”**; complete-series predicates remain unsupported
   rather than claiming secondary membership coverage. UI uses Library only.
3. **Capture approval remains pending.** Review the external mockup/before/after
   gallery before merging. The two supplemental empty/count cases also need
   review; they reuse the approved translated empty-state wording. Simulator
   geometry and builds cannot grant maintainer visual approval.

## Round 3 review audit (before: `84f33e32`)

All five coordinator findings are resolved in runtime `747ed2b63`. The gallery
includes mockup / reviewed Round 2 before / new after comparisons, while retaining
all 62 original base-before triples and PNG pairs. “Matches” remains subject to
maintainer approval of those images.

| Finding | Drawing / implementation owner | Verdict and evidence |
| --- | --- | --- |
| Raw synthetic hashes in shelf titles | `test/simulator/copy_sync.py:51`; `src/booksync/system/CatalogScreen.cpp:285`; `test/simulator/live_catalog_server.py` | matches: shared E2E copy uploads explicitly named books `Synthetic copy <UUID>`. The live review now creates an isolated catalog/account containing clean manifest EPUBs. Empty titles and opaque hash/UUID title tokens render translated **Untitled**, never an ID fallback. Parser accepts absent/null/empty titles without substituting aliases. Placeholder scenario exercises missing and hash-bearing titles. |
| Cached covers / titled placeholders | `src/booksync/services/Library.cpp:53`; `src/booksync/system/CatalogScreen.cpp:328` | matches: X4 Pro/Classic load existing native thumbnail/cover BMP caches through Library, using independently verified local paths. Missing cache draws wrapped serif titles with plain, sparse hatch, solid or inset-border styles. Round 3 proved retrieval from seeded BMPs; Round 4 replaces that writer with actual native JPEG/PNG cache generation below. Separate missing-cache captures prove all four styles. X3 retains approved text-only shelves. |
| Known Authors page count | `src/booksync/ui/Catalog.cpp:310`; `src/booksync/system/CatalogScreen.cpp:990` | matches: uses known query total, published unfiltered root total or complete final-page extent. Only truly unknown totals with more results show `?`. Host test: 24 authors / 3 rows = 8 pages; live: 10 authors / 3 rows = 4 pages. |
| Stippled row thumbnails | `src/booksync/system/CatalogScreen.cpp:328` | matches: shared book-row miniature uses a clean outline and number, including Authors, list pages and All books; cached image rendering is reserved for shelf covers. Framebuffer checks inspect 13 miniatures per graphical profile. |
| Small/lowered Back label | `src/booksync/system/CatalogScreen.cpp:309` | matches: 15px Back and 23px title share logical baseline 35, retaining existing header controls. Recorded text baselines and Back ink width are checked on all three profiles. |

The cover worker makes one fallible <=32 KiB allocation for eight fixed cached
bitmaps and bounded BMP parsing scratch, because it is too large for the task
stack. It advances at most eight image rows per foreground tick, closes storage
handles each tick, invalidates on account scope changes, and does no I/O or
allocation during paint. X3 compiles out cover work and does not allocate it.
It reads existing caches only; it adds no cover download, SDK dependency or
second framebuffer. Library/server boundaries and projection cache format remain
unchanged in Round 3.

## Round 4 cover audit

The reviewed horizontal stripes are **source artwork**, not JPEG/PNG decode
corruption: Orbify `tools/e2e/kit.py:70` creates its seed PNGs with a single gray
value per row, alternating every 40 rows. Round 3’s Python cache fixture writer
then hard-thresholded those gray bands into solid black/white bars, bypassing
the native decoder. That writer is now removed: the regular live scenario also
generates its caches through the actual firmware JPEG/PNG path.
An actual embedded striped PNG and the
generator source are retained beside the reviewed Round 3 before capture.

The investigation also found real cover-path defects. The old
`Library.cpp` worker forced every BMP into 128×192 and thresholded all gray values
at 128. The old `CatalogScreen.cpp` stretched that result to the shelf box and
point-sampled its existing dither pattern. This distorted proportions, discarded
gray levels and could alias a dither into false bands.

`src/booksync/services/Library.cpp:1102` now retains aspect ratio, area-averages
cached palette values and applies ordered dithering. It reads at most eight
**source** rows per foreground tick; a reused 512-byte accumulation row fits
inside the existing <=32 KiB fallible workspace. `CoverRaster.h` provides bounded
integer area weights and final-size dithering. `CatalogScreen.cpp:329` contains
the complete cover inside the outlined tile and filters the cached dot pattern
before final-size quantization. No decoder, allocation or storage I/O runs in
paint; X3's text-only path and cover allocation gating remain unchanged.

New realistic proof uses an Earth photographic JPEG (600×900) and illustrated
RGB PNG (600×800), both with book text and continuous grayscale ramps. The owned
server scenario uploads four real EPUBs and syncs through the production Library.
`Epub::generateCoverBmp(false)` creates the BMPs using the actual firmware
JPEG/PNG decoders, scaler and ditherer. Python does **not** synthesize their caches.
`simulator-base` defines `CROSSPOINT_SIM_USE_NATIVE_DECODERS`; the older stub-only
simulator caveat does not apply to these builds.
The native BMPs, original encoded artwork, full screens, individual rendered
covers and quality metrics are in `evidence/round4`.

- `test/simulator/cover_catalog.py <profile>` runs the realistic live-provider
  proof on X4 Pro and Classic; `cover_quality.py <profile>` checks all eight shelf
  covers against the native decoded artwork, aspect ratios, and six distinct,
  monotonic gradient bins. The photographic content renders at 72×108 and the
  illustrated content at 81×108 within the existing 98×110 outlined tiles.
- The regular 59-book live scenario also passes after removing its Python BMP
  writer, including 54 actual native cache generations and five Back routes.
- All 91 host cases pass (87 Library controller + four new raster tests).
  A checkerboard regression proves that area filtering retains a 50% midtone
  which the old nearest-neighbor method collapses to solid black.
- Both graphical profiles rerun all 32 Library scenarios and the existing
  header, numbered-row and placeholder-style pixel checks. Round 3's unchanged
  Series/X3 evidence is retained, with its original provenance.

Runtime: `fa8f535eb` (Round 4 cover changes); hardware build sizes and graphical
capture receipts below are refreshed for this runtime. The only remaining
acceptance gate is maintainer visual approval; this PR stays draft and unmerged.

## Round 5 current cover acceptance

Round 4's one-bit dot-density tiles did not meet the coordinator's readability
requirement. **The production Library dashboard now keeps true 2-bit tiles and
renders them through the reader's four-level display path.**

| Requirement | Owner | Current evidence |
| --- | --- | --- |
| Four gray levels at small tile size | `src/booksync/services/Library.cpp:1120`, `CoverRaster.h`, `CatalogScreen.cpp:1290` | Retain two-bit final-size pixels; area reduction, contrast/gamma lift and quiet ordered dither. Native SDL capture contains actual black, dark gray, light gray and white, rather than a one-bit proxy. |
| Cover remains visible and title caption remains the title source | `CatalogScreen.cpp:338`, `CatalogScreen.cpp:461` | No embedded-lettering legibility gate. Photo, illustration and type-only art remain visible; all three metadata title captions are asserted. |
| Realistic seeded covers | `test/simulator/live_catalog_server.py` | Temporary review EPUBs replace patterned source covers with the three real cover images; shared Orbify E2E files are unchanged. The regular 59-book live scenario passes with real art. |
| Source/native 1x proof on both profiles | `test/simulator/cover_catalog.py`, `cover_quality.py` | Six real EPUBs, all three cover types, eight displayed tiles per profile; source and native crops are shown at native PNG dimensions on Pro and Classic. Full Library screens are also 1x. |
| Back preserves the gray view | `CatalogScreen.cpp`, `test/simulator/LiveCatalogScenario.h` | Cache the requested view format independently of the reference. All eight two-bit views are asserted after Authors/Series/On card/All books Back, allowing the bounded worker to republish after Home retires it. |

`GfxRenderer::displayGrayscaleBase`, `copyGrayscaleLsbBuffers`,
`copyGrayscaleMsbBuffers` and `displayGrayBuffer` are the existing reader APIs.
Only cover regions are replayed into those planes; text/controls keep their
approved binary presentation. The cached BW scene is repainted afterwards and
`cleanupGrayscaleWithFrameBuffer` restores the controller baseline. There is no
second full-screen framebuffer or paint-time allocation/storage access.

Each cover retains its existing **3,072-byte pixel array**. A 96×108 maximum
2-bit tile needs at most 2,592 bytes, with original proportions retained. The
optional gray API preserves the old monochrome `readCover` contract through
in-place compaction for other screens. The cache remains <=32 KiB, eight source
rows per worker tick; the activity's eight tile copies occupy 24,624 bytes.
Oversized two-bit payloads are rejected before paint. X3 allocates no cover cache
and retains its text-only presentation.

The loader prefers the reader's Even `cover_absolute_v2.bmp`. If only a native
legacy cache exists, it recovers the calibrated reconstruction levels from
`legacyTonePalette` before the small-size tone curve; treating that cache as
linear gray made dark lettering too pale. Missing binding/cache publication is
retried at most once per 256 foreground worker ticks after index recovery; invalid
file errors remain one-shot until another intent. No persistent cache format changes.

The capture helper reads the actual SDL HAL compositor with both uploaded planes.
The older direct BW working-buffer capture cannot show gray and is not used for
these dashboard proofs. The simulator's four visible levels are 0/96/200/255;
its 2-pixel bezel crop is padded back to the logical canvas for geometry checks.
All source/native comparisons use **1x**, with no browser enlargement required.

Runtime source: `002ad1c0e`. All 93 affected host cases (87 controller + six raster)
pass. Both graphical profiles run the realistic live-provider proof, native
four-level/format/aspect/caption checks, Back checks, all 32 Library cases and the
existing header/numbered-row/placeholder invariants. The regular 59-book realistic
seed proof also passes. Final firmware budgets are recorded with these captures.
Maintainer visual approval remains pending; no device is used and no merge is made.

| Round 5 build | Image bytes | Free slot bytes | Required reserve | Static RAM |
| --- | ---: | ---: | ---: | ---: |
| x4-pro | 6,221,344 | 332,256 | 131,072 | 153,720 |
| default | 6,413,200 | 140,400 | 131,072 | 92,444 |


## Changes and hardware verification

The existing Library and Series owners are reused. A complete zero-row shelf
now draws `No books here yet.`; unavailable collection metadata no longer prints
`0 collections`. Saved-list rows use the mockup’s small rounded corners. Series
Review/Start actions stay outlined; invalid count submissions retain the ordinary
Review action and stay in the editor. File/queue choices use compact rounded
rectangles, and page error/Retry spacing follows F36c. The F36c status strip now shows known clock/battery values through the existing
Library interface. Each foreground activity caches at most eight bytes so paint
never reads the provider; unknown values leave the strip blank. The strip adds
no allocation or source I/O during paint. The live-facade follow-up adds the
bounded shelf workspace, versioned totals trailer and adapter summary request
described below; it adds no second framebuffer.

Maintainer-only hardware follow-up (agents have not touched any device): on
X4 Pro complete a Library sync, verify badges against the selected server and
verify that unrelated SD files are excluded from linked copies. Reopen Library
without networking: the recovered projection should retain its published counts.
Open Authors, On card, saved lists and Series. Partial primary-series groups use
“N+ books” and “Some books not saved yet”; an absent primary never proves that
a book has no secondary series. Check rows, chooser corners and outlined Review/Start;
Back must restore the originating list/page/focus. With a complete zero-result
source, shelves show real empty text; missing data retains the approved Retry
state. On X3 repeat with Prev/Next, Select and Back, checking text-only shelves
and readable focus. Leave an active download via Back and confirm it cannot
later auto-open over another screen. No EPUB cache reset is needed.

On X4 Pro/Classic, open a linked EPUB with a native cached cover and return to
Library: its shelf should show that cover. An uncached book should show a titled
placeholder; an untitled book should say Untitled. Authors must show a known page
denominator after sync. Check that numbered list miniatures stay clean outlines
and Back aligns with the title.

For maintainer-only physical verification, open a photo JPEG, illustrated PNG
and type-only EPUB to populate native cover caches, return to Library and compare
Discover / Recently added against their source covers. Expect four visible gray
levels, retained proportions and readable metadata captions. Repeat Back from
Authors, Series, On card and All books; gray views should republish after any
index recovery. Existing Even and legacy caches are supported; no cache-format
reset is required. Agents have not accessed hardware.

## Round 3 baseline validation (retained)

Runtime implementation: `747ed2b63f6e4d842b8a3920977898b5fc3a6f5e`.
The Round 3 validation uses a clean detached checkout of that commit at
`/tmp/parlib-native-validation`, separately from the hardware build worktree.

- Round 3 affected host checks: **23 catalog parser, 30 catalog job/cache,
  31 query and 87 Library controller tests**, plus query-stack and geometry
  guards (ten geometry probes), all pass. The unchanged HTTP/adapter paths retain
  the prior 23 HTTP and 14 adapter passing receipts.
- `test/simulator/live_catalog.py` runs the real Account, transport, LiveSync,
  scoped projection and production `offlineLibrary`, without SceneLibrary or
  response replacement. On X4 Pro, Classic and X3 it checks synced totals against
  an independent owned-server response: **59 books, 10 authors, 3 series,
  0 collections, 59 verified linked copies** (60 local files including an unrelated file). It checks cache recovery, eight real
  shelf rows, total/publication metadata, partial Series wording and five Back
  routes through production input. An unrelated progress-phase failure does
  not prevent a complete catalog generation from publishing its valid counts.
- Round 3 visual checks pass header baselines, 13 clean numbered miniatures on each graphical profile, four titled placeholder styles, eight Untitled labels for missing/hash-bearing titles, and live known pagination.
- Discover is a frozen, evenly spread sample of real saved catalog rows;
  Recently added sorts the saved added-date metadata. Both publish independently
  known totals, never dashes or missing-data Retry cards after materialization.
- The dashboard alone allocates a fallible <=24 KiB cached window/query workspace
  (too large for the task stack). Its existing <=48 KiB scan worker is released
  after sorting; both are retired with the dashboard/account. Each scan tick
  reads at most 16 records; the four discovery records are bounded separately.
  No per-record allocation or paint-time source I/O is added. The additional graphical cover workspace is described in the Round 3 audit above.
- On all three profiles all 32 Library cases and all 31 Series states plus grouped
  context pass, including Back, clipping, controls, status strip and emphasis.
  The adapter's catalog-summary request has a bounded 45-second timeout; other
  requests retain 15 seconds and the same cancellation predicate.

Scenario entry points (run after building each of `x4-pro-simulator`,
`x4-classic-simulator`, and `simulator-X3`):

```sh
python3 test/simulator/live_catalog.py <profile>
python3 test/simulator/catalog_surface.py <profile>
python3 test/simulator/series_surfaces.py <profile>
python3 test/simulator/catalog_visual_parity.py <profile>
```

The live scenario requires `BOOKSYNC_E2E_KIT` and `BOOKSYNC_E2E_STATE` pointing to
an already owned local E2E kit/server. Its default helper creates and removes only
its own review account/library. Credentials remain transient in memory/environment;
no credentials appear in the receipts. The live-provider scenario must run before
the pixel checks, which inspect its All books and pagination captures.

## Round 4 builds and capture receipts

Runtime cover implementation: `fa8f535eb`. The firmware worktree and a separate
hardware-build checkout use identical runtime source files. Round 4 reruns the
91 affected host cases, geometry guard, realistic live-provider proof, 32 Library
states and the existing visual invariants on both graphical profiles. Quality
checks additionally compare each native cache against its encoded JPEG/PNG source
(correlation >0.85), then check final framebuffer agreement, source proportions
and six distinct gradient bins. `cover_quality.py` requires Pillow on the host.

| Build | Image bytes | Free slot bytes | Required reserve | Static application RAM |
| --- | ---: | ---: | ---: | ---: |
| X4 Pro | 6,219,184 | 334,416 | 131,072 | 153,720 |
| default / X3 C3 | 6,411,840 | 141,760 | 131,072 | 92,444 |

Static application RAM is linked data/BSS; these are not physical heap,
max-allocation-block or task-watermark measurements. No device was accessed.
The isolated C3 build needed the Pioarduino linker-path parsing repair documented
in `.claude/CONTEXT.md`: only the leading `-L` flag is stripped, preserving `-LIB`
in the requested paths. The configured 6.1.19 CLI / SCons 4.8.1 pair was used.
No firmware flags or SDK gitlinks were changed for that toolchain repair.

External capture index (62 approved rows, each with mockup / before / after,
plus 62 exported PNG pairs, reviewed Round 4 before captures, and photo/illustrated/type-only source vs native comparisons at 1x on Pro and Classic):

`/private/tmp/claude-501/-Users-temporalis/c9178628-fdf5-46d3-a4c3-904de2daad4d/scratchpad/fx/X4-012-UI/captures/par-LIB/index.html`

The current proof is `evidence/round5/index.html`, with a combined
`cover-comparison-1x.png`. Its live catalog contains six books, one author, one
series, zero collections, six linked copies and seven local files. The 59-book
realistic seeded run is supplemental. Historical Round 4 and unchanged Round 3
Series/X3 captures retain their original provenance.


The index links all images locally. `manifest.json` records PNG hashes;
`provenance.json` records runtime source and simulator program hashes. Geometry,
known/unknown status proof, build/size receipts, host logs and X3 PNGs are under
`evidence/`. Four approved after rows now use the live provider, plus a supplemental live All books capture; remaining state variants use
normalized fixtures. Before captures use base runtime sources, with only the initial gap
document committed. All evidence remains outside the repository.


## PR #117 parity correction review (2026-11-30)

- Fresh branch checkout: `~/booksync-review/wt/fix117-review`.
- Separate simulator validation checkout: `~/booksync-review/wt/fix117-simulator`.
  PlatformIO core changes can clear the common build directory; simulator and
  firmware validation now use separate checkouts, with native binaries retained
  beside the gallery. Both validate the implementation in `ff5d665c178ffca6b10a5739654be25b4ee3e93a`.
- Mockup source: Orbify `c8c514c5feb7a77d5e68748cb1677024d670465d`,
  `docs/design/booksync-firmware/mockups.html` and its F36a/F36c galleries.
- Gallery tool: draft PR #129, `ab56eca3f75e9fea8970969e069369e2350bcf36`,
  separate checkout `~/booksync-review/wt/fix117-gallery`.
- Tool mapping bug: `tools/parity/specs/pr117.json` mapped both `series-groups`
  and `list-incomplete` to `series-surfaces/series-group-context.pgm`. In the
  isolated tool checkout, each now maps to `catalog-surface/<row-id>.pgm` on
  all three profiles. The tool implementation is unchanged. Both the modified
  spec hash and exact tool hash are recorded by the generated provenance.
- New Gallery: `~/booksync-review/captures/all/pr117/index.html`. Final statuses
  come from direct image review; simulator geometry assertions supplement it.
- `series-no-eligible` heading metrics are deliberately left for the separate
  shared worker requested by the user. No user-approved deviations are claimed.

The notice panel now measures its actual word wrapping with the same bounded
96-byte scratch buffer and line pitch used for painting. It does not allocate
heap storage. The filename notice uses a 160-byte stack format buffer matching
its existing paint path. Compact grouping uses one location flag, retained with
Back history; it reuses the existing three-row renderer and query storage.

Maintainer hardware verification (not performed here): on X3, open Library →
Browse → Series, verify three groups including “Not in a series”, enter a group
and Back, and test incomplete saved membership with unknown counts. From a
Series download attempt with incomplete membership, verify the complete refresh
warning ends in “downloading” above Back. On Pro/Classic, check compact groups
and ensure the Library Series tile still uses the F36c cover-card entry. No
EPUB cache reset is needed. No devices, serial ports or flashing were accessed.


### Pre-#130 image verdicts (superseded)

All 62 regenerated seven-column rows were opened and compared across Pro,
Classic and X3. The verdict file binds every mapped image hash. All six head
capture runners and both retained base runners passed. The gallery uses the
unchanged PR #129 tool implementation; its corrected row mapping is retained
as `~/booksync-review/captures/all/pr117/rows.json`.

| Requested row | Current visual result |
| --- | --- |
| `series-groups` | Fixed: Series title, grouping chip, three groups, individual previews and paged footer are retained on all three profiles. |
| `list-incomplete` | Fixed: incomplete membership, three Count unknown labels and Saved view footer are retained on all three profiles. |
| `series-incomplete-notice` | Fixed: the warning ends in downloading on the third line above Back, including X3. |
| `series-no-eligible` | Still differs: Pro/Classic wrap to three lines rather than two. Explicitly skipped for the shared heading-metrics worker; X3 retains two lines. |

No user-approved deviations are claimed. Matches describe normalized native
presentation, not pixel-identical browser font rasterization or synthetic
fixture pagination, live-server acceptance, or physical display acceptance.

Focused validation: 94 host cases in `BookSyncCatalogSurfaceTest`, ten geometry
guard cases, and Library/Series capture checks on all three simulator profiles.
The X3 `default` firmware image is 6,414,112 bytes, leaving **139,488 bytes free**
in the 6,553,600-byte app slot; the unchanged 131,072-byte reserve passes. Static
application RAM is 92,444 bytes; this is not a runtime heap/stack measurement.
Firmware builds passed for `default`, `x4-pro` and `x4-classic`. Build logs and
the X3 reserve report remain beside the external gallery.


## Stacked on typography PR #130 (2026-11-30)

Base: `edfb5e60069af71790bc743aa3d71559270253e4`, unmerged branch
`fix/booksync-serif-heading`. The rebase follows that PR's migration notes:
both cached covers and numbered placeholders retain their bounded gray-plane
replay lists, title fallback and serif cover handling. No extra framebuffer or
heap allocation is introduced. The shared dialog measurement replaces the old
local notice measurement. No service or plugin-adapter boundary changed.

Implementation: `1f679f950696cb15fd165609a64392b579dbc033`.
Library now uses the shared logical scale with the full X3 content width,
54px header, 48px footer, corrected Sources rows and rounded-card focus rings.
Series uses the same panel origin as its status/header/footer, corrected next
card offsets, 49px ordinary table rows and 50px choice rows with 6px gaps.
Completed queue rows omit the choice gap. Row painting, scrolling and hit targets
use the same row spans. Preview and Review action spacing follows the specimen. Count-field insets,
paired actions and touch-keypad pitch follow the same exported HTML bounds;
the grouped X3 entry retains four 39px text rows in each 232px card.

The pre-#130 normalized verdicts above are superseded. In this review only
font face/metrics are excluded; fixture values, geometry, content, tones,
icons, focus and dimming remain visible differences. No approved deviations
are claimed. The tool's corrected mappings for the two compact Series states
remain in the external `rows.json`; PR #129's implementation is unchanged.

Hardware follow-up, not performed: on X3, Pro and Classic open Library → Browse
→ Series, verify three compact groups and Back history, then open Series from
the Library tile for the separate cover-card entry. Check Sources alignment,
filter chips, focus outlines, Series next-card/member positions, Preview,
Review and completed/active queue row spacing. Trigger incomplete membership
and confirm the warning ends with “downloading”. No cache reset is needed.


### Strict visual verdicts after #130 (superseded by acceptance.md)

The strict review is **0 matches / 62 differs / 0 blocked**. Every row was
opened across Pro, Classic and X3. Font face/metrics alone were ignored; no
other discrepancy was normalized away. In particular, the physical X3 panel
is 528×792 while its approved HTML specimen is 480×800: the wider content
and higher footer remain visible differences, not an approved deviation.

The requested state/content defects are fixed: `series-groups` retains three
compact groups; `list-incomplete` retains saved incomplete membership and three
unknown counts; the incomplete notice retains “downloading”; and #130 resolves
the extra-line no-eligible warning. These rows still differ for the reasons in
the table. The ten-book Preview now retains the seventh visible title inside
the approved 326px table window. Its final row, scrollbar and hit testing use
the same clipped bounds.

Gallery, exact image hashes and individual reasons:
`~/booksync-review/captures/all/pr117/index.html`, `manifest.json`, `reviews.json`.
The full row table below supersedes all earlier normalized match claims.

| Row | Result | Remaining non-font cause |
| --- | --- | --- |
| `library` | Differs | Dashboard cover tones/pattern artwork and shuffle/category icons differ. X3 also spans 528×792 rather than the 480×800 specimen. |
| `library-browse` | Differs | Browse/source borders are black rather than CSS #aaa. X3 also spans 528×792 rather than the 480×800 specimen. |
| `library-offline` | Differs | Dashboard cover tones/pattern artwork and shuffle/category icons differ. X3 also spans 528×792 rather than the 480×800 specimen. |
| `library-missing` | Differs | Dashboard shuffle/category icons differ. X3 also spans 528×792 rather than the 480×800 specimen. |
| `library-loading` | Differs | Dashboard shuffle/category icons differ. X3 also spans 528×792 rather than the 480×800 specimen. |
| `library-error` | Differs | Dashboard shuffle/category icons differ. Widget copy says “Could not load this widget” instead of “Couldn’t load this widget”. X3 also spans 528×792 rather than the 480×800 specimen. |
| `authors` | Differs | Pro/Classic numbered thumbnails are native gray 200 rather than CSS #eee (238); group reading-order marker rendering differs. X3 also spans 528×792 rather than the 480×800 specimen. |
| `series-groups` | Differs | Pro/Classic numbered thumbnails are native gray 200 rather than CSS #eee (238); group reading-order marker rendering differs. X3 also spans 528×792 rather than the 480×800 specimen. |
| `on-card` | Differs | Native row separators are black rather than CSS #aaa; Pro/Classic thumbnails are gray 200 rather than CSS #eee (238). X3 also spans 528×792 rather than the 480×800 specimen. |
| `lists` | Differs | Browse/source borders are black rather than CSS #aaa. X3 also spans 528×792 rather than the 480×800 specimen. |
| `scope` | Differs | Native row separators are black rather than CSS #aaa; Pro/Classic thumbnails are gray 200 rather than CSS #eee (238). Footer is 1/17 rather than specimen 1/28. X3 also spans 528×792 rather than the 480×800 specimen. |
| `list-page` | Differs | Native row separators are black rather than CSS #aaa; Pro/Classic thumbnails are gray 200 rather than CSS #eee (238). Footer is 2/2004 rather than specimen 2/806. X3 also spans 528×792 rather than the 480×800 specimen. |
| `list-back` | Differs | Native row separators are black rather than CSS #aaa; Pro/Classic thumbnails are gray 200 rather than CSS #eee (238). Footer is 2/17 rather than specimen 2/28. X3 also spans 528×792 rather than the 480×800 specimen. |
| `list-empty` | Differs | X3 content spans its 528×792 panel rather than the 480×800 specimen, changing usable width and footer position. |
| `list-missing` | Differs | X3 content spans its 528×792 panel rather than the 480×800 specimen, changing usable width and footer position. |
| `list-incomplete` | Differs | Pro/Classic numbered thumbnails are native gray 200 rather than CSS #eee (238); group reading-order marker rendering differs. X3 also spans 528×792 rather than the 480×800 specimen. |
| `list-error` | Differs | X3 content spans its 528×792 panel rather than the 480×800 specimen, changing usable width and footer position. |
| `lists-unsupported` | Differs | X3 content spans its 528×792 panel rather than the 480×800 specimen, changing usable width and footer position. |
| `download-options` | Differs | Modal backdrop/shadow is stippled rather than continuous gray; Pro/Classic actions have fuller pill corners than the specimen. X3 also spans 528×792 rather than the 480×800 specimen. |
| `download-offline` | Differs | Modal backdrop/shadow is stippled rather than continuous gray; Pro/Classic actions have fuller pill corners than the specimen. X3 also spans 528×792 rather than the 480×800 specimen. |
| `download-preparing` | Differs | Native row separators are black rather than CSS #aaa; Pro/Classic thumbnails are gray 200 rather than CSS #eee (238). X3 also spans 528×792 rather than the 480×800 specimen. |
| `download-progress` | Differs | Modal backdrop/shadow is stippled rather than continuous gray; Pro/Classic actions have fuller pill corners than the specimen. X3 also spans 528×792 rather than the 480×800 specimen. |
| `download-unknown` | Differs | Modal backdrop/shadow is stippled rather than continuous gray; Pro/Classic actions have fuller pill corners than the specimen. X3 also spans 528×792 rather than the 480×800 specimen. |
| `download-failed` | Differs | Modal backdrop/shadow is stippled rather than continuous gray; Pro/Classic actions have fuller pill corners than the specimen. X3 also spans 528×792 rather than the 480×800 specimen. |
| `download-canceled` | Differs | Modal backdrop/shadow is stippled rather than continuous gray; Pro/Classic actions have fuller pill corners than the specimen. X3 also spans 528×792 rather than the 480×800 specimen. |
| `download-unsupported` | Differs | Native row separators are black rather than CSS #aaa; Pro/Classic thumbnails are gray 200 rather than CSS #eee (238). X3 also spans 528×792 rather than the 480×800 specimen. |
| `download-login` | Differs | Modal backdrop/shadow is stippled rather than continuous gray; Pro/Classic actions have fuller pill corners than the specimen. X3 also spans 528×792 rather than the 480×800 specimen. |
| `download-space` | Differs | Native row separators are black rather than CSS #aaa; Pro/Classic thumbnails are gray 200 rather than CSS #eee (238). X3 also spans 528×792 rather than the 480×800 specimen. |
| `download-access` | Differs | Native row separators are black rather than CSS #aaa; Pro/Classic thumbnails are gray 200 rather than CSS #eee (238). X3 also spans 528×792 rather than the 480×800 specimen. |
| `list-saved` | Differs | Native row separators are black rather than CSS #aaa; Pro/Classic thumbnails are gray 200 rather than CSS #eee (238). X3 also spans 528×792 rather than the 480×800 specimen. |
| `series-group-context` | Differs | Shared Series chrome uses black rules instead of CSS gray; search/battery icon rendering differs. Native synthetic cover artwork/tone differs on Pro/Classic. X3 also spans 528×792 rather than the 480×800 specimen. |
| `series-ready` | Differs | Shared Series chrome uses black rules instead of CSS gray; search/battery icon rendering differs. Native synthetic cover artwork/tone differs on Pro/Classic. X3 also spans 528×792 rather than the 480×800 specimen. |
| `series-offline` | Differs | Shared Series chrome uses black rules instead of CSS gray; search/battery icon rendering differs. Native synthetic cover artwork/tone differs on Pro/Classic. X3 also spans 528×792 rather than the 480×800 specimen. |
| `series-incomplete` | Differs | Shared Series chrome uses black rules instead of CSS gray; search/battery icon rendering differs. Native synthetic cover artwork/tone differs on Pro/Classic. X3 also spans 528×792 rather than the 480×800 specimen. |
| `series-saved` | Differs | Shared Series chrome uses black rules instead of CSS gray; search/battery icon rendering differs. Native synthetic cover artwork/tone differs on Pro/Classic. X3 also spans 528×792 rather than the 480×800 specimen. |
| `series-unknown` | Differs | Shared Series chrome uses black rules instead of CSS gray; search/battery icon rendering differs. Native synthetic cover artwork/tone differs on Pro/Classic. X3 also spans 528×792 rather than the 480×800 specimen. |
| `series-loading` | Differs | Shared Series chrome uses black rules instead of CSS gray; search/battery icon rendering differs. X3 also spans 528×792 rather than the 480×800 specimen. |
| `series-not-saved` | Differs | Shared Series chrome uses black rules instead of CSS gray; search/battery icon rendering differs. X3 also spans 528×792 rather than the 480×800 specimen. |
| `series-empty` | Differs | Shared Series chrome uses black rules instead of CSS gray; search/battery icon rendering differs. X3 also spans 528×792 rather than the 480×800 specimen. |
| `series-error` | Differs | Shared Series chrome uses black rules instead of CSS gray; search/battery icon rendering differs. X3 also spans 528×792 rather than the 480×800 specimen. |
| `series-preview` | Differs | Shared Series chrome uses black rules instead of CSS gray; search/battery icon rendering differs. Modal backdrop is a 1-bit stipple rather than continuous light-gray dimming; X3 action labels align left rather than center. X3 also spans 528×792 rather than the 480×800 specimen. |
| `series-offline-preview` | Differs | Shared Series chrome uses black rules instead of CSS gray; search/battery icon rendering differs. Modal backdrop is a 1-bit stipple rather than continuous light-gray dimming; X3 action labels align left rather than center. X3 also spans 528×792 rather than the 480×800 specimen. |
| `series-gap` | Differs | Shared Series chrome uses black rules instead of CSS gray; search/battery icon rendering differs. Modal backdrop is a 1-bit stipple rather than continuous light-gray dimming; X3 action labels align left rather than center. X3 also spans 528×792 rather than the 480×800 specimen. |
| `series-preview-ten` | Differs | Shared Series chrome uses black rules instead of CSS gray; search/battery icon rendering differs. Modal backdrop is a 1-bit stipple rather than continuous light-gray dimming; X3 action labels align left rather than center. X3 also spans 528×792 rather than the 480×800 specimen. The native scroll indicator has no visible counterpart in the specimen. |
| `series-count` | Differs | Shared Series chrome uses black rules instead of CSS gray; search/battery icon rendering differs. On Classic/X3, Count Cancel lacks the specimen focus ring; X3 actions align left rather than center. X3 also spans 528×792 rather than the 480×800 specimen. |
| `series-count-invalid` | Differs | Shared Series chrome uses black rules instead of CSS gray; search/battery icon rendering differs. On Classic/X3, Count Cancel lacks the specimen focus ring; X3 actions align left rather than center. X3 also spans 528×792 rather than the 480×800 specimen. |
| `series-files` | Differs | Shared Series chrome uses black rules instead of CSS gray; search/battery icon rendering differs. Modal backdrop is a 1-bit stipple rather than continuous light-gray dimming; X3 action labels align left rather than center. X3 also spans 528×792 rather than the 480×800 specimen. |
| `series-review` | Differs | Shared Series chrome uses black rules instead of CSS gray; search/battery icon rendering differs. Modal backdrop is a 1-bit stipple rather than continuous light-gray dimming; X3 action labels align left rather than center. X3 also spans 528×792 rather than the 480×800 specimen. |
| `series-connect-failed` | Differs | Shared Series chrome uses black rules instead of CSS gray; search/battery icon rendering differs. Modal backdrop is a 1-bit stipple rather than continuous light-gray dimming; X3 action labels align left rather than center. X3 also spans 528×792 rather than the 480×800 specimen. |
| `series-file-unavailable` | Differs | Shared Series chrome uses black rules instead of CSS gray; search/battery icon rendering differs. Modal backdrop is a 1-bit stipple rather than continuous light-gray dimming; X3 action labels align left rather than center. X3 also spans 528×792 rather than the 480×800 specimen. |
| `series-preview-error` | Differs | Shared Series chrome uses black rules instead of CSS gray; search/battery icon rendering differs. Modal backdrop is a 1-bit stipple rather than continuous light-gray dimming; X3 action labels align left rather than center. X3 also spans 528×792 rather than the 480×800 specimen. |
| `series-incomplete-notice` | Differs | Shared Series chrome uses black rules instead of CSS gray; search/battery icon rendering differs. Modal backdrop is a 1-bit stipple rather than continuous light-gray dimming; X3 action labels align left rather than center. X3 also spans 528×792 rather than the 480×800 specimen. |
| `series-unavailable` | Differs | Shared Series chrome uses black rules instead of CSS gray; search/battery icon rendering differs. Modal backdrop is a 1-bit stipple rather than continuous light-gray dimming; X3 action labels align left rather than center. X3 also spans 528×792 rather than the 480×800 specimen. |
| `series-no-eligible` | Differs | Shared Series chrome uses black rules instead of CSS gray; search/battery icon rendering differs. Modal backdrop is a 1-bit stipple rather than continuous light-gray dimming; X3 action labels align left rather than center. X3 also spans 528×792 rather than the 480×800 specimen. |
| `series-queue` | Differs | Shared Series chrome uses black rules instead of CSS gray; search/battery icon rendering differs. Modal backdrop is a 1-bit stipple rather than continuous light-gray dimming; X3 action labels align left rather than center. X3 also spans 528×792 rather than the 480×800 specimen. |
| `series-paused` | Differs | Shared Series chrome uses black rules instead of CSS gray; search/battery icon rendering differs. Modal backdrop is a 1-bit stipple rather than continuous light-gray dimming; X3 action labels align left rather than center. X3 also spans 528×792 rather than the 480×800 specimen. |
| `series-auth` | Differs | Shared Series chrome uses black rules instead of CSS gray; search/battery icon rendering differs. Modal backdrop is a 1-bit stipple rather than continuous light-gray dimming; X3 action labels align left rather than center. X3 also spans 528×792 rather than the 480×800 specimen. |
| `series-resume` | Differs | Shared Series chrome uses black rules instead of CSS gray; search/battery icon rendering differs. Modal backdrop is a 1-bit stipple rather than continuous light-gray dimming; X3 action labels align left rather than center. X3 also spans 528×792 rather than the 480×800 specimen. |
| `series-file-error` | Differs | Shared Series chrome uses black rules instead of CSS gray; search/battery icon rendering differs. Modal backdrop is a 1-bit stipple rather than continuous light-gray dimming; X3 action labels align left rather than center. X3 also spans 528×792 rather than the 480×800 specimen. |
| `series-row-canceled` | Differs | Shared Series chrome uses black rules instead of CSS gray; search/battery icon rendering differs. Modal backdrop is a 1-bit stipple rather than continuous light-gray dimming; X3 action labels align left rather than center. Canceled items retain outlined choice rows; specimen uses plain canceled rows. X3 also spans 528×792 rather than the 480×800 specimen. |
| `series-canceled` | Differs | Shared Series chrome uses black rules instead of CSS gray; search/battery icon rendering differs. Modal backdrop is a 1-bit stipple rather than continuous light-gray dimming; X3 action labels align left rather than center. Canceled items retain outlined choice rows; specimen uses plain canceled rows. X3 also spans 528×792 rather than the 480×800 specimen. |
| `series-complete` | Differs | Shared Series chrome uses black rules instead of CSS gray; search/battery icon rendering differs. Modal backdrop is a 1-bit stipple rather than continuous light-gray dimming; X3 action labels align left rather than center. X3 also spans 528×792 rather than the 480×800 specimen. |


## Acceptance-rule corrections (2026-11-30)

Reviewed against `~/booksync-review/acceptance.md`: X3 proportional reflow, thin
black rules/borders, font face/glyph shapes and offsets up to 4px are accepted.
The earlier 0/62 verdict above used a stricter rule and is superseded.

Icon sources are the pinned Orbify SVG paths in `assets/booksync-icons`, with
a manifest and reproducible Playwright raster generator. Synthetic cover
fixtures now retain packed two-bit levels rather than Floyd–Steinberg dots.
Series reads BookSync's grayscale cover interface into its existing foreground
workspace: three 48×72 two-bit thumbnails add 1,296 bytes there, avoiding any
new allocation or framebuffer. Modal rendering reuses the current BW mask in
place to upload lightest-gray ink in each native plane. Unsupported panels
retain a fine 1/16 pattern. Modal shadows and the extra Preview scrollbar are
removed. No plugin-specific calls or SDK pin changes are introduced.

Count starts on Cancel on button devices. Confirm cancels until a number is
edited; editing moves focus to Review. Touch actions retain their own targets.
Maintainer hardware follow-up (not performed): Library dashboard/error, grouped
Series markers, download-dialog corners/dimming and Count Cancel/Review focus
on X3/Classic; repeat all modal actions by touch on Pro and confirm plain
canceled queue rows. No cache reset is needed.
