# Home, Library and Stats widgets + Home editor parity (par-W)

Base: `06e66e2fd`, SDK `f7fa9b6871192ea27d8aa37a03beaa749462c3ab`.
Spec: Orbify `origin/feature/0.12.1`, `docs/design/booksync-firmware/f40w-widgets.html`
and `f35a-x3-editor.html`. These invented data examples are not a default-layout migration.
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

202 rows: **190 matches; 12 blocked on the four decisions below**. “Matches” records the captured native layout/copy/state/control comparison, not maintainer approval or pixel-identical browser font rasterization. New UI remains draft pending capture approval. Native 1-bit fonts and synthetic fixture values differ from browser antialiasing and example account values.

Each row has a mockup/before/after PNG in the external review index. X4 Classic duplicate specimens share these geometry rows; X3 has separate editor captures. Known-empty Library/Today use truthful empty copy rather than the mockup's “not saved” placeholder, as requested. Unknown values are omitted or explained, never formatted as dashes or fabricated totals.

| Mockup id/state | Firmware drawing entry | Verdict | X4 Pro / X3 notes |
|---|---|---|---|
| f40w/overview-home/main | `src/booksync/system/Bootstrap.cpp:4555` | blocked B1: composed fixture captured; default/header policy needs approval | X4: exact page contents via scenario, native header differs. X3: no preset migration. |
| f40w/overview-library/main | `src/booksync/system/Bootstrap.cpp:4555` | blocked B1: composed fixture captured; default/header policy needs approval | X4: exact page contents via scenario, native header differs. X3: no preset migration. |
| f40w/overview-stats/main | `src/booksync/system/Bootstrap.cpp:4555` | blocked B1: composed fixture captured; default/header policy needs approval | X4: exact page contents via scenario, native header differs. X3: no preset migration. |
| f40w/continue-reading/main | `src/booksync/system/Bootstrap.cpp:1706` | matches: captured native layout and state | X4: cover/list geometry and explicit states. X3: existing text Continue/Shelf retained; no cover-card migration. |
| f40w/continue-reading/empty | `src/booksync/system/Bootstrap.cpp:1706` | matches: captured native layout and state | X4: cover/list geometry and explicit states. X3: existing text Continue/Shelf retained; no cover-card migration. |
| f40w/continue-reading/off | `src/booksync/system/Bootstrap.cpp:1706` | matches: captured native layout and state | X4: cover/list geometry and explicit states. X3: existing text Continue/Shelf retained; no cover-card migration. |
| f40w/continue-reading/unsupported | `src/booksync/system/Bootstrap.cpp:1706` | matches: captured native layout and state | X4: cover/list geometry and explicit states. X3: existing text Continue/Shelf retained; no cover-card migration. |
| f40w/continue-reading/stale | `src/booksync/system/Bootstrap.cpp:1706` | matches: captured native layout and state | X4: cover/list geometry and explicit states. X3: existing text Continue/Shelf retained; no cover-card migration. |
| f40w/continue-reading/oversize | `src/booksync/system/Bootstrap.cpp:1706` | matches: captured native layout and state | X4: cover/list geometry and explicit states. X3: existing text Continue/Shelf retained; no cover-card migration. |
| f40w/also-reading/main | `src/booksync/system/Bootstrap.cpp:1706` | matches: captured native layout and state | X4: cover/list geometry and explicit states. X3: existing text Continue/Shelf retained; no cover-card migration. |
| f40w/recently-added/main | `src/booksync/system/Bootstrap.cpp:1706` | matches: captured native layout and state | X4: cover/list geometry and explicit states. X3: existing text Continue/Shelf retained; no cover-card migration. |
| f40w/booklist/main | missing: portable custom smart-scope selector; built-in drawing `src/booksync/system/Bootstrap.cpp:1706` | blocked B2: Quiet paths scope cannot be requested/persisted | X4: nearest built-in shown, not claimed as custom scope. X3: same source-contract gap. |
| f40w/booklist/empty | missing: portable custom smart-scope selector; built-in drawing `src/booksync/system/Bootstrap.cpp:1706` | blocked B2: Quiet paths scope cannot be requested/persisted | X4: nearest built-in shown, not claimed as custom scope. X3: same source-contract gap. |
| f40w/booklist/off | missing: portable custom smart-scope selector; built-in drawing `src/booksync/system/Bootstrap.cpp:1706` | blocked B2: Quiet paths scope cannot be requested/persisted | X4: nearest built-in shown, not claimed as custom scope. X3: same source-contract gap. |
| f40w/booklist/unsupported | missing: portable custom smart-scope selector; built-in drawing `src/booksync/system/Bootstrap.cpp:1706` | blocked B2: Quiet paths scope cannot be requested/persisted | X4: nearest built-in shown, not claimed as custom scope. X3: same source-contract gap. |
| f40w/booklist/stale | missing: portable custom smart-scope selector; built-in drawing `src/booksync/system/Bootstrap.cpp:1706` | blocked B2: Quiet paths scope cannot be requested/persisted | X4: nearest built-in shown, not claimed as custom scope. X3: same source-contract gap. |
| f40w/booklist/oversize | missing: portable custom smart-scope selector; built-in drawing `src/booksync/system/Bootstrap.cpp:1706` | blocked B2: Quiet paths scope cannot be requested/persisted | X4: nearest built-in shown, not claimed as custom scope. X3: same source-contract gap. |
| f40w/this-week/main | `src/booksync/system/Bootstrap.cpp:2822` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/this-week/empty | `src/booksync/system/Bootstrap.cpp:2822` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/this-week/off | `src/booksync/system/Bootstrap.cpp:2822` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/this-week/unsupported | `src/booksync/system/Bootstrap.cpp:2822` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/this-week/stale | `src/booksync/system/Bootstrap.cpp:2822` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/this-week/oversize | `src/booksync/system/Bootstrap.cpp:2822` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/reading-streak/main | `src/booksync/system/Bootstrap.cpp:2822` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/reading-streak/empty | `src/booksync/system/Bootstrap.cpp:2822` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/reading-streak/off | `src/booksync/system/Bootstrap.cpp:2822` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/reading-streak/unsupported | `src/booksync/system/Bootstrap.cpp:2822` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/reading-streak/stale | `src/booksync/system/Bootstrap.cpp:2822` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/reading-streak/oversize | `src/booksync/system/Bootstrap.cpp:2822` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/year-in-reading/main | `src/booksync/system/Bootstrap.cpp:2113` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/year-in-reading/empty | `src/booksync/system/Bootstrap.cpp:2113` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/year-in-reading/off | `src/booksync/system/Bootstrap.cpp:2113` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/year-in-reading/unsupported | `src/booksync/system/Bootstrap.cpp:2113` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/year-in-reading/stale | `src/booksync/system/Bootstrap.cpp:2113` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/year-in-reading/oversize | `src/booksync/system/Bootstrap.cpp:2113` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/when-you-read/main | `src/booksync/system/Bootstrap.cpp:2381` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/when-you-read/empty | `src/booksync/system/Bootstrap.cpp:2381` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/when-you-read/off | `src/booksync/system/Bootstrap.cpp:2381` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/when-you-read/unsupported | `src/booksync/system/Bootstrap.cpp:2381` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/when-you-read/stale | `src/booksync/system/Bootstrap.cpp:2381` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/when-you-read/oversize | `src/booksync/system/Bootstrap.cpp:2381` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/reading-records/main | `src/booksync/system/Bootstrap.cpp:2418` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/reading-records/empty | `src/booksync/system/Bootstrap.cpp:2418` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/reading-records/off | `src/booksync/system/Bootstrap.cpp:2418` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/reading-records/unsupported | `src/booksync/system/Bootstrap.cpp:2418` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/reading-records/stale | `src/booksync/system/Bootstrap.cpp:2418` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/reading-records/oversize | `src/booksync/system/Bootstrap.cpp:2418` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/today/main | `src/booksync/system/Bootstrap.cpp:2296` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/today/empty | `src/booksync/system/Bootstrap.cpp:2296` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/today/off | `src/booksync/system/Bootstrap.cpp:2296` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/today/unsupported | `src/booksync/system/Bootstrap.cpp:2296` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/today/stale | `src/booksync/system/Bootstrap.cpp:2296` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/today/oversize | `src/booksync/system/Bootstrap.cpp:2296` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/reading-goal/main | `src/booksync/system/Bootstrap.cpp:2456` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/reading-goal/empty | `src/booksync/system/Bootstrap.cpp:2456` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/reading-goal/off | `src/booksync/system/Bootstrap.cpp:2456` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/reading-goal/unsupported | `src/booksync/system/Bootstrap.cpp:2456` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/reading-goal/stale | `src/booksync/system/Bootstrap.cpp:2456` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/reading-goal/oversize | `src/booksync/system/Bootstrap.cpp:2456` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/pages-read/main | `src/booksync/system/Bootstrap.cpp:2296` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/pages-read/empty | `src/booksync/system/Bootstrap.cpp:2296` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/pages-read/off | `src/booksync/system/Bootstrap.cpp:2296` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/pages-read/unsupported | `src/booksync/system/Bootstrap.cpp:2296` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/pages-read/stale | `src/booksync/system/Bootstrap.cpp:2296` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/pages-read/oversize | `src/booksync/system/Bootstrap.cpp:2296` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/monthly-reading/main | `src/booksync/system/Bootstrap.cpp:2113` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/monthly-reading/empty | `src/booksync/system/Bootstrap.cpp:2113` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/monthly-reading/off | `src/booksync/system/Bootstrap.cpp:2113` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/monthly-reading/unsupported | `src/booksync/system/Bootstrap.cpp:2113` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/monthly-reading/stale | `src/booksync/system/Bootstrap.cpp:2113` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/monthly-reading/oversize | `src/booksync/system/Bootstrap.cpp:2113` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/finish-forecast/main | `src/booksync/system/Bootstrap.cpp:2482` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/finish-forecast/empty | `src/booksync/system/Bootstrap.cpp:2482` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/finish-forecast/off | `src/booksync/system/Bootstrap.cpp:2482` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/finish-forecast/unsupported | `src/booksync/system/Bootstrap.cpp:2482` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/finish-forecast/stale | `src/booksync/system/Bootstrap.cpp:2482` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/finish-forecast/oversize | `src/booksync/system/Bootstrap.cpp:2482` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/battery/main | `src/booksync/system/Bootstrap.cpp:3033` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/battery/empty | `src/booksync/system/Bootstrap.cpp:3033` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/battery/off | `src/booksync/system/Bootstrap.cpp:3033` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/battery/unsupported | `src/booksync/system/Bootstrap.cpp:3033` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/battery/stale | `src/booksync/system/Bootstrap.cpp:3033` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/battery/oversize | `src/booksync/system/Bootstrap.cpp:3033` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/library/main | `src/booksync/system/Bootstrap.cpp:1706` | matches: captured native layout and state | X4: local count/capacity independently known; account total omitted when unknown. X3: new card excluded. |
| f40w/library/empty | `src/booksync/system/Bootstrap.cpp:1706` | matches: captured native layout and state | X4: local count/capacity independently known; account total omitted when unknown. X3: new card excluded. |
| f40w/library/off | `src/booksync/system/Bootstrap.cpp:1706` | matches: captured native layout and state | X4: local count/capacity independently known; account total omitted when unknown. X3: new card excluded. |
| f40w/library/unsupported | `src/booksync/system/Bootstrap.cpp:1706` | matches: captured native layout and state | X4: local count/capacity independently known; account total omitted when unknown. X3: new card excluded. |
| f40w/library/stale | `src/booksync/system/Bootstrap.cpp:1706` | matches: captured native layout and state | X4: local count/capacity independently known; account total omitted when unknown. X3: new card excluded. |
| f40w/library/oversize | `src/booksync/system/Bootstrap.cpp:1706` | matches: captured native layout and state | X4: local count/capacity independently known; account total omitted when unknown. X3: new card excluded. |
| f40w/lists/main | `src/booksync/system/Bootstrap.cpp:1706` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/lists/empty | `src/booksync/system/Bootstrap.cpp:1706` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/lists/off | `src/booksync/system/Bootstrap.cpp:1706` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/lists/unsupported | `src/booksync/system/Bootstrap.cpp:1706` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/lists/stale | `src/booksync/system/Bootstrap.cpp:1706` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/lists/oversize | `src/booksync/system/Bootstrap.cpp:1706` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/recommended/main | `src/booksync/system/Bootstrap.cpp:1706` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/recommended/empty | `src/booksync/system/Bootstrap.cpp:1706` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/recommended/off | `src/booksync/system/Bootstrap.cpp:1706` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/recommended/unsupported | `src/booksync/system/Bootstrap.cpp:1706` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/recommended/stale | `src/booksync/system/Bootstrap.cpp:1706` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/recommended/oversize | `src/booksync/system/Bootstrap.cpp:1706` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/discover/main | `src/booksync/system/Bootstrap.cpp:1706` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/discover/empty | `src/booksync/system/Bootstrap.cpp:1706` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/discover/off | `src/booksync/system/Bootstrap.cpp:1706` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/discover/unsupported | `src/booksync/system/Bootstrap.cpp:1706` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/discover/stale | `src/booksync/system/Bootstrap.cpp:1706` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/discover/oversize | `src/booksync/system/Bootstrap.cpp:1706` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/highlight/main | `src/booksync/system/Bootstrap.cpp:505` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/highlight/empty | `src/booksync/system/Bootstrap.cpp:505` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/highlight/off | `src/booksync/system/Bootstrap.cpp:505` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/highlight/unsupported | `src/booksync/system/Bootstrap.cpp:505` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/highlight/stale | `src/booksync/system/Bootstrap.cpp:505` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/highlight/oversize | `src/booksync/system/Bootstrap.cpp:505` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/yearago/main | `src/booksync/system/Bootstrap.cpp:2559` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/yearago/empty | `src/booksync/system/Bootstrap.cpp:2559` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/yearago/off | `src/booksync/system/Bootstrap.cpp:2559` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/yearago/unsupported | `src/booksync/system/Bootstrap.cpp:2559` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/yearago/stale | `src/booksync/system/Bootstrap.cpp:2559` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/yearago/oversize | `src/booksync/system/Bootstrap.cpp:2559` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/word/main | `src/booksync/system/Bootstrap.cpp:3229` | blocked B4: word paints; definition/source fields absent from plugin contract | X4: real lookup word/source fallback shown; mockup definition not fabricated. X3: excluded. |
| f40w/word/empty | `src/booksync/system/Bootstrap.cpp:3229` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/word/off | `src/booksync/system/Bootstrap.cpp:3229` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/word/unsupported | `src/booksync/system/Bootstrap.cpp:3229` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/word/stale | `src/booksync/system/Bootstrap.cpp:3229` | blocked B4: word paints; definition/source fields absent from plugin contract | X4: real lookup word/source fallback shown; mockup definition not fabricated. X3: excluded. |
| f40w/word/oversize | `src/booksync/system/Bootstrap.cpp:3229` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/buddy/main | `src/booksync/system/Bootstrap.cpp:3375` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/buddy/empty | `src/booksync/system/Bootstrap.cpp:3375` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/buddy/off | `src/booksync/system/Bootstrap.cpp:3375` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/buddy/unsupported | `src/booksync/system/Bootstrap.cpp:3375` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/buddy/stale | `src/booksync/system/Bootstrap.cpp:3375` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/buddy/oversize | `src/booksync/system/Bootstrap.cpp:3375` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/dust/main | `src/booksync/system/Bootstrap.cpp:813` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/dust/empty | `src/booksync/system/Bootstrap.cpp:813` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/dust/off | `src/booksync/system/Bootstrap.cpp:813` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/dust/unsupported | `src/booksync/system/Bootstrap.cpp:813` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/dust/stale | `src/booksync/system/Bootstrap.cpp:813` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/dust/oversize | `src/booksync/system/Bootstrap.cpp:813` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/achievements/main | `src/booksync/system/Bootstrap.cpp:637` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/achievements/empty | `src/booksync/system/Bootstrap.cpp:637` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/achievements/off | `src/booksync/system/Bootstrap.cpp:637` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/achievements/unsupported | `src/booksync/system/Bootstrap.cpp:637` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/achievements/stale | `src/booksync/system/Bootstrap.cpp:637` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/achievements/oversize | `src/booksync/system/Bootstrap.cpp:637` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/sync-controls/main | `src/booksync/system/Bootstrap.cpp:946` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/sync-controls/empty | `src/booksync/system/Bootstrap.cpp:946` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/sync-controls/off | `src/booksync/system/Bootstrap.cpp:946` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/sync-controls/unsupported | `src/booksync/system/Bootstrap.cpp:946` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/sync-controls/stale | `src/booksync/system/Bootstrap.cpp:946` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/sync-controls/oversize | `src/booksync/system/Bootstrap.cpp:946` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/reader-toggles/main | `src/booksync/system/Bootstrap.cpp:1153` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/reader-toggles/empty | `src/booksync/system/Bootstrap.cpp:1153` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/reader-toggles/off | `src/booksync/system/Bootstrap.cpp:1153` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/reader-toggles/unsupported | `src/booksync/system/Bootstrap.cpp:1153` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/reader-toggles/stale | `src/booksync/system/Bootstrap.cpp:1153` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/reader-toggles/oversize | `src/booksync/system/Bootstrap.cpp:1153` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/light/main | `src/booksync/system/Bootstrap.cpp:1207` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/light/empty | `src/booksync/system/Bootstrap.cpp:1207` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/light/off | `src/booksync/system/Bootstrap.cpp:1207` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/light/unsupported | `src/booksync/system/Bootstrap.cpp:1207` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/light/stale | `src/booksync/system/Bootstrap.cpp:1207` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/light/oversize | `src/booksync/system/Bootstrap.cpp:1207` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/clock/main | `src/booksync/system/Bootstrap.cpp:1278` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/clock/empty | `src/booksync/system/Bootstrap.cpp:1278` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/clock/off | `src/booksync/system/Bootstrap.cpp:1278` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/clock/unsupported | `src/booksync/system/Bootstrap.cpp:1278` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/clock/stale | `src/booksync/system/Bootstrap.cpp:1278` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/clock/oversize | `src/booksync/system/Bootstrap.cpp:1278` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/moon/main | `src/booksync/system/Bootstrap.cpp:1278` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/moon/empty | `src/booksync/system/Bootstrap.cpp:1278` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/moon/off | `src/booksync/system/Bootstrap.cpp:1278` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/moon/unsupported | `src/booksync/system/Bootstrap.cpp:1278` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/moon/stale | `src/booksync/system/Bootstrap.cpp:1278` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/moon/oversize | `src/booksync/system/Bootstrap.cpp:1278` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/glyph/main | `src/booksync/system/Bootstrap.cpp:1278` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/glyph/empty | `src/booksync/system/Bootstrap.cpp:1278` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/glyph/off | `src/booksync/system/Bootstrap.cpp:1278` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/glyph/unsupported | `src/booksync/system/Bootstrap.cpp:1278` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/glyph/stale | `src/booksync/system/Bootstrap.cpp:1278` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/glyph/oversize | `src/booksync/system/Bootstrap.cpp:1278` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/next-stop/main | `src/booksync/system/Bootstrap.cpp:2740` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/next-stop/empty | `src/booksync/system/Bootstrap.cpp:2740` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/next-stop/off | `src/booksync/system/Bootstrap.cpp:2740` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/next-stop/unsupported | `src/booksync/system/Bootstrap.cpp:2740` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/next-stop/stale | `src/booksync/system/Bootstrap.cpp:2740` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/next-stop/oversize | `src/booksync/system/Bootstrap.cpp:2740` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/finished/main | `src/booksync/system/Bootstrap.cpp:1706` | matches: captured native layout and state | X4: cover/list geometry and explicit states. X3: existing text Continue/Shelf retained; no cover-card migration. |
| f40w/pick-back-up/main | `src/booksync/system/Bootstrap.cpp:1706` | matches: captured native layout and state | X4: cover/list geometry and explicit states. X3: existing text Continue/Shelf retained; no cover-card migration. |
| f40w/up-next/main | `src/booksync/system/Bootstrap.cpp:1706` | matches: captured native layout and state | X4: cover/list geometry and explicit states. X3: existing text Continue/Shelf retained; no cover-card migration. |
| f40w/finished-in-year/main | `src/booksync/system/Bootstrap.cpp:1706` | matches: captured native layout and state | X4: cover/list geometry and explicit states. X3: existing text Continue/Shelf retained; no cover-card migration. |
| f40w/unopened/main | `src/booksync/system/Bootstrap.cpp:1706` | matches: captured native layout and state | X4: cover/list geometry and explicit states. X3: existing text Continue/Shelf retained; no cover-card migration. |
| f40w/on-device/main | `src/booksync/system/Bootstrap.cpp:1706` | matches: captured native layout and state | X4: cover/list geometry and explicit states. X3: existing text Continue/Shelf retained; no cover-card migration. |
| f40w/extra-battery/main | `src/booksync/system/Bootstrap.cpp:3033` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/extra-library/main | `src/booksync/system/Bootstrap.cpp:1706` | matches: captured native layout and state | X4: local count/capacity independently known; account total omitted when unknown. X3: new card excluded. |
| f40w/extra-year-in-reading/main | `src/booksync/system/Bootstrap.cpp:2113` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f40w/extra-lists/main | `src/booksync/system/Bootstrap.cpp:1706` | matches: captured native layout and state | X4: native role fonts, bounded compact geometry. X3: new F40w widget remains capability-excluded. |
| f35a/home-widgets | `src/booksync/system/Bootstrap.cpp:3742` / `:3972` | blocked B3: X3 matches; X4 labelled placement preview needs approval | X4: disjoint control bands, 2×3 page actions; Keep precedes Remove. X3: retained text/button editor and Settings Back. |
| f35a/add-widget | `src/booksync/system/Bootstrap.cpp:3742` / `:3972` | matches: title/body/actions and safe Back | X4: disjoint control bands, 2×3 page actions; Keep precedes Remove. X3: retained text/button editor and Settings Back. |
| f35a/remove-shelf | `src/booksync/system/Bootstrap.cpp:3742` / `:3972` | matches: title/body/actions and safe Back | X4: disjoint control bands, 2×3 page actions; Keep precedes Remove. X3: retained text/button editor and Settings Back. |
| f35a/reset-home | `src/booksync/system/Bootstrap.cpp:3742` / `:3972` | matches: title/body/actions and safe Back | X4: disjoint control bands, 2×3 page actions; Keep precedes Remove. X3: retained text/button editor and Settings Back. |
| f35a/no-space | `src/booksync/system/Bootstrap.cpp:3742` / `:3972` | matches: title/body/actions and safe Back | X4: disjoint control bands, 2×3 page actions; Keep precedes Remove. X3: retained text/button editor and Settings Back. |
| f35a/layout-not-saved | `src/booksync/system/Bootstrap.cpp:3742` / `:3972` | matches: title/body/actions and safe Back | X4: disjoint control bands, 2×3 page actions; Keep precedes Remove. X3: retained text/button editor and Settings Back. |
| f40w/want-to-read/main | `src/booksync/system/Bootstrap.cpp:1706` | matches: captured native layout and state | X4: cover/list geometry and explicit states. X3: existing text Continue/Shelf retained; no cover-card migration. |

