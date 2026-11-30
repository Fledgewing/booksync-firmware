# 0.12 Library and Series parity (F36a / F36c)

Base: `origin/main` = `06e66e2fd`. Approved source: Orbify
`origin/feature/0.12.1:docs/design/booksync-firmware/f36{a-library,c-series}.html`.
All 30 F36a and 32 F36c articles were read before building; the initial gap
table was committed as `59bbd7dd3` before any build or implementation.
**60 presentation matches; 2 conflicting-spec blockers.** A match means the
production renderer presents the normalized Library fixture with the approved
content, controls and layout within device-safe bounds. It does not assert that
the live provider publishes every fixture value, or grant maintainer approval.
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
| `library` | `src/booksync/system/CatalogScreen.cpp:358` | matches (normalized fixture; capture approval pending) | X4 Pro: touch. X3: text-only covers, Prev/Next focus, Select and Back. |
| `library-browse` | `src/booksync/system/CatalogScreen.cpp:608` | matches (normalized fixture; capture approval pending) | X4 Pro: touch. X3: text-only covers, Prev/Next focus, Select and Back. |
| `library-offline` | `src/booksync/system/CatalogScreen.cpp:358` | matches (normalized fixture; capture approval pending) | X4 Pro: touch. X3: text-only covers, Prev/Next focus, Select and Back. |
| `library-missing` | `src/booksync/system/CatalogScreen.cpp:358` | matches (normalized fixture; capture approval pending) | X4 Pro: touch. X3: text-only covers, Prev/Next focus, Select and Back. |
| `library-loading` | `src/booksync/system/CatalogScreen.cpp:358` | matches (normalized fixture; capture approval pending) | X4 Pro: touch. X3: text-only covers, Prev/Next focus, Select and Back. |
| `library-error` | `src/booksync/system/CatalogScreen.cpp:358` | matches (normalized fixture; capture approval pending) | X4 Pro: touch. X3: text-only covers, Prev/Next focus, Select and Back. |
| `authors` | `src/booksync/system/CatalogScreen.cpp:608` | matches (normalized fixture; capture approval pending) | X4 Pro: touch. X3: text-only covers, Prev/Next focus, Select and Back. |
| `series-groups` | `src/booksync/system/CatalogScreen.cpp:486` | blocked: F36a grouped-list design conflicts with F36c cover-card entry; decision 1 | X4 Pro: touch. X3: text-only covers, Prev/Next focus, Select and Back. |
| `on-card` | `src/booksync/system/CatalogScreen.cpp:608` | matches (normalized fixture; capture approval pending) | X4 Pro: touch. X3: text-only covers, Prev/Next focus, Select and Back. |
| `lists` | `src/booksync/system/CatalogScreen.cpp:608` | matches (normalized fixture; capture approval pending) | X4 Pro: touch. X3: text-only covers, Prev/Next focus, Select and Back. |
| `scope` | `src/booksync/system/CatalogScreen.cpp:608` | matches (normalized fixture; capture approval pending) | X4 Pro: touch. X3: text-only covers, Prev/Next focus, Select and Back. Page count follows published total and actual five-row capacity; mockup sample arithmetic is illustrative. |
| `list-page` | `src/booksync/system/CatalogScreen.cpp:608` | matches (normalized fixture; capture approval pending) | X4 Pro: touch. X3: text-only covers, Prev/Next focus, Select and Back. Page count follows published total and actual five-row capacity; mockup sample arithmetic is illustrative. |
| `list-back` | `src/booksync/system/CatalogScreen.cpp:608` | matches (normalized fixture; capture approval pending) | X4 Pro: touch. X3: text-only covers, Prev/Next focus, Select and Back. Page count follows published total and actual five-row capacity; mockup sample arithmetic is illustrative. |
| `list-empty` | `src/booksync/system/CatalogScreen.cpp:608` | matches (normalized fixture; capture approval pending) | X4 Pro: touch. X3: text-only covers, Prev/Next focus, Select and Back. |
| `list-missing` | `src/booksync/system/CatalogScreen.cpp:608` | matches (normalized fixture; capture approval pending) | X4 Pro: touch. X3: text-only covers, Prev/Next focus, Select and Back. |
| `list-incomplete` | `src/booksync/system/CatalogScreen.cpp:486` | blocked: F36a grouped-list design conflicts with F36c cover-card entry; decision 1 | X4 Pro: touch. X3: text-only covers, Prev/Next focus, Select and Back. |
| `list-error` | `src/booksync/system/CatalogScreen.cpp:608` | matches (normalized fixture; capture approval pending) | X4 Pro: touch. X3: text-only covers, Prev/Next focus, Select and Back. |
| `lists-unsupported` | `src/booksync/system/CatalogScreen.cpp:608` | matches (normalized fixture; capture approval pending) | X4 Pro: touch. X3: text-only covers, Prev/Next focus, Select and Back. |
| `download-options` | `src/booksync/system/CatalogScreen.cpp:803` | matches (normalized fixture; capture approval pending) | X4 Pro: touch. X3: text-only covers, Prev/Next focus, Select and Back. |
| `download-offline` | `src/booksync/system/CatalogScreen.cpp:803` | matches (normalized fixture; capture approval pending) | X4 Pro: touch. X3: text-only covers, Prev/Next focus, Select and Back. |
| `download-preparing` | `src/booksync/system/CatalogScreen.cpp:608` | matches (normalized fixture; capture approval pending) | X4 Pro: touch. X3: text-only covers, Prev/Next focus, Select and Back. |
| `download-progress` | `src/booksync/system/CatalogScreen.cpp:803` | matches (normalized fixture; capture approval pending) | X4 Pro: touch. X3: text-only covers, Prev/Next focus, Select and Back. |
| `download-unknown` | `src/booksync/system/CatalogScreen.cpp:803` | matches (normalized fixture; capture approval pending) | X4 Pro: touch. X3: text-only covers, Prev/Next focus, Select and Back. |
| `download-failed` | `src/booksync/system/CatalogScreen.cpp:803` | matches (normalized fixture; capture approval pending) | X4 Pro: touch. X3: text-only covers, Prev/Next focus, Select and Back. |
| `download-canceled` | `src/booksync/system/CatalogScreen.cpp:803` | matches (normalized fixture; capture approval pending) | X4 Pro: touch. X3: text-only covers, Prev/Next focus, Select and Back. |
| `download-unsupported` | `src/booksync/system/CatalogScreen.cpp:608` | matches (normalized fixture; capture approval pending) | X4 Pro: touch. X3: text-only covers, Prev/Next focus, Select and Back. |
| `download-login` | `src/booksync/system/CatalogScreen.cpp:803` | matches (normalized fixture; capture approval pending) | X4 Pro: touch. X3: text-only covers, Prev/Next focus, Select and Back. |
| `download-space` | `src/booksync/system/CatalogScreen.cpp:608` | matches (normalized fixture; capture approval pending) | X4 Pro: touch. X3: text-only covers, Prev/Next focus, Select and Back. |
| `download-access` | `src/booksync/system/CatalogScreen.cpp:608` | matches (normalized fixture; capture approval pending) | X4 Pro: touch. X3: text-only covers, Prev/Next focus, Select and Back. |
| `list-saved` | `src/booksync/system/CatalogScreen.cpp:608` | matches (normalized fixture; capture approval pending) | X4 Pro: touch. X3: text-only covers, Prev/Next focus, Select and Back. |
| `series-group-context` | `src/booksync/system/CatalogScreen.cpp:486` | matches (normalized fixture; capture approval pending) | X4 Pro: touch. X3: text-only covers, Prev/Next focus, Select and Back. |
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

