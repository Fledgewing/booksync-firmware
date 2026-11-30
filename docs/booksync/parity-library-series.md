# 0.12 Library and Series parity (F36a / F36c)

Base: `origin/main` = `06e66e2fd`. Approved source: Orbify
`origin/feature/0.12.1:docs/design/booksync-firmware/f36{a-library,c-series}.html`.
All 30 F36a and 32 F36c articles were read before building; the initial gap
table was committed as `59bbd7dd3` before any build or implementation.
**60 presentation matches; 2 F36a states superseded by F36c.** A match means the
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
| `library` | `src/booksync/system/CatalogScreen.cpp:420` | matches (layout; live-provider after shot; capture approval pending) | X4 Pro: touch. X3: text-only covers, Prev/Next focus, Select and Back. |
| `library-browse` | `src/booksync/system/CatalogScreen.cpp:684` | matches (normalized fixture; capture approval pending) | X4 Pro: touch. X3: text-only covers, Prev/Next focus, Select and Back. |
| `library-offline` | `src/booksync/system/CatalogScreen.cpp:420` | matches (normalized fixture; capture approval pending) | X4 Pro: touch. X3: text-only covers, Prev/Next focus, Select and Back. |
| `library-missing` | `src/booksync/system/CatalogScreen.cpp:420` | matches (normalized fixture; capture approval pending) | X4 Pro: touch. X3: text-only covers, Prev/Next focus, Select and Back. |
| `library-loading` | `src/booksync/system/CatalogScreen.cpp:420` | matches (normalized fixture; capture approval pending) | X4 Pro: touch. X3: text-only covers, Prev/Next focus, Select and Back. |
| `library-error` | `src/booksync/system/CatalogScreen.cpp:420` | matches (normalized fixture; capture approval pending) | X4 Pro: touch. X3: text-only covers, Prev/Next focus, Select and Back. |
| `authors` | `src/booksync/system/CatalogScreen.cpp:684` | matches (layout; live-provider after shot; capture approval pending) | X4 Pro: touch. X3: text-only covers, Prev/Next focus, Select and Back. |
| `series-groups` | `src/booksync/system/CatalogScreen.cpp:548` | superseded by F36c (coordinator decision on PR #117; retain two cover-card entry) | X4 Pro: touch. X3: text-only covers, Prev/Next focus, Select and Back. |
| `on-card` | `src/booksync/system/CatalogScreen.cpp:684` | matches (layout; live-provider after shot; capture approval pending) | X4 Pro: touch. X3: text-only covers, Prev/Next focus, Select and Back. |
| `lists` | `src/booksync/system/CatalogScreen.cpp:684` | matches (normalized fixture; capture approval pending) | X4 Pro: touch. X3: text-only covers, Prev/Next focus, Select and Back. |
| `scope` | `src/booksync/system/CatalogScreen.cpp:684` | matches (normalized fixture; capture approval pending) | X4 Pro: touch. X3: text-only covers, Prev/Next focus, Select and Back. Page count follows published total and actual five-row capacity; mockup sample arithmetic is illustrative. |
| `list-page` | `src/booksync/system/CatalogScreen.cpp:684` | matches (normalized fixture; capture approval pending) | X4 Pro: touch. X3: text-only covers, Prev/Next focus, Select and Back. Page count follows published total and actual five-row capacity; mockup sample arithmetic is illustrative. |
| `list-back` | `src/booksync/system/CatalogScreen.cpp:684` | matches (normalized fixture; capture approval pending) | X4 Pro: touch. X3: text-only covers, Prev/Next focus, Select and Back. Page count follows published total and actual five-row capacity; mockup sample arithmetic is illustrative. |
| `list-empty` | `src/booksync/system/CatalogScreen.cpp:684` | matches (normalized fixture; capture approval pending) | X4 Pro: touch. X3: text-only covers, Prev/Next focus, Select and Back. |
| `list-missing` | `src/booksync/system/CatalogScreen.cpp:684` | matches (normalized fixture; capture approval pending) | X4 Pro: touch. X3: text-only covers, Prev/Next focus, Select and Back. |
| `list-incomplete` | `src/booksync/system/CatalogScreen.cpp:548` | superseded by F36c (coordinator decision on PR #117; retain two cover-card entry) | X4 Pro: touch. X3: text-only covers, Prev/Next focus, Select and Back. |
| `list-error` | `src/booksync/system/CatalogScreen.cpp:684` | matches (normalized fixture; capture approval pending) | X4 Pro: touch. X3: text-only covers, Prev/Next focus, Select and Back. |
| `lists-unsupported` | `src/booksync/system/CatalogScreen.cpp:684` | matches (normalized fixture; capture approval pending) | X4 Pro: touch. X3: text-only covers, Prev/Next focus, Select and Back. |
| `download-options` | `src/booksync/system/CatalogScreen.cpp:879` | matches (normalized fixture; capture approval pending) | X4 Pro: touch. X3: text-only covers, Prev/Next focus, Select and Back. |
| `download-offline` | `src/booksync/system/CatalogScreen.cpp:879` | matches (normalized fixture; capture approval pending) | X4 Pro: touch. X3: text-only covers, Prev/Next focus, Select and Back. |
| `download-preparing` | `src/booksync/system/CatalogScreen.cpp:684` | matches (normalized fixture; capture approval pending) | X4 Pro: touch. X3: text-only covers, Prev/Next focus, Select and Back. |
| `download-progress` | `src/booksync/system/CatalogScreen.cpp:879` | matches (normalized fixture; capture approval pending) | X4 Pro: touch. X3: text-only covers, Prev/Next focus, Select and Back. |
| `download-unknown` | `src/booksync/system/CatalogScreen.cpp:879` | matches (normalized fixture; capture approval pending) | X4 Pro: touch. X3: text-only covers, Prev/Next focus, Select and Back. |
| `download-failed` | `src/booksync/system/CatalogScreen.cpp:879` | matches (normalized fixture; capture approval pending) | X4 Pro: touch. X3: text-only covers, Prev/Next focus, Select and Back. |
| `download-canceled` | `src/booksync/system/CatalogScreen.cpp:879` | matches (normalized fixture; capture approval pending) | X4 Pro: touch. X3: text-only covers, Prev/Next focus, Select and Back. |
| `download-unsupported` | `src/booksync/system/CatalogScreen.cpp:684` | matches (normalized fixture; capture approval pending) | X4 Pro: touch. X3: text-only covers, Prev/Next focus, Select and Back. |
| `download-login` | `src/booksync/system/CatalogScreen.cpp:879` | matches (normalized fixture; capture approval pending) | X4 Pro: touch. X3: text-only covers, Prev/Next focus, Select and Back. |
| `download-space` | `src/booksync/system/CatalogScreen.cpp:684` | matches (normalized fixture; capture approval pending) | X4 Pro: touch. X3: text-only covers, Prev/Next focus, Select and Back. |
| `download-access` | `src/booksync/system/CatalogScreen.cpp:684` | matches (normalized fixture; capture approval pending) | X4 Pro: touch. X3: text-only covers, Prev/Next focus, Select and Back. |
| `list-saved` | `src/booksync/system/CatalogScreen.cpp:684` | matches (normalized fixture; capture approval pending) | X4 Pro: touch. X3: text-only covers, Prev/Next focus, Select and Back. |
| `series-group-context` | `src/booksync/system/CatalogScreen.cpp:548` | matches (layout; live-provider after shot; capture approval pending) | X4 Pro: touch. X3: text-only covers, Prev/Next focus, Select and Back. |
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
| `series-no-eligible` | `src/booksync/system/SeriesScreen.cpp:711` | matches (normalized fixture; capture approval pending) | X4 Pro: touch. X3: text-only covers, Prev/Next focus, Select and Back. |
| `series-queue` | `src/booksync/system/SeriesScreen.cpp:711` | matches (normalized fixture; capture approval pending) | X4 Pro: touch. X3: text-only covers, Prev/Next focus, Select and Back. |
| `series-paused` | `src/booksync/system/SeriesScreen.cpp:711` | matches (normalized fixture; capture approval pending) | X4 Pro: touch. X3: text-only covers, Prev/Next focus, Select and Back. |
| `series-auth` | `src/booksync/system/SeriesScreen.cpp:711` | matches (normalized fixture; capture approval pending) | X4 Pro: touch. X3: text-only covers, Prev/Next focus, Select and Back. |
| `series-resume` | `src/booksync/system/SeriesScreen.cpp:711` | matches (normalized fixture; capture approval pending) | X4 Pro: touch. X3: text-only covers, Prev/Next focus, Select and Back. |
| `series-file-error` | `src/booksync/system/SeriesScreen.cpp:711` | matches (normalized fixture; capture approval pending) | X4 Pro: touch. X3: text-only covers, Prev/Next focus, Select and Back. |
| `series-row-canceled` | `src/booksync/system/SeriesScreen.cpp:711` | matches (normalized fixture; capture approval pending) | X4 Pro: touch. X3: text-only covers, Prev/Next focus, Select and Back. |
| `series-canceled` | `src/booksync/system/SeriesScreen.cpp:711` | matches (normalized fixture; capture approval pending) | X4 Pro: touch. X3: text-only covers, Prev/Next focus, Select and Back. |
| `series-complete` | `src/booksync/system/SeriesScreen.cpp:711` | matches (normalized fixture; capture approval pending) | X4 Pro: touch. X3: text-only covers, Prev/Next focus, Select and Back. |

## Coordinator decisions and acceptance

1. **Resolved: Series entry precedence.** Coordinator decision on PR #117:
   F36c (11-28 00:19) supersedes the F36a compact groups and incomplete list.
   Keep the existing F36c route; the two earlier rows are explicitly superseded.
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
| Cached covers / titled placeholders | `src/booksync/services/Library.cpp:53`; `src/booksync/system/CatalogScreen.cpp:328` | matches: X4 Pro/Classic load existing native thumbnail/cover BMP caches through Library, using independently verified local paths. Missing cache draws wrapped serif titles with plain, sparse hatch, solid or inset-border styles. Live scenarios seed native BMPs from the EPUB's actual embedded PNG and prove retrieval; separate missing-cache captures prove all four styles. X3 retains approved text-only shelves. |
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

## Validation and capture receipts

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

| Build | Image bytes | Free slot bytes | Required reserve | Static application RAM |
| --- | ---: | ---: | ---: | ---: |
| X4 Pro | 6,218,400 | 335,200 | 131,072 | 153,720 |
| default / X3 C3 | 6,411,552 | 142,048 | 131,072 | 92,444 |

Static application RAM is linked data/BSS; these are not physical heap,
max-allocation-block or task-watermark measurements. No device was accessed.
The isolated C3 build needed the Pioarduino linker-path parsing repair documented
in `.claude/CONTEXT.md`: only the leading `-L` flag is stripped, preserving `-LIB`
in the requested paths. The configured 6.1.19 CLI / SCons 4.8.1 pair was used.
No firmware flags or SDK gitlinks were changed for that toolchain repair.

External capture index (62 approved rows, each with mockup / before / after,
plus 62 exported PNG pairs, five live shots per device profile, placeholder cover proofs and Round 2/3 comparisons):

`/private/tmp/claude-501/-Users-temporalis/c9178628-fdf5-46d3-a4c3-904de2daad4d/scratchpad/fx/X4-012-UI/captures/par-LIB/index.html`

The index links all images locally. `manifest.json` records PNG hashes;
`provenance.json` records runtime source and simulator program hashes. Geometry,
known/unknown status proof, build/size receipts, host logs and X3 PNGs are under
`evidence/`. Four approved after rows now use the live provider, plus a supplemental live All books capture; remaining state variants use
normalized fixtures. Before captures use base runtime sources, with only the initial gap
document committed. All evidence remains outside the repository.
