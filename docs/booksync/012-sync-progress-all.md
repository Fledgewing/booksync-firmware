# 0.12 all-device-book progress sync: draft investigation and prerequisite

This branch is **not the completed all-book progress/Finish feature**. It supplies
session-wide authentication/throttle handling needed before expanding normal sync.
The remaining acceptance gaps below are intentionally explicit. No 0.11 branch,
device, tag, release, merge, or server-specific caller outside the plugin changes.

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
No SDK changes or gitlink advancement are needed by this prerequisite.

## What already exists, and what this change does

`docs/booksync/F18e.md:6` defines the sync-login GET route, distinct 404/absent/zero
values, and no App Attest. Its earlier offline statement at line 21 is superseded
by the explicit live activation in `docs/booksync/F46c2.md:25`. F18e publication
is scoped, checkpointed and does not change the native reader (`F18e.md:30`).
`docs/booksync/F18d.md:13` defines state scope, manual-status and token guards.

`src/booksync/system/LibrarySync.cpp:73` still owns Wi-Fi, TLS/catalog admission,
worker launch/join and main-loop publication. `src/booksync/server/bookorbit/LiveSync.cpp:251`
already walks saved sources, bounded by `Index::MaxBooks`, and drives their
inspection journals through F17 and the F18d/F18e handlers. The scan does not need
another client or a vendor call from Library or UI. `NativeProgress.cpp:94`
normalizes the reply and calls F19 `PositionSync::observe`.

The added private `SyncHttp` borrows the existing port. A 401, 403 or 429 stops
transport for the whole admitted run, including subsequent books, catalog calls,
streaming writes and copies. The worker checks that session stop alongside its
existing account/admission checks. `LiveAdapter::synchronize` cannot return a
successful result after one of those statuses.

The neutral worker result crosses LibrarySync's joined-worker boundary. The
scheduler suppresses manual, Wi-Fi and periodic retries after rejected sign-in
until the account ticket/credential epoch changes. A throttle imposes a fixed
60-second delay from completion, including across `millis()` wrap; manual Sync
cannot bypass it. This does not interpret a Retry-After header. The latch is
in-memory and is reset at reboot; persistent rejection across reboot remains a
gap if "never retry" includes a newly booted session.

Library publishes a scoped sign-in problem in the existing catalog status and
Sync widget, using the existing translated “Sign in again” string. Successful,
offline, missing-progress and other existing states retain their presentation.

The wrapper adds scalar metadata and one borrowed reference, with no new heap
allocation, TLS client, framebuffer or task. Admission/memory floors and TLS
session ownership remain with the existing worker and HAL. The handler still
sends only its existing lifecycle work; this prerequisite adds no outgoing
position or Finish operation.

## Unclosed acceptance gaps

1. **Finish is not live.** `src/booksync/server/bookorbit/LiveAdapter.h:151` explicitly returns Unavailable from
   `finishPhase`; `docs/booksync/F46c2.md:27` records the absent native intent,
   outgoing-position proof and apply ports. The current end-of-book
   `EpubReaderActivity.cpp:5994` updates native stats through `setBookCompleted`,
   rather than F20. `Finish.cpp:98` requires an outgoing position capture, and
   `test/host/finish/FinishTest.cpp:263` explicitly proves a confirmed fetch
   cannot satisfy that barrier. A safe incoming-completion port must be added to
   F20 and shared with the native end-of-book flow, with crash-safe/idempotent
   stats and Home publication. This draft does **not** mark remote 100% or remote
   finished locally, and does not claim the monotonic finished rule is met.
2. **Every-book, exactly-once fetching is not established.** Existing inspection
   skips a source with queued uncertain native work (`LiveSync.cpp:321`), and
   F18e requires the preceding match/state acknowledgements. An unmatched source
   cannot reach its GET. A successful native drain can also be followed by a
   fresh inspection for the same source. A dedicated read-only sweep/dedup
   integration is still needed; no synthetic phase acknowledgement was added.