## Maintainer decisions

- **B1 — 3 composed overview rows:** the mockups explicitly call these synthetic examples, not a default-layout migration. Scenarios now produce all three page compositions. Shipping them as presets, changing the starter Home/Library widths, and replacing the native Home/Offline/Settings header with clock/battery/menu need product approval. Home menu work belongs to the parallel worker. No persisted layout is silently changed.
- **B2 — 6 custom Book list rows:** `src/booksync/interface/Models.h:27` (`WindowSource`) and `src/booksync/interface/HomeLayout.h:131` (`WidgetPlacement`) have no portable custom smart-scope identity. Nine built-in presets are present. Approve a neutral Library plugin contract plus persistence versioning, or defer this example. No BookOrbit calls or ordinal-based fake scope is introduced.
- **B3 — 1 editor row:** F35a approves X3 text screens. The X4 editor now reserves header/page-action bands and displays snapped labelled placements so rich cards are not squeezed below their minimum content size. Approve that preview or request a separately designed scrollable full-content editor; the X4 reference and both renders are in the index.

- **B4 — 2 Word rows:** `src/booksync/interface/Word.h:7` (`WordWidget`) exposes only a word, state and lookup permission; the mockup adds a definition and originating book. Approve a bounded definition/source extension from the Library plugin, or approve the current truthful “From your lookups” fallback. The previously missing paint dispatch is fixed; no definition or origin is invented.