## Decisions required before acceptance

1. **Conflicting Series entry designs.** F36a `series-groups` and
   `list-incomplete` specify three compact groups, filtering/removing grouping,
   and a “Not in a series” group. F36c `series-group-context` specifies two
   four-cover cards at the same entry. The merged #74 implementation routes
   every Series group location through the latter (`Catalog.h:62`,
   `CatalogScreen.cpp:1135`). Maintainer must choose precedence or approve
   distinct entry routes. This PR retains the existing F36c route while the
   decision is pending; it does not call those two F36a states matched.
2. **Ready presentation is not live provider proof.** The native facade
   (`src/booksync/services/Library.cpp:343`) publishes local-file counts and,
   when selected, the saved remote book total. It does not currently populate
   `CatalogSummary` author/series/collection/linked totals. Saved query metadata
   explicitly declines complete series coverage
   (`src/booksync/services/Queries.cpp:603`), and the native file index cannot
   substitute for server membership. The supplied photo is a real missing-data
   state, not proof of an empty library. Maintainer must decide the source
   completeness contract for those totals and whether partial coverage should
   have a separately approved label. No fabricated counts, books, source names,
   credentials, or direct BookOrbit calls are added to the production UI.
3. **Capture approval remains pending.** Review the external mockup/before/after
   gallery before merging. The two supplemental empty/count cases also need
   review; they reuse the approved translated empty-state wording. Simulator
   geometry and builds cannot grant maintainer visual approval.