3. **Progress presentation is not connected.** `Queries.cpp:555` gets BookRow
   progress from the index; `ReadModel.cpp:485` overlays native history;
   `services/widgets/Continue.cpp:54` uses personal/native progress. They do not
   consume the scoped PositionStore remote percentage. Comparing freshness must
   retain the exact source and F19 timestamp/marker rules, not simply choose the
   larger percentage or overwrite local page counts. Book details belongs to
   separate unmerged #134 and is absent from this base. This draft reports that
   UI gap instead of claiming a new percentage is displayed.
4. Consequently the requested sync-to-Library-row percentage/finished-badge
   simulator acceptance and the remote-100/finished-state/keep-local-finished
   feature tests are **not implemented**. Existing F18e projection and F20
   barrier tests do not substitute for those end-to-end requirements.
5. The existing F19 reader Yes/No movement integration is also explicitly absent
   in `F46c2.md:25`. This draft changes no position, locator, consent or reader
   path. It cannot claim a live prompt test that the base does not support.

## Reproduction and evidence

Run the complete documented BookSync host command (including all three guards):

```sh
python3 tools/test/test-c2-host.py \
  --build-dir /tmp/booksync-progress-host \
  --out /tmp/booksync-progress-checks/full-host-final
```

Also build the entire native CMake tree and run unfiltered CTest:

```sh
cmake --build /tmp/booksync-progress-host --parallel 6
ctest --test-dir /tmp/booksync-progress-host --output-on-failure \
  --no-tests=error --output-junit /tmp/booksync-progress-checks/full-ctest.xml
```

Firmware commands, with unchanged 131,072-byte application reserve:

```sh
pio run -e default
python3 tools/ci/measure.py default
pio run -e x4-pro
python3 tools/ci/measure.py x4-pro
pio run -e x4-classic
python3 tools/ci/measure.py x4-classic
```

Final results (all source and tests frozen before the final runs):

| Check | Result |
| --- | --- |
| Complete documented BookSync command | PASS: 117 executables, 2,350 CTest entries, 52 extra Python tests, five local HTTP scenarios, zero skips |
| Unfiltered CMake build and CTest | PASS: 5,006 registered entries, zero failures; 11 existing conditional skips |
| UI boundary | PASS, zero errors; all 22 unchanged rejection cases, isolated UI compile/link and two offline boots |
| Server boundary | PASS, zero errors |
| Library contract | PASS, zero errors; includes pre-catalog auth problems and stale-epoch rejection |
| Simulator compatibility captures | 134 existing raw frames byte-identical; two additional sign-in frames |
| Firmware reserve/map/stack/retired-writer gates | PASS on all three profiles |

The 11 unfiltered CTest skips are ten transport-parameter applicability cases
(five in each HTTP downloader target) and the optional supplied Adobe-font EPUB
fixture. Their unchanged `GTEST_SKIP` conditions live in
`test/http_downloader/HttpDownloaderTest.cpp:69,1059,1224,1251,1349` and
`test/adobe_font_obfuscation/AdobeFontObfuscationTest.cpp:185`. The external
`CROSSINK_ADOBE_FONT_FIXTURE` was not supplied. No new skip, filter or exemption
was added. These skipped entries are not counted as executed passes.

The added F18e contract exercises 16 independent exact-source publications
through the real F17 journal, including restarts between fetch and publication,
one GET per publication, no PUT and unchanged payload/checkpoint bytes. That
handler-level case does **not** establish the missing normal-worker all-book
traversal/dedup acceptance. Additional tests cover whole-run rejection/throttling,
neutral worker-result propagation, wrap-safe backoff, credential renewal,
selection toggles, reading cancellation, older-account results, translated status
projection and retaining write-attempt evidence after 429.

| Profile | Image bytes | Free app-slot bytes | Above reserve | Static RAM bytes |
| --- | ---: | ---: | ---: | ---: |
| X3 / C3 X4 (`default`) | 6,386,112 | 167,488 | 36,416 | 94,444 |
| X4 Pro (`x4-pro`) | 6,319,840 | 233,760 | 102,688 | 157,792 |
| X4 Classic (`x4-classic`) | 6,033,696 | 519,904 | 388,832 | 154,080 |

