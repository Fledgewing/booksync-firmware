# 0.12 normal sync: remote progress and incoming completion

Draft PR #137, `feat/012-sync-progress-all`. Normal sync refreshes each saved,
matched source once without moving native reading position. Remote 100% or
finished state uses the same local F20 completion transaction as end-of-book.

## Ownership and stack

Plain `git log --all -- <paths>` and the owning PR descriptions identify:

- #108 / `feat/f46c-live-phase-transports`: live lifecycle and Finish transports;
  merged as `6571f20a4`.
- #110 / `feat/f46c-library-sync`: live admitted Library worker, native evidence
  and closed-source inspection; merged as `58616fed5`.
- #111 / `feat/f46d-copy-scheduling`: verified copy scheduling in that worker;
  merged as `06e66e2fd`.
- This branch starts at #121 / `feat/012-c2-saved-settings`,
  `0432980576859847d81ff744ce9939d950138dce`. That branch already contains
  the merged owners above and stacks on #130 / `fix/booksync-serif-heading`.
  #121 contributes durable saved-change capacity/accounting. #115 is a Finish
  preview branch, not a missing live apply implementation; its adapter also
  explicitly disables `finishPhase`.

`freeink-sdk` is pinned at `f7fa9b6871192ea27d8aa37a03beaa749462c3ab`.
No SDK changes or gitlink advancement are needed by this change.

## Implementation and reused owners

- `docs/booksync/F18e.md:6` specifies the F15 sync-login GET, 404 absence and
  no App Attest; `F18e.md:30` specifies scoped durable publication. The earlier
  offline statement is superseded by `docs/booksync/F46c2.md:25`. The dedicated
  fetch direction now shares `NativeProgress::observe`, PositionStore and F19.
- `docs/booksync/F18d.md:13` owns scoped state and native token/manual guards.
  The sweep uses its read-only state query and durable history projection;
  existing outgoing lifecycle requests keep their guards and contents.
- `src/booksync/server/bookorbit/LiveSweep.cpp:99` walks saved files, bounded
  by `Index::MaxBooks`, verifies closed SHA/source authority and the retained
  F18a receipt, and fetches progress/state serially with reused workspaces.
  It runs before the lifecycle drain, and again after cold-source inspection.
  `ReadOnlyCache.cpp:6` deduplicates both traversals and read-only lifecycle
  requests with an independent per-run nonce and full scope/source tuple.
  Attempts are recorded before transport. Actual replies or already published
  projections are reused; no lifecycle phase acknowledgement is manufactured.
  Outgoing position/state mutations bypass the read-only cache.
- `MatchBindings.cpp:35` retains per-source lookup receipts from already
  confirmed F18a matches; its catalog walk backfills existing receipts,
  including multiple local editions of one remote title. The sweep enumerates
  saved files, rather than selecting a single catalog edition. F18a's existing
  match-check can add an association (`docs/booksync/F18a.md`), so the sweep
  skips unmatched files and logs their count. The existing lifecycle inspection
  and its match step remain unchanged.
- `src/booksync/services/IncomingFinish.cpp:92` recovers a local F20
  write-ahead intent before applying native completion. The native bridge at
  `src/booksync/reader/Completion.cpp:89` checks book/global counter identities,
  preserves unrelated stats and applies absolute totals idempotently. Recovery
  precedes another completion or global reset. `EpubReaderActivity.cpp:6001`,
  XTC end-of-book, book actions and the stats editor share this port.
  Incoming completion has **no outgoing-position prerequisite**; the original
  outgoing Finish barrier and its existing test remain intact. Incoming calls
  never un-finish a local book and do not create outgoing position captures.
