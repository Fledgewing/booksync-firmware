# 0.12 Library and Series parity (F36a / F36c)

Base: `origin/main` = `06e66e2fd`. Approved source: Orbify
`origin/feature/0.12.1:docs/design/booksync-firmware/f36{a-library,c-series}.html`.
All 30 F36a and 32 F36c articles were read before building. Captures and
maintainer approval remain required; automated geometry checks are not approval.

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

## Gap table (initial source audit, before builds)

| Mockup id | Production drawing owner | Verdict | Device notes |
| --- | --- | --- | --- |
| `library` | `src/booksync/system/CatalogScreen.cpp:361` | differs: visual audit/captures pending; existing production renderer and fixture cover this state | X4 Pro: touch; compare approved crop. X3: Text-only covers; physical focus and Back. |
| `library-browse` | `src/booksync/system/CatalogScreen.cpp:608` | differs: visual audit/captures pending; existing production renderer and fixture cover this state | X4 Pro: touch; compare approved crop. X3: Text-only covers; physical focus and Back. |
| `library-offline` | `src/booksync/system/CatalogScreen.cpp:361` | differs: visual audit/captures pending; existing production renderer and fixture cover this state | X4 Pro: touch; compare approved crop. X3: Text-only covers; physical focus and Back. |
| `library-missing` | `src/booksync/system/CatalogScreen.cpp:361` | differs: visual audit/captures pending; existing production renderer and fixture cover this state | X4 Pro: touch; compare approved crop. X3: Text-only covers; physical focus and Back. |
| `library-loading` | `src/booksync/system/CatalogScreen.cpp:361` | differs: visual audit/captures pending; existing production renderer and fixture cover this state | X4 Pro: touch; compare approved crop. X3: Text-only covers; physical focus and Back. |
| `library-error` | `src/booksync/system/CatalogScreen.cpp:361` | differs: visual audit/captures pending; existing production renderer and fixture cover this state | X4 Pro: touch; compare approved crop. X3: Text-only covers; physical focus and Back. |
| `authors` | `src/booksync/system/CatalogScreen.cpp:608` | differs: visual audit/captures pending; existing production renderer and fixture cover this state | X4 Pro: touch; compare approved crop. X3: Text-only covers; physical focus and Back. |
| `series-groups` | `src/booksync/system/CatalogScreen.cpp:608` | differs: routes through the F36c cover-group context instead of the F36a grouped book list | X4 Pro: touch; compare approved crop. X3: Text-only covers; physical focus and Back. |
| `on-card` | `src/booksync/system/CatalogScreen.cpp:608` | differs: visual audit/captures pending; existing production renderer and fixture cover this state | X4 Pro: touch; compare approved crop. X3: Text-only covers; physical focus and Back. |
| `lists` | `src/booksync/system/CatalogScreen.cpp:608` | differs: visual audit/captures pending; existing production renderer and fixture cover this state | X4 Pro: touch; compare approved crop. X3: Text-only covers; physical focus and Back. |
| `scope` | `src/booksync/system/CatalogScreen.cpp:608` | differs: visual audit/captures pending; existing production renderer and fixture cover this state | X4 Pro: touch; compare approved crop. X3: Text-only covers; physical focus and Back. |
| `list-page` | `src/booksync/system/CatalogScreen.cpp:608` | differs: visual audit/captures pending; existing production renderer and fixture cover this state | X4 Pro: touch; compare approved crop. X3: Text-only covers; physical focus and Back. |
| `list-back` | `src/booksync/system/CatalogScreen.cpp:608` | differs: visual audit/captures pending; existing production renderer and fixture cover this state | X4 Pro: touch; compare approved crop. X3: Text-only covers; physical focus and Back. |
| `list-empty` | `src/booksync/system/CatalogScreen.cpp:608` | differs: visual audit/captures pending; existing production renderer and fixture cover this state | X4 Pro: touch; compare approved crop. X3: Text-only covers; physical focus and Back. |
| `list-missing` | `src/booksync/system/CatalogScreen.cpp:608` | differs: visual audit/captures pending; existing production renderer and fixture cover this state | X4 Pro: touch; compare approved crop. X3: Text-only covers; physical focus and Back. |
| `list-incomplete` | `src/booksync/system/CatalogScreen.cpp:608` | differs: visual audit/captures pending; existing production renderer and fixture cover this state | X4 Pro: touch; compare approved crop. X3: Text-only covers; physical focus and Back. |
| `list-error` | `src/booksync/system/CatalogScreen.cpp:608` | differs: visual audit/captures pending; existing production renderer and fixture cover this state | X4 Pro: touch; compare approved crop. X3: Text-only covers; physical focus and Back. |
| `lists-unsupported` | `src/booksync/system/CatalogScreen.cpp:608` | differs: visual audit/captures pending; existing production renderer and fixture cover this state | X4 Pro: touch; compare approved crop. X3: Text-only covers; physical focus and Back. |
| `download-options` | `src/booksync/system/CatalogScreen.cpp:803` | differs: visual audit/captures pending; existing production renderer and fixture cover this state | X4 Pro: touch; compare approved crop. X3: Text-only covers; physical focus and Back. |
| `download-offline` | `src/booksync/system/CatalogScreen.cpp:803` | differs: visual audit/captures pending; existing production renderer and fixture cover this state | X4 Pro: touch; compare approved crop. X3: Text-only covers; physical focus and Back. |
| `download-preparing` | `src/booksync/system/CatalogScreen.cpp:608` | differs: visual audit/captures pending; existing production renderer and fixture cover this state | X4 Pro: touch; compare approved crop. X3: Text-only covers; physical focus and Back. |
| `download-progress` | `src/booksync/system/CatalogScreen.cpp:803` | differs: visual audit/captures pending; existing production renderer and fixture cover this state | X4 Pro: touch; compare approved crop. X3: Text-only covers; physical focus and Back. |
| `download-unknown` | `src/booksync/system/CatalogScreen.cpp:803` | differs: visual audit/captures pending; existing production renderer and fixture cover this state | X4 Pro: touch; compare approved crop. X3: Text-only covers; physical focus and Back. |
| `download-failed` | `src/booksync/system/CatalogScreen.cpp:803` | differs: visual audit/captures pending; existing production renderer and fixture cover this state | X4 Pro: touch; compare approved crop. X3: Text-only covers; physical focus and Back. |
| `download-canceled` | `src/booksync/system/CatalogScreen.cpp:803` | differs: visual audit/captures pending; existing production renderer and fixture cover this state | X4 Pro: touch; compare approved crop. X3: Text-only covers; physical focus and Back. |
| `download-unsupported` | `src/booksync/system/CatalogScreen.cpp:608` | differs: visual audit/captures pending; existing production renderer and fixture cover this state | X4 Pro: touch; compare approved crop. X3: Text-only covers; physical focus and Back. |
| `download-login` | `src/booksync/system/CatalogScreen.cpp:803` | differs: visual audit/captures pending; existing production renderer and fixture cover this state | X4 Pro: touch; compare approved crop. X3: Text-only covers; physical focus and Back. |
| `download-space` | `src/booksync/system/CatalogScreen.cpp:608` | differs: visual audit/captures pending; existing production renderer and fixture cover this state | X4 Pro: touch; compare approved crop. X3: Text-only covers; physical focus and Back. |
| `download-access` | `src/booksync/system/CatalogScreen.cpp:608` | differs: visual audit/captures pending; existing production renderer and fixture cover this state | X4 Pro: touch; compare approved crop. X3: Text-only covers; physical focus and Back. |
| `list-saved` | `src/booksync/system/CatalogScreen.cpp:608` | differs: visual audit/captures pending; existing production renderer and fixture cover this state | X4 Pro: touch; compare approved crop. X3: Text-only covers; physical focus and Back. |
| `series-group-context` | `src/booksync/system/CatalogScreen.cpp:487` | differs: visual audit/captures pending; existing production renderer and fixture cover this state | X4 Pro: touch; compare approved crop. X3: Text-only covers; physical focus and Back. |
| `series-ready` | `src/booksync/system/SeriesScreen.cpp:438` | differs: visual audit/captures pending; existing production renderer and fixture cover this state | X4 Pro: touch; compare approved crop. X3: Text-only covers; physical focus and Back. |
| `series-offline` | `src/booksync/system/SeriesScreen.cpp:438` | differs: visual audit/captures pending; existing production renderer and fixture cover this state | X4 Pro: touch; compare approved crop. X3: Text-only covers; physical focus and Back. |
| `series-incomplete` | `src/booksync/system/SeriesScreen.cpp:438` | differs: visual audit/captures pending; existing production renderer and fixture cover this state | X4 Pro: touch; compare approved crop. X3: Text-only covers; physical focus and Back. |
| `series-saved` | `src/booksync/system/SeriesScreen.cpp:438` | differs: visual audit/captures pending; existing production renderer and fixture cover this state | X4 Pro: touch; compare approved crop. X3: Text-only covers; physical focus and Back. |
| `series-unknown` | `src/booksync/system/SeriesScreen.cpp:438` | differs: visual audit/captures pending; existing production renderer and fixture cover this state | X4 Pro: touch; compare approved crop. X3: Text-only covers; physical focus and Back. |
| `series-loading` | `src/booksync/system/SeriesScreen.cpp:438` | differs: visual audit/captures pending; existing production renderer and fixture cover this state | X4 Pro: touch; compare approved crop. X3: Text-only covers; physical focus and Back. |
| `series-not-saved` | `src/booksync/system/SeriesScreen.cpp:438` | differs: visual audit/captures pending; existing production renderer and fixture cover this state | X4 Pro: touch; compare approved crop. X3: Text-only covers; physical focus and Back. |
| `series-empty` | `src/booksync/system/SeriesScreen.cpp:438` | differs: visual audit/captures pending; existing production renderer and fixture cover this state | X4 Pro: touch; compare approved crop. X3: Text-only covers; physical focus and Back. |
| `series-error` | `src/booksync/system/SeriesScreen.cpp:438` | differs: visual audit/captures pending; existing production renderer and fixture cover this state | X4 Pro: touch; compare approved crop. X3: Text-only covers; physical focus and Back. |
| `series-preview` | `src/booksync/system/SeriesScreen.cpp:709` | differs: visual audit/captures pending; existing production renderer and fixture cover this state | X4 Pro: touch; compare approved crop. X3: Text-only covers; physical focus and Back. |
| `series-offline-preview` | `src/booksync/system/SeriesScreen.cpp:709` | differs: visual audit/captures pending; existing production renderer and fixture cover this state | X4 Pro: touch; compare approved crop. X3: Text-only covers; physical focus and Back. |
| `series-gap` | `src/booksync/system/SeriesScreen.cpp:709` | differs: visual audit/captures pending; existing production renderer and fixture cover this state | X4 Pro: touch; compare approved crop. X3: Text-only covers; physical focus and Back. |
| `series-preview-ten` | `src/booksync/system/SeriesScreen.cpp:709` | differs: visual audit/captures pending; existing production renderer and fixture cover this state | X4 Pro: touch; compare approved crop. X3: Text-only covers; physical focus and Back. |
| `series-count` | `src/booksync/system/SeriesScreen.cpp:709` | differs: visual audit/captures pending; existing production renderer and fixture cover this state | X4 Pro: touch; compare approved crop. X3: Text-only covers; physical focus and Back. |
| `series-count-invalid` | `src/booksync/system/SeriesScreen.cpp:709` | differs: visual audit/captures pending; existing production renderer and fixture cover this state | X4 Pro: touch; compare approved crop. X3: Text-only covers; physical focus and Back. |
| `series-files` | `src/booksync/system/SeriesScreen.cpp:709` | differs: visual audit/captures pending; existing production renderer and fixture cover this state | X4 Pro: touch; compare approved crop. X3: Text-only covers; physical focus and Back. |
| `series-review` | `src/booksync/system/SeriesScreen.cpp:709` | differs: visual audit/captures pending; existing production renderer and fixture cover this state | X4 Pro: touch; compare approved crop. X3: Text-only covers; physical focus and Back. |
| `series-connect-failed` | `src/booksync/system/SeriesScreen.cpp:709` | differs: visual audit/captures pending; existing production renderer and fixture cover this state | X4 Pro: touch; compare approved crop. X3: Text-only covers; physical focus and Back. |
| `series-file-unavailable` | `src/booksync/system/SeriesScreen.cpp:709` | differs: visual audit/captures pending; existing production renderer and fixture cover this state | X4 Pro: touch; compare approved crop. X3: Text-only covers; physical focus and Back. |
| `series-preview-error` | `src/booksync/system/SeriesScreen.cpp:709` | differs: visual audit/captures pending; existing production renderer and fixture cover this state | X4 Pro: touch; compare approved crop. X3: Text-only covers; physical focus and Back. |
| `series-incomplete-notice` | `src/booksync/system/SeriesScreen.cpp:709` | differs: visual audit/captures pending; existing production renderer and fixture cover this state | X4 Pro: touch; compare approved crop. X3: Text-only covers; physical focus and Back. |
| `series-unavailable` | `src/booksync/system/SeriesScreen.cpp:709` | differs: visual audit/captures pending; existing production renderer and fixture cover this state | X4 Pro: touch; compare approved crop. X3: Text-only covers; physical focus and Back. |
| `series-no-eligible` | `src/booksync/system/SeriesScreen.cpp:709` | differs: visual audit/captures pending; existing production renderer and fixture cover this state | X4 Pro: touch; compare approved crop. X3: Text-only covers; physical focus and Back. |
| `series-queue` | `src/booksync/system/SeriesScreen.cpp:709` | differs: visual audit/captures pending; existing production renderer and fixture cover this state | X4 Pro: touch; compare approved crop. X3: Text-only covers; physical focus and Back. |
| `series-paused` | `src/booksync/system/SeriesScreen.cpp:709` | differs: visual audit/captures pending; existing production renderer and fixture cover this state | X4 Pro: touch; compare approved crop. X3: Text-only covers; physical focus and Back. |
| `series-auth` | `src/booksync/system/SeriesScreen.cpp:709` | differs: visual audit/captures pending; existing production renderer and fixture cover this state | X4 Pro: touch; compare approved crop. X3: Text-only covers; physical focus and Back. |
| `series-resume` | `src/booksync/system/SeriesScreen.cpp:709` | differs: visual audit/captures pending; existing production renderer and fixture cover this state | X4 Pro: touch; compare approved crop. X3: Text-only covers; physical focus and Back. |
| `series-file-error` | `src/booksync/system/SeriesScreen.cpp:709` | differs: visual audit/captures pending; existing production renderer and fixture cover this state | X4 Pro: touch; compare approved crop. X3: Text-only covers; physical focus and Back. |
| `series-row-canceled` | `src/booksync/system/SeriesScreen.cpp:709` | differs: visual audit/captures pending; existing production renderer and fixture cover this state | X4 Pro: touch; compare approved crop. X3: Text-only covers; physical focus and Back. |
| `series-canceled` | `src/booksync/system/SeriesScreen.cpp:709` | differs: visual audit/captures pending; existing production renderer and fixture cover this state | X4 Pro: touch; compare approved crop. X3: Text-only covers; physical focus and Back. |
| `series-complete` | `src/booksync/system/SeriesScreen.cpp:709` | differs: visual audit/captures pending; existing production renderer and fixture cover this state | X4 Pro: touch; compare approved crop. X3: Text-only covers; physical focus and Back. |
