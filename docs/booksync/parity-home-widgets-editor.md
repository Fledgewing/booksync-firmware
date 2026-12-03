# Home, Library and Stats widgets + Home editor parity (par-W)

Base: `06e66e2fd`, SDK `f7fa9b6871192ea27d8aa37a03beaa749462c3ab`.
Spec: Orbify `origin/feature/0.12.1`, `docs/design/booksync-firmware/f40w-widgets.html`
and `f35a-x3-editor.html`. Round 2 approves the three examples as defaults for X4 installations without a saved layout. Existing layouts are not migrated.
Initial audit committed as `7f1a8c9f` before builds or implementation. No devices accessed.

## Existing work inspected

Local `feat/*` and `checkpoint/*` branches inspected. `gh pr list -R
Fledgewing/booksync-firmware --state all --limit 120` inspected; no open PRs at audit.
Reuse merged renderers, including [#62](https://github.com/Fledgewing/booksync-firmware/pull/62)
(Continue), [#80](https://github.com/Fledgewing/booksync-firmware/pull/80) (Book list),
[#83](https://github.com/Fledgewing/booksync-firmware/pull/83) (Library/Lists),
[#44](https://github.com/Fledgewing/booksync-firmware/pull/44) (X3 editor),
[#40](https://github.com/Fledgewing/booksync-firmware/pull/40) (geometry), and
[#45](https://github.com/Fledgewing/booksync-firmware/pull/45) (pages).
The unreviewed `ui012-partial.diff` suggests reserving editor control bands, but
its automatic Library width expansion would contradict persisted layout geometry;
that portion is not reused. Other workers own HomeSettingsActivity, catalog screens,
connections/settings, network leases and finish recovery.

Closed [#63](https://github.com/Fledgewing/booksync-firmware/pull/63) and [#69](https://github.com/Fledgewing/booksync-firmware/pull/69) were also inspected: both were superseded by merged #80/#83. The older provider branch likewise has nine built-in list selectors, not a portable custom smart-scope contract. The partial capacity idea is adapted to handle measurement failure explicitly.

## Screen/state audit

The subsequent ce302997 review also incorrectly claimed 202 matches: it missed the calendar-week/rolling-week content mismatch and noisy cover lettering. Those claims and the historical table below are withdrawn. The strict review now checks content, order, labels, counts, structure, position (>about 4 px) and legibility; font face/metrics alone belong to PR #130.

Historical Round 3 report (superseded): **202 claimed matches**. The subsequent image review found 26 differences and 17 blocked rows; the old blanket claim was incorrect. Current verdicts are recorded in the hash-bound parity gallery at `~/booksync-review/captures/all/pr125/index.html`. “Matches” records the captured native layout/copy/state/control comparison, not maintainer approval or pixel-identical browser font rasterization. New UI remains draft pending capture approval. Native 1-bit fonts and synthetic fixture values differ from browser antialiasing and example account values.

Each row has a mockup/before/after PNG in the external review index. X4 Classic duplicate specimens share these geometry rows; X3 has separate editor captures. The current empty fixtures for Library/Today use the approved unsaved source state; explicit known-zero fixtures retain their distinct production behavior. Unknown values are omitted or explained, never formatted as dashes or fabricated totals.

| Mockup id/state | Firmware drawing entry | Verdict | X4 Pro / X3 notes |
|---|---|---|---|
| f40w/overview-home/main | `src/booksync/system/Bootstrap.cpp:4704` | matches: first-run preset, status line and footer hints with paging | X4: actual defaults reached by pager, Back/Home return correctly. Saved layouts unchanged. X3: original text default retained. |
| f40w/overview-library/main | `src/booksync/system/Bootstrap.cpp:4704` | matches: first-run preset, status line and footer hints with paging | X4: actual defaults reached by pager, Back/Home return correctly. Saved layouts unchanged. X3: original text default retained. |
| f40w/overview-stats/main | `src/booksync/system/Bootstrap.cpp:4704` | matches: first-run preset, status line and footer hints with paging | X4: actual defaults reached by pager, Back/Home return correctly. Saved layouts unchanged. X3: original text default retained. |
| f40w/continue-reading/main | `src/booksync/system/Bootstrap.cpp:1762` | matches: captured native layout and state | X4: cover/list geometry and explicit states. X3: existing text Continue/Shelf retained; no cover-card migration. |
| f40w/continue-reading/empty | `src/booksync/system/Bootstrap.cpp:1762` | matches: captured native layout and state | X4: cover/list geometry and explicit states. X3: existing text Continue/Shelf retained; no cover-card migration. |
| f40w/continue-reading/off | `src/booksync/system/Bootstrap.cpp:1762` | matches: captured native layout and state | X4: cover/list geometry and explicit states. X3: existing text Continue/Shelf retained; no cover-card migration. |
| f40w/continue-reading/unsupported | `src/booksync/system/Bootstrap.cpp:1762` | matches: captured native layout and state | X4: cover/list geometry and explicit states. X3: existing text Continue/Shelf retained; no cover-card migration. |
| f40w/continue-reading/stale | `src/booksync/system/Bootstrap.cpp:1762` | matches: captured native layout and state | X4: cover/list geometry and explicit states. X3: existing text Continue/Shelf retained; no cover-card migration. |
| f40w/continue-reading/oversize | `src/booksync/system/Bootstrap.cpp:1762` | matches: captured native layout and state | X4: cover/list geometry and explicit states. X3: existing text Continue/Shelf retained; no cover-card migration. |
| f40w/also-reading/main | `src/booksync/system/Bootstrap.cpp:1762` | matches: captured native layout and state | X4: cover/list geometry and explicit states. X3: existing text Continue/Shelf retained; no cover-card migration. |
| f40w/recently-added/main | `src/booksync/system/Bootstrap.cpp:1762` | matches: captured native layout and state | X4: cover/list geometry and explicit states. X3: existing text Continue/Shelf retained; no cover-card migration. |
| f40w/booklist/main | `src/booksync/system/Bootstrap.cpp:1762` | matches: Quiet paths identity, caption and six independent states | X4: opaque Library scope ID persists; preview/All/Back retain selection. X3: rich scope excluded, JSON retained. |
| f40w/booklist/empty | `src/booksync/system/Bootstrap.cpp:1762` | matches: Quiet paths identity, caption and six independent states | X4: opaque Library scope ID persists; preview/All/Back retain selection. X3: rich scope excluded, JSON retained. |
| f40w/booklist/off | `src/booksync/system/Bootstrap.cpp:1762` | matches: Quiet paths identity, caption and six independent states | X4: opaque Library scope ID persists; preview/All/Back retain selection. X3: rich scope excluded, JSON retained. |
| f40w/booklist/unsupported | `src/booksync/system/Bootstrap.cpp:1762` | matches: Quiet paths identity, caption and six independent states | X4: opaque Library scope ID persists; preview/All/Back retain selection. X3: rich scope excluded, JSON retained. |
| f40w/booklist/stale | `src/booksync/system/Bootstrap.cpp:1762` | matches: Quiet paths identity, caption and six independent states | X4: opaque Library scope ID persists; preview/All/Back retain selection. X3: rich scope excluded, JSON retained. |
| f40w/booklist/oversize | `src/booksync/system/Bootstrap.cpp:1762` | matches: Quiet paths identity, caption and six independent states | X4: opaque Library scope ID persists; preview/All/Back retain selection. X3: rich scope excluded, JSON retained. |
| f40w/this-week/main | `src/booksync/system/Bootstrap.cpp:2919` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/this-week/empty | `src/booksync/system/Bootstrap.cpp:2919` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/this-week/off | `src/booksync/system/Bootstrap.cpp:2919` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/this-week/unsupported | `src/booksync/system/Bootstrap.cpp:2919` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/this-week/stale | `src/booksync/system/Bootstrap.cpp:2919` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/this-week/oversize | `src/booksync/system/Bootstrap.cpp:2919` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/reading-streak/main | `src/booksync/system/Bootstrap.cpp:2919` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/reading-streak/empty | `src/booksync/system/Bootstrap.cpp:2919` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/reading-streak/off | `src/booksync/system/Bootstrap.cpp:2919` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/reading-streak/unsupported | `src/booksync/system/Bootstrap.cpp:2919` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/reading-streak/stale | `src/booksync/system/Bootstrap.cpp:2919` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/reading-streak/oversize | `src/booksync/system/Bootstrap.cpp:2919` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/year-in-reading/main | `src/booksync/system/Bootstrap.cpp:2179` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/year-in-reading/empty | `src/booksync/system/Bootstrap.cpp:2179` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/year-in-reading/off | `src/booksync/system/Bootstrap.cpp:2179` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/year-in-reading/unsupported | `src/booksync/system/Bootstrap.cpp:2179` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/year-in-reading/stale | `src/booksync/system/Bootstrap.cpp:2179` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/year-in-reading/oversize | `src/booksync/system/Bootstrap.cpp:2179` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/when-you-read/main | `src/booksync/system/Bootstrap.cpp:2478` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/when-you-read/empty | `src/booksync/system/Bootstrap.cpp:2478` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/when-you-read/off | `src/booksync/system/Bootstrap.cpp:2478` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/when-you-read/unsupported | `src/booksync/system/Bootstrap.cpp:2478` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/when-you-read/stale | `src/booksync/system/Bootstrap.cpp:2478` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/when-you-read/oversize | `src/booksync/system/Bootstrap.cpp:2478` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/reading-records/main | `src/booksync/system/Bootstrap.cpp:2515` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/reading-records/empty | `src/booksync/system/Bootstrap.cpp:2515` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/reading-records/off | `src/booksync/system/Bootstrap.cpp:2515` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/reading-records/unsupported | `src/booksync/system/Bootstrap.cpp:2515` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/reading-records/stale | `src/booksync/system/Bootstrap.cpp:2515` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/reading-records/oversize | `src/booksync/system/Bootstrap.cpp:2515` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/today/main | `src/booksync/system/Bootstrap.cpp:2393` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/today/empty | `src/booksync/system/Bootstrap.cpp:2393` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/today/off | `src/booksync/system/Bootstrap.cpp:2393` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/today/unsupported | `src/booksync/system/Bootstrap.cpp:2393` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/today/stale | `src/booksync/system/Bootstrap.cpp:2393` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/today/oversize | `src/booksync/system/Bootstrap.cpp:2393` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/reading-goal/main | `src/booksync/system/Bootstrap.cpp:2553` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/reading-goal/empty | `src/booksync/system/Bootstrap.cpp:2553` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/reading-goal/off | `src/booksync/system/Bootstrap.cpp:2553` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/reading-goal/unsupported | `src/booksync/system/Bootstrap.cpp:2553` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/reading-goal/stale | `src/booksync/system/Bootstrap.cpp:2553` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/reading-goal/oversize | `src/booksync/system/Bootstrap.cpp:2553` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/pages-read/main | `src/booksync/system/Bootstrap.cpp:2393` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/pages-read/empty | `src/booksync/system/Bootstrap.cpp:2393` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/pages-read/off | `src/booksync/system/Bootstrap.cpp:2393` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/pages-read/unsupported | `src/booksync/system/Bootstrap.cpp:2393` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/pages-read/stale | `src/booksync/system/Bootstrap.cpp:2393` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/pages-read/oversize | `src/booksync/system/Bootstrap.cpp:2393` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/monthly-reading/main | `src/booksync/system/Bootstrap.cpp:2179` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/monthly-reading/empty | `src/booksync/system/Bootstrap.cpp:2179` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/monthly-reading/off | `src/booksync/system/Bootstrap.cpp:2179` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/monthly-reading/unsupported | `src/booksync/system/Bootstrap.cpp:2179` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/monthly-reading/stale | `src/booksync/system/Bootstrap.cpp:2179` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/monthly-reading/oversize | `src/booksync/system/Bootstrap.cpp:2179` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/finish-forecast/main | `src/booksync/system/Bootstrap.cpp:2579` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/finish-forecast/empty | `src/booksync/system/Bootstrap.cpp:2579` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/finish-forecast/off | `src/booksync/system/Bootstrap.cpp:2579` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/finish-forecast/unsupported | `src/booksync/system/Bootstrap.cpp:2579` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/finish-forecast/stale | `src/booksync/system/Bootstrap.cpp:2579` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/finish-forecast/oversize | `src/booksync/system/Bootstrap.cpp:2579` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/battery/main | `src/booksync/system/Bootstrap.cpp:3129` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/battery/empty | `src/booksync/system/Bootstrap.cpp:3129` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/battery/off | `src/booksync/system/Bootstrap.cpp:3129` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/battery/unsupported | `src/booksync/system/Bootstrap.cpp:3129` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/battery/stale | `src/booksync/system/Bootstrap.cpp:3129` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/battery/oversize | `src/booksync/system/Bootstrap.cpp:3129` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/library/main | `src/booksync/system/Bootstrap.cpp:1762` | matches: captured native layout and state | X4: local count/capacity independently known; account total omitted when unknown. X3: new card excluded. |
| f40w/library/empty | `src/booksync/system/Bootstrap.cpp:1762` | matches: captured native layout and state | X4: local count/capacity independently known; account total omitted when unknown. X3: new card excluded. |
| f40w/library/off | `src/booksync/system/Bootstrap.cpp:1762` | matches: captured native layout and state | X4: local count/capacity independently known; account total omitted when unknown. X3: new card excluded. |
| f40w/library/unsupported | `src/booksync/system/Bootstrap.cpp:1762` | matches: captured native layout and state | X4: local count/capacity independently known; account total omitted when unknown. X3: new card excluded. |
| f40w/library/stale | `src/booksync/system/Bootstrap.cpp:1762` | matches: captured native layout and state | X4: local count/capacity independently known; account total omitted when unknown. X3: new card excluded. |
| f40w/library/oversize | `src/booksync/system/Bootstrap.cpp:1762` | matches: captured native layout and state | X4: local count/capacity independently known; account total omitted when unknown. X3: new card excluded. |
| f40w/lists/main | `src/booksync/system/Bootstrap.cpp:1762` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/lists/empty | `src/booksync/system/Bootstrap.cpp:1762` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/lists/off | `src/booksync/system/Bootstrap.cpp:1762` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/lists/unsupported | `src/booksync/system/Bootstrap.cpp:1762` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/lists/stale | `src/booksync/system/Bootstrap.cpp:1762` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/lists/oversize | `src/booksync/system/Bootstrap.cpp:1762` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/recommended/main | `src/booksync/system/Bootstrap.cpp:1762` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/recommended/empty | `src/booksync/system/Bootstrap.cpp:1762` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/recommended/off | `src/booksync/system/Bootstrap.cpp:1762` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/recommended/unsupported | `src/booksync/system/Bootstrap.cpp:1762` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/recommended/stale | `src/booksync/system/Bootstrap.cpp:1762` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/recommended/oversize | `src/booksync/system/Bootstrap.cpp:1762` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/discover/main | `src/booksync/system/Bootstrap.cpp:1762` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/discover/empty | `src/booksync/system/Bootstrap.cpp:1762` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/discover/off | `src/booksync/system/Bootstrap.cpp:1762` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/discover/unsupported | `src/booksync/system/Bootstrap.cpp:1762` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/discover/stale | `src/booksync/system/Bootstrap.cpp:1762` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/discover/oversize | `src/booksync/system/Bootstrap.cpp:1762` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/highlight/main | `src/booksync/system/Bootstrap.cpp:539` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/highlight/empty | `src/booksync/system/Bootstrap.cpp:539` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/highlight/off | `src/booksync/system/Bootstrap.cpp:539` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/highlight/unsupported | `src/booksync/system/Bootstrap.cpp:539` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/highlight/stale | `src/booksync/system/Bootstrap.cpp:539` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/highlight/oversize | `src/booksync/system/Bootstrap.cpp:539` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/yearago/main | `src/booksync/system/Bootstrap.cpp:2658` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/yearago/empty | `src/booksync/system/Bootstrap.cpp:2658` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/yearago/off | `src/booksync/system/Bootstrap.cpp:2658` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/yearago/unsupported | `src/booksync/system/Bootstrap.cpp:2658` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/yearago/stale | `src/booksync/system/Bootstrap.cpp:2658` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/yearago/oversize | `src/booksync/system/Bootstrap.cpp:2658` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/word/main | `src/booksync/system/Bootstrap.cpp:3324` | matches: bounded plugin definition/origin and lookup; truthful fallback without context | X4: supplied context is fixture evidence; production omissions remain unknown. X3: widget excluded. |
| f40w/word/empty | `src/booksync/system/Bootstrap.cpp:3324` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/word/off | `src/booksync/system/Bootstrap.cpp:3324` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/word/unsupported | `src/booksync/system/Bootstrap.cpp:3324` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/word/stale | `src/booksync/system/Bootstrap.cpp:3324` | matches: bounded plugin definition/origin and lookup; truthful fallback without context | X4: supplied context is fixture evidence; production omissions remain unknown. X3: widget excluded. |
| f40w/word/oversize | `src/booksync/system/Bootstrap.cpp:3324` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/buddy/main | `src/booksync/system/Bootstrap.cpp:3475` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/buddy/empty | `src/booksync/system/Bootstrap.cpp:3475` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/buddy/off | `src/booksync/system/Bootstrap.cpp:3475` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/buddy/unsupported | `src/booksync/system/Bootstrap.cpp:3475` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/buddy/stale | `src/booksync/system/Bootstrap.cpp:3475` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/buddy/oversize | `src/booksync/system/Bootstrap.cpp:3475` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/dust/main | `src/booksync/system/Bootstrap.cpp:851` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/dust/empty | `src/booksync/system/Bootstrap.cpp:851` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/dust/off | `src/booksync/system/Bootstrap.cpp:851` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/dust/unsupported | `src/booksync/system/Bootstrap.cpp:851` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/dust/stale | `src/booksync/system/Bootstrap.cpp:851` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/dust/oversize | `src/booksync/system/Bootstrap.cpp:851` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/achievements/main | `src/booksync/system/Bootstrap.cpp:675` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/achievements/empty | `src/booksync/system/Bootstrap.cpp:675` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/achievements/off | `src/booksync/system/Bootstrap.cpp:675` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/achievements/unsupported | `src/booksync/system/Bootstrap.cpp:675` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/achievements/stale | `src/booksync/system/Bootstrap.cpp:675` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/achievements/oversize | `src/booksync/system/Bootstrap.cpp:675` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/sync-controls/main | `src/booksync/system/Bootstrap.cpp:984` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/sync-controls/empty | `src/booksync/system/Bootstrap.cpp:984` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/sync-controls/off | `src/booksync/system/Bootstrap.cpp:984` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/sync-controls/unsupported | `src/booksync/system/Bootstrap.cpp:984` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/sync-controls/stale | `src/booksync/system/Bootstrap.cpp:984` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/sync-controls/oversize | `src/booksync/system/Bootstrap.cpp:984` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/reader-toggles/main | `src/booksync/system/Bootstrap.cpp:1193` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/reader-toggles/empty | `src/booksync/system/Bootstrap.cpp:1193` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/reader-toggles/off | `src/booksync/system/Bootstrap.cpp:1193` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/reader-toggles/unsupported | `src/booksync/system/Bootstrap.cpp:1193` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/reader-toggles/stale | `src/booksync/system/Bootstrap.cpp:1193` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/reader-toggles/oversize | `src/booksync/system/Bootstrap.cpp:1193` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/light/main | `src/booksync/system/Bootstrap.cpp:1247` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/light/empty | `src/booksync/system/Bootstrap.cpp:1247` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/light/off | `src/booksync/system/Bootstrap.cpp:1247` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/light/unsupported | `src/booksync/system/Bootstrap.cpp:1247` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/light/stale | `src/booksync/system/Bootstrap.cpp:1247` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/light/oversize | `src/booksync/system/Bootstrap.cpp:1247` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/clock/main | `src/booksync/system/Bootstrap.cpp:1318` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/clock/empty | `src/booksync/system/Bootstrap.cpp:1318` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/clock/off | `src/booksync/system/Bootstrap.cpp:1318` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/clock/unsupported | `src/booksync/system/Bootstrap.cpp:1318` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/clock/stale | `src/booksync/system/Bootstrap.cpp:1318` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/clock/oversize | `src/booksync/system/Bootstrap.cpp:1318` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/moon/main | `src/booksync/system/Bootstrap.cpp:1318` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/moon/empty | `src/booksync/system/Bootstrap.cpp:1318` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/moon/off | `src/booksync/system/Bootstrap.cpp:1318` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/moon/unsupported | `src/booksync/system/Bootstrap.cpp:1318` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/moon/stale | `src/booksync/system/Bootstrap.cpp:1318` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/moon/oversize | `src/booksync/system/Bootstrap.cpp:1318` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/glyph/main | `src/booksync/system/Bootstrap.cpp:1318` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/glyph/empty | `src/booksync/system/Bootstrap.cpp:1318` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/glyph/off | `src/booksync/system/Bootstrap.cpp:1318` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/glyph/unsupported | `src/booksync/system/Bootstrap.cpp:1318` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/glyph/stale | `src/booksync/system/Bootstrap.cpp:1318` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/glyph/oversize | `src/booksync/system/Bootstrap.cpp:1318` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/next-stop/main | `src/booksync/system/Bootstrap.cpp:2837` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/next-stop/empty | `src/booksync/system/Bootstrap.cpp:2837` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/next-stop/off | `src/booksync/system/Bootstrap.cpp:2837` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/next-stop/unsupported | `src/booksync/system/Bootstrap.cpp:2837` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/next-stop/stale | `src/booksync/system/Bootstrap.cpp:2837` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/next-stop/oversize | `src/booksync/system/Bootstrap.cpp:2837` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/finished/main | `src/booksync/system/Bootstrap.cpp:1762` | matches: captured native layout and state | X4: cover/list geometry and explicit states. X3: existing text Continue/Shelf retained; no cover-card migration. |
| f40w/pick-back-up/main | `src/booksync/system/Bootstrap.cpp:1762` | matches: captured native layout and state | X4: cover/list geometry and explicit states. X3: existing text Continue/Shelf retained; no cover-card migration. |
| f40w/up-next/main | `src/booksync/system/Bootstrap.cpp:1762` | matches: captured native layout and state | X4: cover/list geometry and explicit states. X3: existing text Continue/Shelf retained; no cover-card migration. |
| f40w/finished-in-year/main | `src/booksync/system/Bootstrap.cpp:1762` | matches: captured native layout and state | X4: cover/list geometry and explicit states. X3: existing text Continue/Shelf retained; no cover-card migration. |
| f40w/unopened/main | `src/booksync/system/Bootstrap.cpp:1762` | matches: captured native layout and state | X4: cover/list geometry and explicit states. X3: existing text Continue/Shelf retained; no cover-card migration. |
| f40w/on-device/main | `src/booksync/system/Bootstrap.cpp:1762` | matches: captured native layout and state | X4: cover/list geometry and explicit states. X3: existing text Continue/Shelf retained; no cover-card migration. |
| f40w/extra-battery/main | `src/booksync/system/Bootstrap.cpp:3129` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/extra-library/main | `src/booksync/system/Bootstrap.cpp:1762` | matches: captured native layout and state | X4: local count/capacity independently known; account total omitted when unknown. X3: new card excluded. |
| f40w/extra-year-in-reading/main | `src/booksync/system/Bootstrap.cpp:2179` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/extra-lists/main | `src/booksync/system/Bootstrap.cpp:1762` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f35a/home-widgets | `src/booksync/system/Bootstrap.cpp:3846` / `:4076` | matches: labelled snapped X4 placements; retained X3 editor | X4: disjoint control bands, 2×3 page actions; Keep precedes Remove. X3: retained text/button editor and Settings Back. |
| f35a/add-widget | `src/booksync/system/Bootstrap.cpp:3846` / `:4076` | matches: captured native layout and state | X4: disjoint control bands, 2×3 page actions; Keep precedes Remove. X3: retained text/button editor and Settings Back. |
| f35a/remove-shelf | `src/booksync/system/Bootstrap.cpp:3846` / `:4076` | matches: captured native layout and state | X4: disjoint control bands, 2×3 page actions; Keep precedes Remove. X3: retained text/button editor and Settings Back. |
| f35a/reset-home | `src/booksync/system/Bootstrap.cpp:3846` / `:4076` | matches: captured native layout and state | X4: disjoint control bands, 2×3 page actions; Keep precedes Remove. X3: retained text/button editor and Settings Back. |
| f35a/no-space | `src/booksync/system/Bootstrap.cpp:3846` / `:4076` | matches: captured native layout and state | X4: disjoint control bands, 2×3 page actions; Keep precedes Remove. X3: retained text/button editor and Settings Back. |
| f35a/layout-not-saved | `src/booksync/system/Bootstrap.cpp:3846` / `:4076` | matches: captured native layout and state | X4: disjoint control bands, 2×3 page actions; Keep precedes Remove. X3: retained text/button editor and Settings Back. |
| f40w/want-to-read/main | `src/booksync/system/Bootstrap.cpp:1762` | matches: captured native layout and state | X4: cover/list geometry and explicit states. X3: existing text Continue/Shelf retained; no cover-card migration. |

## Round 2 decisions implemented

The coordinator approved presets/header, the neutral Quiet paths contract, labelled snapped X4 editor placements, and bounded plugin Word context. All 12 previously blocked rows are now implemented. Captures remain review evidence, not a claim of maintainer UI approval.

- **Small glyphs:** `GfxRenderer::drawScaledCodepoint` now keeps a fallback glyph with its owning bitmap face. Minification samples the entire source footprint, without temporary raster buffers. The reported ASCII letters exist in their primary fonts; the actual Finish defect came from shrinking a large 1-bit face until dots/stems collapsed. `compactTextFace` now maps tiny requests to the existing 12-pixel caption face at 9 or 10.5 pixels, preserving the small-size hierarchy. All size overrides run before face selection, including reading-history captions. The same path covers ages, units, chart labels and other small rows. The atlas tests 12 source-size/role combinations in both polarities, including a real fallback symbol; no string substitution or new font asset is used.
- **Cached cover:** an unavailable refresh reference no longer clears a ready cover for the exact BookKey. Provenance/key retirement still clears it. Continue stale fixtures retain the same approved cover and add the saved-age badge.
- **Overview:** first-run X4 defaults project the three approved layouts. Header time and battery are cached Library values; unknown values are explicit. Page indicators and the hint/Home/Back footer remain visible alongside the pager. Existing saved layouts are unchanged, including across restart. Corrupt saved bytes remain retained and use the previous fallback. Explicit Reset uses the current device default; X3 keeps its old text layout.
- **Quiet paths:** Library-owned `BookListSource` callbacks take a nonzero opaque 64-bit scope identity. Preview, full-page route, request equality and persisted JSON retain it. Captions are bounded UTF-8; account/provenance checks apply before display. No filtering, transport or BookOrbit API is added to app code. Six states have actual scope captures, plus All/Back for ready, empty and stale. Unregistered scopes never substitute a built-in list.
- **Word:** optional definition/origin fields are bounded to 160/64 bytes including NUL, validated, and supplied for the same word/revision by the Library plugin. Empty context uses the truthful lookup-source fallback. The existing lookup pool format is unchanged; production does not invent context.
- **Charts:** monthly bars have outlined past months, a filled current month and dashed unknowns; proportional heights also work for small totals. Year marks use the mockup's packed seven-day columns, small filled/zero/unknown marks and blank future cells, in compact and expanded forms.

The scope selectors/captions and Word context are excluded from X3 structures. On full builds they enlarge existing bounded workspaces (the native local worker remains under 30 KiB, editor model under 512 bytes). New first-run pages activate the existing widget workers lazily. Bounded page snapshots keep their existing value semantics for consistent input decisions; the long-lived editor draft stays in its owned workspace, avoiding an allocation in input loops. There is no new framebuffer, task, font asset, decoder buffer, allocation in paint, or SDK gitlink change. Glyph filtering uses bounded per-pixel arithmetic. Static build sizes below are not runtime heap or stack measurements.

Round 1's capacity and editor fixes remain: Library omits unknown account totals, obtains count/capacity independently through the Library/HAL boundary, and reports measurement failure truthfully. Editor chrome reserves separate header/action/placement bands and Keep precedes Remove.

## Round 3 — complete large-font ink

Coordinator review identified cut descenders and letter bottoms in Word titles and messages. The shared painters treated the font ascender as the cell baseline, although the glyph's descent could extend below the cell. Wrapped-caption helpers also measured the original source face before selecting the actual role face, then drew into fixed 16/17-pixel line cells. This turned `day` into `dav` and removed the bottom of `p` and `g`.

`GfxRenderer::getScaledTextInkBounds` measures the same resolved glyph rectangles and integer scaling used by `drawScaledCodepoint`, including fallback faces and virtual sizes. The shared `widgets::fitTextLine` keeps the requested scale when the ink fits, clamps the baseline so both ascenders and descenders remain inside the existing cell, and reduces scale only when the ink itself is too tall. No widget padding, card dimensions, font assets or stored layout changed.

Word, Buddy, Battery, Next stop, Time/Glyph, Highlight and Year ago single-line helpers use that fitter. Shared Canvas lines and inherited card clips use it too. Wrapped captions resolve their actual face before measuring. The generic native-text and paragraph paths also honor the remaining containing clip; the audit exposed the same one-pixel loss in Browse and stats empty/error text.

Simulator-only auditing checks actual ink discarded by vertical clips, covering both scaled and native bitmap paths while Home/editor widgets render. The new font sweep compares fitted cells against complete unclipped pixel signatures for accented ascenders and `g/j/p/q/y`: 12 face/style combinations, four scales, four cell heights and both foreground polarities. Explicit Word references check the complete title across nine states and both empty-message lines. X3 excludes the rich widgets by capability; its font probes and retained text/editor paths are checked without claiming those cards are installed.

- Five PlatformIO profiles PASS: default/X3, X4 Pro and all three simulators. The X3 flash reserve still passes.
- **1,152 complete-ink comparisons PASS** (384 on each Pro/Classic/X3 profile), including both polarities and accented ascenders/descenders.
- **21 affected simulator checks PASS**, including the new font probes, Word title/empty-message pixel references, Daily, editor, actual page navigation/Back and previous regression checks. Seven glyph bitmap/minification host tests PASS.
- **66 core capture groups PASS with zero vertically discarded glyph ink**, plus two smart-scope sweeps. 951 raw core captures. The index has 202 refreshed mockup/Round-2-before/Round-3-after PNG triptychs, Classic state links and three font atlases, with no missing sources.

| Target | Firmware bytes | Free app-slot bytes | Static data/BSS bytes | Budget |
|---|---:|---:|---:|---|
| X3 / C3 X4 | 6,407,632 | 145,968 | 92,460 | PASS |
| X4 Pro | 6,224,800 | 328,800 | 153,720 | PASS |

X3 requires 131,072 free bytes. These linked sizes are not runtime heap or stack high-water measurements. No new paint buffer, font asset, framebuffer, task or allocation was introduced. Glyph metrics are read from the already registered faces. Simulator audit counters are excluded from physical builds. Logs, hashes and size reports are in `validation/round3/`.

Maintainer verification after capture approval: compare Word empty/title y/p/g bottoms, Daily/Glyph headings, Highlight quotation descenders, Year ago messages, and other card states on Pro/Classic; check retained X3 text/editor. Return using Back. No cache reset is needed. No devices were accessed.


## Capture evidence

`/private/tmp/claude-501/-Users-temporalis/c9178628-fdf5-46d3-a4c3-904de2daad4d/scratchpad/fx/X4-012-UI/captures/par-W/index.html`

The index contains 202 mockup/Round-2-before/Round-3-after PNG triptychs and X3 editor supplements. `round2-index.html`/`round2-rows/` and `round1-index.html`/`round1-rows/` retain the previous reviews; original baseline raw captures remain in `before/`. Quiet paths now has its own scope captures rather than a built-in substitute. Raw PGM captures, scenario logs, the small-text atlas and the Round 3 complete-ink atlases are retained beside the index.

## Round 2 validation (retained review history)

- Final PlatformIO builds PASS: `default`, `x4-pro`, `simulator-X3`, `x4-pro-simulator`, `x4-classic-simulator`.
- **358 focused host tests PASS**: index 56; layout/editor 50; Word 25; Book list projection 31; Book list renderer/cache 29; statistics/calendar 128; collection widgets 32; glyph bitmap/minification 7.
- **22 focused simulator checks PASS**: 14 Pro checks and four each on X3/Classic. These cover actual default-page paging/Home/Back, all scope states and All/Back, Word supplied/absent context, editor flows, cached-cover equality, complete Finish/definition glyphs, captions and chart geometry.
- All **22 widget capture groups PASS**, with **427 raw after captures**, plus composed pages, scope, glyph atlas, absent-context Word and editor supplements. The index contains **202 complete PNG triptychs**, with no missing sources.
- S3 scope projection frame: **224 bytes**; separate metadata comparison: **144 bytes**, both below the enforced 256-byte per-frame limit. No heap allocation was added for revalidation. These are compiler frame measurements, not runtime stack high-water readings.

| Target | Firmware bytes | Free app-slot bytes | Static data/BSS bytes | Budget |
|---|---:|---:|---:|---|
| X3 / C3 X4 (`default`) | 6,407,216 | 146,384 | 92,460 | PASS |
| X4 Pro | 6,224,496 | 329,104 | 153,720 | PASS |

The X3 reserve remains 131,072 bytes. Sizes use each environment’s own log section. Static data/BSS is not runtime heap, PSRAM demand or task-stack headroom. Final logs, frame reports, source/program checksums and scenario results are retained in `validation/round2/`.


Hardware verification belongs to the maintainer after capture approval: on a fresh X4 Pro layout, page through Home → Library → Stats; check status/footer hints and Back/Home. Restart with a saved custom layout and confirm its geometry is unchanged. Open Home widgets and exercise labelled placement, Add/Move/Resize/Keep/Remove/Reset and Back. With a Library plugin scope, open Quiet paths → All → Back and check empty/off/unsupported/stale/oversize states. Check supplied Word context and absent-context lookup fallback. A stale Continue card must retain its cover and legible Finish caption. On X3 exercise the existing Settings editor and restart. No EPUB cache reset is required. No devices or Orbify pin were touched.


## PR #125 corrective visual review

The earlier table and Round 1–3 counts are historical and are not current acceptance.
This pass uses Orbify `c8c514c5feb7a77d5e68748cb1677024d670465d` and the PR #129
parity-gallery implementation at `ab56eca3`. Every current verdict must come from
its mockup/native images, with hashes recorded in the external gallery review.

The fixes remove numeric footer paging, use the page label and circular indicators,
and make the visible indicators the touch paging targets. Recommended uses the same
63 px title origin on Classic and Pro and fits its complete heading beside the star.
Unsupported reasons and failure messages wrap with the same compact face that is
actually drawn. Expanded Battery omits unapproved metric rules. Text editor forms
use separator rows and prose navigation. X3 scales the approved 356×517 design
coordinates and its 24/18/15 px text roles into the runtime safe viewport (bounded
by both width and height), including the title band and paragraph/row spacing.
X3 and Classic fixtures select Shelf for
the removal confirmation. Pro/Classic spatial editors remain labelled capability
alternatives to the X3-only F35a specimen, not matches to its list geometry.

Each paired statistics fixture now emits both `oversize.pgm` and
`oversize-secondary.pgm`: only the requested card is malformed in each frame, while
its sibling stays usable. The head-specific mapping at `~/booksync-review/logs/parity125-rows.json` selects the latter for Streak,
Records, Pages, Monthly and Forecast and includes the new Classic removal frame.
The PR #129 tool worktree remains unchanged; only its input mapping is extended. These mapping corrections must accompany regeneration
against this head; old mappings point to the wrong target or omit the new frame.

No font asset, heap allocation, task, framebuffer, plugin call or SDK gitlink was
added. The existing bounded text scratch is reused. Device acceptance remains with
the maintainer: on X4 Pro check all three footer labels, tap each page marker and
Back/Home, check long reasons beside Retry, and exercise Add/Keep/Remove/Reset.
On X3 open Settings → Home widgets, inspect separator rows/prose hints, select Shelf
and cancel removal, then test reset and failed-save recovery. No EPUB cache reset
is needed. No physical device was accessed in this pass.

The final image pass caught pointed SDK-rounded page dots and generic time-card
error copy. Page indicators now use 16 bytes of constant, cell-centred circular
masks in the S3-only header path. Clock, Moon and Glyph use the same complete
widget-data error wording as the approved strips. The current footer tab uses
the approved bold caption face. These changes add no runtime allocation.

## Strict follow-up review

The ce302997 blanket result is withdrawn. Rolling-week semantics and small cover lettering were visible mismatches and were missed. Current strict row verdicts will be bound to the regenerated images in the external gallery; no historical table verdict should be treated as current evidence.

`projectWeek` now retains all seven civil days ending today, with today in slot six and labels derived from the first civil day. Regression checks cover every ending weekday, all four chart spans (1×1, 2×1, 1×2, 2×2), labels below each chart, unchanged stale bar geometry, stale/partial/known-zero evidence and the approved Friday sample (0, 0, 18, 24, 12, 30, 16 minutes).

Home uses PR #117's `CoverRaster` area weights, tone curve and quiet four-level quantization, its native-cache worker and the reader/Library gray-plane display contract. The legacy 1-bit read API remains compatible. The simulator hero fixture retains source grayscale instead of pre-dithered 1-bit pixels, and evidence reads the actual SDL panel. A regression checks both panel gray levels and the six separate A NOVEL glyphs.

C3 retains the 3072-byte cover storage and allocates no graphical cache. S3 permits a 6144-byte bitmap so the 116×174 hero is not first reduced to a smaller Library thumbnail. The foreground Library cache is bounded to 56 KiB and allocated once in PSRAM; Home's existing PSRAM artwork allocation is bounded to 152 KiB. Both allocations log and fall back to placeholders on failure. The unrelated transfer cache's existing four bitmap slots can grow by 12 KiB on S3 only; C3's 40 KiB ceiling remains unchanged. There is no additional framebuffer or paint-time allocation.

Later hardware verification (not performed here): inspect all seven This week slots across a date rollover and stale/partial evidence on X4 Pro; open Home with a native cached EPUB containing small cover text and inspect actual four-level cover pixels, then navigate away/back and open the reader. Verify X3 remains text-only. Clear the affected native book image cache only if testing a cache regenerated by the reader; no EPUB layout/cache-format change is introduced.

## r12 coordinator control review

Widget placement uses eight visible controls: Remove, Done, Back, four move
arrows and Size. Back is initially focused. Left/Right (and the existing
Previous/Next aliases) move focus; Confirm presses the selected control. Merely
moving focus never changes geometry or writes storage. Taps apply their control
directly. Remove still opens the existing Keep/Remove confirmation. Back discards
the draft. The carried placement retains its size tag, while only the active
control gets a focus outline. Move/size controls sit above the standard footer.

The Settings-list and placement/sheet states use the shared footer rather than
key-mapping sentences; the selection grid and naming keyboard retain their
existing native footer/control bands. Page naming already has selectable name choices, Cancel
and Save; the duplicate "Select: next name" hint is removed. X3's projection is
always text-only, so its build excludes the spatial paint branch. No buffer,
font face or heap allocation is added.

Run the complete documented host command, guards, editor.py, geometry.py and
pages.py on X3, Pro and Classic; compare every changed frame against r11 and its
retained specimen. On hardware, verify Back is initially focused on a selected
placement, Left/Right do not move it, Confirm applies the focused move, Done
publishes once, Back discards, and Remove retains the Keep-first confirmation.