- `src/booksync/services/ProgressView.cpp:14` reads the exact scoped
  PositionStore for Queries BookRows, Continue and the ReadModel native-history
  overlay. `PositionPolicy.cpp:12` compares timestamp, marker/redating and
  pending override, rather than choosing a larger percentage. A newer lower
  remote percentage is valid display evidence; native page/locator bytes stay
  unchanged. Native close observations and existing archived observations
  supply the scoped local comparison time. Unknown local time retains local
  progress rather than inventing freshness. BookRow flags are packed; clearing
  owned list rows in place avoids a C3 stack-sized temporary.
- `src/booksync/system/LibrarySync.cpp:78` retains the admitted worker,
  Wi-Fi hold, shared TLS/catalog tokens, memory floors and joined main-loop
  publication. Incoming native stats are published to Home through that existing
  joined invalidation; the worker never changes activities or renderer state.
- `LiveAdapter.h:59` stops the whole session on 401/403/429. The existing
  scheduler keeps sign-in and one-minute throttle states across manual/Wi-Fi/
  periodic triggers and clock wrap. `AuthRejection.cpp:29` additionally retains
  the rejected credential fingerprint across reboot. Only a credential change
  permits another transport attempt; raw credentials are never persisted in the
  rejection record. The existing translated sign-in problem feeds Library and
  the Sync widget. A failed rejection write is reported, never called durable.

All server protocol remains inside `server/bookorbit`. Library/UI consume only
neutral values and existing interfaces. No new screen, TLS client, framebuffer,
reader navigation, outgoing position intent or feature cut is introduced. The
sweep reuses separate 32-KiB wire and 24-KiB publication buffers, avoiding one
large contiguous allocation; projection scratch is optional and worker-owned.
Failure to allocate defers work or retains native display. No 0.11 branch changes.

## Reproduce

Complete documented host command, with automatic discovery of every host target,
all registered host cases, local HTTP scenarios, Python tests and three guards:

```sh
python3 tools/test/test-c2-host.py \
  --build-dir /tmp/booksync-progress-host \
  --out /tmp/booksync-progress-checks/full-host-final
cmake --build /tmp/booksync-progress-host --parallel 6
ctest --test-dir /tmp/booksync-progress-host --output-on-failure \
  --no-tests=error --output-junit /tmp/booksync-progress-checks/full-ctest.xml
python3 tools/test/test-ui-boundary.py
python3 tools/test/test-server-boundary.py
python3 tools/test/test-library-contract.py
```

Build profiles sequentially in one worktree; concurrent PlatformIO profiles can
remove one another's generated fonts. Firmware retains the 131,072-byte reserve:

```sh
pio run -e default
pio run -e x4-pro
pio run -e x4-classic
```

Run `python3 tools/ci/measure.py <profile>` with that exact build's log in
`reports/<profile>.log`; keep generated reports out of the commit.

For each of `x4-pro-simulator`, `x4-classic-simulator`, `simulator-X3`:

```sh
pio run -e <profile>
python3 test/simulator/library_progress.py <profile> /tmp/progress-<profile>
python3 test/simulator/sync_widget.py <profile> /tmp/widget-<profile>
python3 test/simulator/saved_changes.py <profile> /tmp/c2-<profile>
```

`library_progress.py` uses the actual admitted Library worker, live plugin and
native F20 bridge with a synthetic HTTP port. It checks repeated normal sync,
once-per-book fetch, absent progress, percentages, finished badges, a lower later
reply preserving local completion, duplicate completion and byte-identical native
position files. Two process-loss cases recover actual native book/global files
between the asymmetric transaction effects. Unit tests additionally cover N=25,
offline, full scope/revision/time/marker rules, no synthetic acknowledgements,
all local publication cuts, 401/reboot and 429 backoff. The original
`FinishTest.ConfirmedFetchCannotSatisfyOutgoingPositionBarrier` is unchanged.

## Results

The complete documented command passes: 120 executable targets, 2,367 host
CTest entries, 52 additional Python cases and five localhost HTTP scenarios;
every executable is exercised and no selected host case is skipped. The full
CMake build and unfiltered CTest pass 5,024 entries with zero failures. Eleven
pre-existing applicability/external-fixture skips remain: ten HTTP transport
parameter cases and the separately supplied Adobe font fixture.