The X3 baseline is the same base revision built in a separate plain-git worktree,
with the same installed packages, pinned SDK and unchanged build matrix:
6,385,040 image bytes and 94,412 static RAM bytes. This draft therefore costs
**1,072 image bytes and 32 static RAM bytes** on X3. No feature, linker retention
root, capability, SDK configuration or reserve was removed or reduced.
An earlier cached X3 measurement was discarded after its TLS symbols revealed
a different SDK cohort; it is not used for this comparison.

Largest positive final C3 symbol deltas (GCC clone suffixes normalized):

| Symbol | Added bytes |
| --- | ---: |
| `publishSyncProblem` | 132 |
| Library worker completion `poll` | 116 |
| `SyncHttp::openStream` | 94 |
| `librarySyncTick` (inlined scheduling) | 88 |
| `SyncHttp::open` | 82 |
| `OfflineLibrary::catalogSummary` | 68 |
| `SyncHttp::openBinary` | 64 |
| `SyncHttp::observeRequest` | 60 |
| `SyncHttp::finish` / new vtable | 52 each |

Whole-image cost also includes other small code/data changes, link folding and
alignment, so individual symbol deltas do not sum to the padded image delta.
These are linker/static measurements, not physical heap or stack watermarks.

Capture coverage is 30 Library fixtures, nine C2 fixtures and eight existing
Sync-widget fixtures per X4 profile; X3 has the same Library/C2 fixtures and one
widget-off fixture (47 + 47 + 40 = 134). The only additional screens are
`x4-pro-simulator/sign-in` and `x4-classic-simulator/sign-in`. There are no new
percentage/finished frames because those integrations remain missing. The
expanded sign-in scenario fails on the unmodified X4 base because that capture
is absent; the prior eight states are still produced for comparison.
These fixture captures are not a substitute for live sync-to-row acceptance.

Native builds and the widget scenarios:

```sh
pio run -e x4-pro-simulator
pio run -e x4-classic-simulator
pio run -e simulator-X3
python3 test/simulator/sync_widget.py x4-pro-simulator /tmp/booksync-progress-checks/captures/after/x4-pro-simulator
python3 test/simulator/sync_widget.py x4-classic-simulator /tmp/booksync-progress-checks/captures/after/x4-classic-simulator
python3 test/simulator/sync_widget.py simulator-X3 /tmp/booksync-progress-checks/captures/after/simulator-X3
```

`test/simulator/saved_changes.py <profile> <output-directory>` supplies C2's nine
real journal/service/owner scenes and geometry checks. The unchanged catalog
fixture is run through the native program with `BOOKSYNC_CATALOG_CAPTURES` and
`BOOKSYNC_KIT_GEOMETRY` directed into the evidence directory. Before programs
come from the base worktree. `PLATFORMIO_BUILD_DIR` selects a baseline program
for the widget/C2 harnesses without replacing the current worktree's program.

Evidence root: `/tmp/booksync-progress-checks/`. It contains full-command and
unfiltered CTest logs/JUnit, sanitized local HTTP fixture reports, per-profile
reserve/map/frame evidence under `measured/`, firmware hashes, C3 symbol deltas,
program hashes, source hashes and before/after raw-frame/PNG identity receipts.
Images were compiled from the tested working tree before the final commit;
their embedded revision string records the base plus dirty state. The source
hash receipt identifies the tested code; these are not release artifacts.
No new production/test translation units are introduced. Existing exact include
lists in `module-layers.json` remain unchanged; the adapter/scheduler rationales
now explain the added responsibilities. `boundary.py` and rejection fixtures are
unchanged, with no exemptions.

## Hardware follow-up, maintainer only

On X3/C3 X4, Classic and Pro, sync a synthetic saved library with valid sync
credentials, then reject the login and expect “Sign in again” in Library. Manual
Sync, Wi-Fi cycling and the periodic cadence must make no new request until a
new login epoch. Inject 429 and expect no requests for at least one minute;
opening a reader still defers the retry. Test while offline and restart around
journal checkpoints; local reading positions must be unchanged. Inspect internal
free heap/largest block and worker stack watermarks, plus S3 PSRAM metrics.
No EPUB cache reset is needed. Remote completion/finished-badge acceptance must
wait for the missing integration above; this is not hardware acceptance.