## Changes and hardware verification

The existing Library and Series owners are reused. A complete zero-row shelf
now draws `No books here yet.`; unavailable collection metadata no longer prints
`0 collections`. Saved-list rows use the mockup’s small rounded corners. Series
Review/Start actions stay outlined; invalid count submissions retain the ordinary
Review action and stay in the editor. File/queue choices use compact rounded
rectangles, and page error/Retry spacing follows F36c. The F36c status strip now shows known clock/battery values through the existing
Library interface. Each foreground activity caches at most eight bytes so paint
never reads the provider; unknown values leave the strip blank. There are no new
runtime allocations, persistent fields, network calls or second framebuffers.

Maintainer-only hardware follow-up (agents have not touched any device): on
X4 Pro open Library with a saved catalog, then Authors, On card, saved lists and
Series. Check rows, count subtitles, chooser corners and outlined Review/Start;
Back must restore the originating list/page/focus. With a complete zero-result
source, shelves show real empty text; missing data retains the approved Retry
state. On X3 repeat with Prev/Next, Select and Back, checking text-only shelves
and readable focus. Leave an active download via Back and confirm it cannot
later auto-open over another screen. No EPUB cache reset is needed.

## Validation and capture receipts

Runtime implementation tested: `3f5181b306c1a8b78848cc908240b1606c52b708`.
The final commit after that only records documentation and reusable build guidance.
Native captures were refreshed from a clean checkout of the same runtime commit
at `/tmp/parlib-native-validation`, avoiding concurrent font generation with the
firmware build. The original requested worktree owns all implementation commits.

- 84 Library controller/entry cases, 25 Series UI cases and 19 Series flow cases
  pass (128 focused host cases); all ten Library geometry guard cases pass.
- On X4 Pro and X3, all 32 Library cases and all 31 Series states plus the grouped
  Library context pass. Back runs through production input for every Library and
  Series state, including entry/Back to the parent. Known status labels and their
  removal when values become unknown are checked. Paint reads no Library values.
- Text geometry, clipping, capsule/table-row raster checks, outlined-action
  emphasis, footer labels and the former-spacing negative probe pass.

| Build | Image bytes | Free slot bytes | Required reserve | Static application RAM |
| --- | ---: | ---: | ---: | ---: |
| X4 Pro | 6,209,760 | 343,840 | 131,072 | 153,704 |
| default / X3 C3 | 6,405,056 | 148,544 | 131,072 | 92,444 |

Static application RAM is linked data/BSS; these are not physical heap,
max-allocation-block or task-watermark measurements. No device was accessed.
The isolated C3 build needed the Pioarduino linker-path parsing repair documented
in `.claude/CONTEXT.md`: only the leading `-L` flag is stripped, preserving `-LIB`
in the requested paths. The configured 6.1.19 CLI / SCons 4.8.1 pair was used.
No firmware flags or SDK gitlinks were changed for that toolchain repair.

External capture index (62 approved rows, each with mockup / before / after,
plus 62 exported PNG pairs and two supplemental Library cases):

`/private/tmp/claude-501/-Users-temporalis/c9178628-fdf5-46d3-a4c3-904de2daad4d/scratchpad/fx/X4-012-UI/captures/par-LIB/index.html`

The index links all images locally. `manifest.json` records PNG hashes;
`provenance.json` records runtime source and simulator program hashes. Geometry,
known/unknown status proof, build/size receipts, host logs and X3 PNGs are under
`evidence/`. Before captures use base runtime sources, with only the initial gap
document committed. All evidence remains outside the repository.