## Implementation and boundaries

`src/booksync/system/Bootstrap.cpp:296` reuses already registered BookSync role fonts, retaining higher-resolution source bitmaps for tiny captions. The Word renderer is now actually dispatched instead of falling through to Browse; a pixel-content check covers this. Tiny captions retain their higher-resolution source face so reducing the thin 12-pixel bitmap does not drop strokes. It separates editor chrome from placements, renders single-title text forms, and gives page actions six full-width targets across two rows. The editor model drops an unreachable phantom action and confirms touch removal with Keep first. Continue/Shelf/Library/Lists still use their existing command renderers; the table cites the command executor where pixels are drawn.

`src/booksync/ui/widgets/Library.cpp` omits unknown account totals and shows explicit empty/unavailable copy. `src/booksync/services/Library.cpp` samples SD capacity only for requested Library windows, outside paint; the pinned SDK caches cluster measurements for 20 seconds. `ReadModel` overlays valid native count/capacity independently of account state while retaining explicit Off and saved account facts. `lib/hal/HalStorage.cpp:263` uses the verified SDK boolean measurement overload, returning `UINT64_MAX` on failure instead of falsely reporting an empty disk. Existing HAL callers were checked for invalid-measurement handling.

No new firmware heap allocation, framebuffer, font asset or SDK gitlink change. The existing Home workspace holds at most 24 extra bytes for capacity; fixed temporary text buffers remain at most 128 bytes. Rich test fixtures are native-simulator-only. No device or Orbify pin was touched.