All three guards pass with zero errors. UI checks include all 22 unchanged
rejection cases, isolated compile/link and two offline stub boots. Neither
`tools/test/boundary.py` nor rejection fixtures changed. All 14 new production
files have exact include lists and rationale in `module-layers.json`.
`test/ProgressSupport.cmake` supplies the actual new production dependencies to
existing host targets; it changes no test selection or guard policy.

The normal-sync row/badge and two native completion reboot cuts pass on Pro,
Classic and X3. Native TXT page/byte-offset files remain byte-identical. Dedicated
NativeProgress/NativeState contract cases prove 100% and finished route into the
incoming port without outgoing position proof, and a subsequent unread/lower
reply does not clear local completion. All 50 native application cases pass.

All 134 existing raw compatibility frames are byte-identical to the #121 base
with the same SDK/toolchain: Pro 47, Classic 47, X3 40. Intentional additions are
`normal-sync-progress.pgm` on each profile (Alpha 45%, Beta/Gamma Finished, Delta
without remote percentage), and the existing new sign-in widget frame on Pro
and Classic. No existing screen capture changed. Evidence is under
`/tmp/booksync-progress-checks/captures/{before,after,progress}`; the exact
comparison manifest is `captures/comparison-final.json`.

All firmware reserve, partition, map, stack and retired-writer measurements pass.
The application slot is 6,553,600 bytes; the minimum free reserve remains 131,072.

| Profile | Binary bytes | Free bytes | Above reserve | Linked static RAM |
| --- | ---: | ---: | ---: | ---: |
| X3 / C3 X4 (`default`) | 6,405,424 | 148,176 | 17,104 | 94,468 |
| X4 Pro | 6,339,152 | 214,448 | 83,376 | 157,808 |
| X4 Classic | 6,052,624 | 500,976 | 369,904 | 154,112 |

X3's total cost against the freshly rebuilt #121 stack base is **20,384 flash
bytes** (base 6,385,040), plus 56 linked static-RAM bytes (base 94,412). Against
this PR's authentication-only prerequisite, the additional feature costs 19,312
flash bytes. Features, fonts, profiles and the reserve are retained.

Largest positively changed named text symbols in X3's LTO image are the sweep
body (1,840 bytes) and sweep owner (1,022), `LiveAdapter::synchronize` (+1,202,
including persistent auth handling), `ProgressView::apply` (1,000), native
`reader::setCompleted` (762), `LocalReading::save` (526), and
`ReadOnlyCache::save` (490). `Queries::validRow` also becomes an 840-byte outlined
symbol. These are symbol observations, not an additive attribution: LTO moves
inlined code between symbols. The measured whole-image delta above is the
actual flash cost; strings, helpers and changed inlining account for the rest.
No runtime ESP32 heap/stack or PSRAM measurements are claimed from host results.

Logs, JUnit, target coverage and HTTP evidence are in
`/tmp/booksync-progress-checks/full-host-final`, with full CTest in
`full-ctest.xml`. Per-profile size/section/symbol/map/stack/input receipts are in
`/tmp/booksync-progress-checks/measured`. Generated evidence and the user's
existing `reports/` directory are kept out of the commit.

## Remaining integration

Book details is separate unmerged #134 and absent from this base; it must consume
the same scoped display projection when integrated. This PR does not implement
that separate screen. Existing F19 reader movement/consent activation is outside
this change; normal sync writes no native position and cannot bypass consent.

No devices were accessed. Later hardware verification: on X3, Pro and Classic,
normal-sync saved matched books with older/newer local observations, remote 100%,
remote finished and remote lower progress; check Library/Continue and Home stats,
unchanged reader position, Wi-Fi deferral while reading, reboot after rejected
sign-in, credential rotation, and interruption between book/global completion.
Preserve current/backup evidence for recovery; no EPUB cache reset is required.