## Capture evidence

`/private/tmp/claude-501/-Users-temporalis/c9178628-fdf5-46d3-a4c3-904de2daad4d/scratchpad/fx/X4-012-UI/captures/par-W/index.html`

The index contains 202 triptychs and X3 editor supplements. Before overview captures show the actual old starter layout, because the composed examples did not exist as installed pages. Before forced no-space/storage-error forms show the closest old generic-error state; exact forcing is newly covered by `editor_forms.py`. The smart-scope rows explicitly show the nearest built-in renderer as comparison, not evidence of the absent scope. Raw PGM captures, scenario logs/results and PNG crops are retained beside the index.

## Validation

- Frozen-source PlatformIO builds: `default`, `x4-pro`, `simulator-X3`, `x4-pro-simulator`, `x4-classic-simulator` — all PASS. The affected generated objects were rebuilt after the final caption adjustment.
- 124 focused host tests PASS: layout/editor 46, index/library 55, collection rendering/geometry 23.
- 14 focused simulator checks PASS: X3/Classic/Pro editor; touch error forms; geometry; pages; daily/statistics/records/Continue/collection widgets; three composed pages; Word lookup; capacity without counts. These include safe Keep/Remove, failed-write retention, restart, native destinations and Back, plus independent pixel checks for toolbar clearance, page columns, time-summary gutters and full list captions.
- All 22 widget capture scenario groups PASS; 427 raw after captures. The baseline has 420 captures from the unchanged base. The index includes 202 complete PNG triptychs; supplemental X3, Classic and capacity-only captures are retained alongside them. No capture sources are missing.

| Target | Firmware bytes | Free app-slot bytes | Static data/BSS bytes | Budget |
|---|---:|---:|---:|---|
| X3 / C3 X4 (`default`) | 6,405,856 | 147,744 | 92,444 | PASS (131,072-byte reserve) |
| X4 Pro | 6,213,568 | 340,032 | 153,704 | PASS |

Sizes come from `tools/ci/size_report.py` using each target's own log section. Static data/BSS is not measured runtime heap, stack headroom or PSRAM demand. Build logs, source checksums, size reports and scenario results are in the external capture directory's `validation/` and adjacent logs.

After capture approval, hardware verification belongs to the maintainer: on X4 Pro tap Settings in the Home header and open Home widgets, check the clear header/grid gap and six page actions, add a widget, move/resize it, open Remove and choose Keep/Back before confirming Remove, then test Reset/Keep and return Home. Check Library with an empty/populated SD and unavailable account: on-card/free capacity must come from the device while unknown account totals stay absent. On X3 enter Home widgets through Settings and exercise Add/No space/Keep/Remove/Reset/failed-save/Back. Restart and confirm saved placements survive. No cache reset is required; this changes no EPUB or binary layout format. Real-device verification is intentionally pending; no devices were accessed.
