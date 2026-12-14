# Device 0.12 refresh, round 5

Implementation: `376cc6e83a1124981f299fb05fb7a74424b94eee`; reviewed baseline: `a041dfd6c`. Firmware and simulator receipts below identify the implementation revision. No device was accessed. Builds used installed toolchains with network access denied; the SDK pin is unchanged.

| Review item | Defect present? | Fix | Regression evidence |
| --- | --- | --- | --- |
| 1. Catalog write amplification and time | Yes. Fixed-width records repeated unused field capacity, and each verification pass rewrote every payload. | `src/booksync/storage/ProjectionStore.cpp:574` seals durable payload boundaries; `:587` compares compact encoded rows with published payloads; `:600` appends only changed payloads. `src/booksync/storage/Index.cpp:227` writes 32-byte generation references. | `CompactDeltaReusesPayloadAndWritesOnlyChangedRows`, deletion/reordering, alternate-pack rollover, failed-seek/power-cut tests, historical r4 pending-stage migration, and real cursor/codec benchmark. Original r4 fails the same 600-second budget at 2,205.878 seconds and writes 653,982,591 bytes. |
| 2. Contradictory counters, percent, ETA | Yes. A metadata counter and phase percentage/ETA described different work. | `src/booksync/services/RefreshProgress.h:92` maps all passes into one nondecreasing percentage; `src/booksync/system/RefreshScreen.cpp:115` explicitly labels numbered step, step counter, and overall percentage. No ETA is shown: phase timing cannot support a reliable whole-refresh estimate. | `OverallAndThreeStepCountersCannotBeMistakenForOnePhaseEta`, nonregression/retry/new-refresh tests, production-rendered progress regression. The new presentation and fresh-attempt checks fail on r4. |
| 3. Duplicate Back action | Yes on touch. | `src/booksync/system/RefreshScreen.cpp:22` chooses action count by device convention; `:123` draws the Back header on touch and a plain title on button devices. | `BookSyncRefreshBackPresentation` checks both production-rendered profiles and fails on r4. Touch has the header Back only; default has the focused Back action and normal physical-button hints. |
| 4. Unhelpful memory pause | Yes. | `src/booksync/system/RefreshScreen.cpp:145` displays translated paused/no-loss guidance and explains that Start over resumes a sound checkpoint, starts fresh if damaged, and retains the saved library. English source: `lib/I18n/translations/english.yaml`. | `BookSyncRefreshMemoryPresentation` checks actual wrapped screen text on both profiles and fails on r4. Existing lifecycle tests verify valid-stage resume and durable quarantine bypass. |
| 5. Eight UI boundary errors | Yes, reproduced on the original tree. | `tools/test/boundary.py:151` classifies declarations instead of mistaking qualified calls and member initializers for product declarations. `src/booksync/interface/SettingsMenu.h` exports neutral label tokens; `src/booksync/system/Bootstrap.cpp:145` maps them to I18n IDs outside UI. UI destination names no longer collide with private product types. | Original guard/tree gives eight errors. Current guard is green; all 25 negative guard unit tests pass, including a new classifier test that fails against the old guard. UI-only compile/link and both offline stub boots pass. No guard exemption or whitelist was added. |

## Write path and crash safety

BCP6/BSI4/BSD4 use bounded, variable-length payloads in two append-only packs, with small generation reference maps. A byte comparison follows hash checks, so a collision cannot reuse changed content. New rows and changed rows append once; unchanged rows refer to existing payloads. All three inventory/metadata validation pairs remain because delivery and copying can change the final catalog, but they no longer rewrite full payloads. The second projection is also used for copy discovery.

The prior complete generation stays published until the incoming payload, map and scoped metadata are durable and the publication head commits. Checkpoints seal payloads to 512-byte sector boundaries before later appends. Resume validates the durable prefix without rewriting it. Above 32 MiB, compaction writes the incoming generation into the alternate pack while keeping the published pack intact. Historical BCS1 pending stages finish in their old format before subsequent generations migrate. The fixture is produced by the actual r4 writer. No full-library STL aggregation or per-row temporary allocation was introduced.

## 10,020-book measurements

Same SD-model constants as r4: 512 bytes/ms sequential I/O, 20 ms sync, 2 ms open, 0.2 ms lookup, two HTTP temporary-file passes and 20 ms per request. Production streaming cursor, inventory join, receipt lookup, and both storage codecs execute under a 49,152-byte application allocation cap. Fixture JSON and OS file implementation allocations are outside that application cap.

| Run | Modeled SD time | Host elapsed component | Total modeled refresh | Physical bytes written | Peak capped app allocation |
| --- | ---: | ---: | ---: | ---: | ---: |
| r4 baseline | 2,192.818 s | 13.061 s | 2,205.878 s (36m46s) | 653,982,591 | See original baseline receipt |
| r5 fresh | 551.561 s | 5.656 s | **557.216 s (9m17s)** | **7,283,364** | **44,648 B** |
| r5 interrupted/resumed at 7,600 | 556.029 s | 6.020 s | **562.049 s (9m22s)** | **7,283,364** | **44,648 B** |
| r5 repeated budget check | 551.561 s | 6.231 s | 557.791 s (9m18s) | 7,283,364 | 44,648 B |

Both targets pass: total modeled time <=600 s and writes <=100,000,000 B. All three passes execute (459 requests, 153 manifest pages); the resume receipt reports firstResumed=7600. The model covers bulk catalog refresh, matching r4; it does not measure hardware or end-to-end network/authentication, reading-history delivery, local hashing, downloads, or copies. The `cpuSeconds` receipt field is host wall-clock elapsed, including host file I/O, rather than CPU profiling time. Raw metrics: [timings.json](timings.json).

## Validation

304 focused host cases across 12 suites pass; all 15 selected CTest checks pass. UI and server boundary checks and device sizing checks pass. Settings retain the exact seven/eight destinations and 44-pixel native rows. Negative controls ran against the detached original r4 tree, not a hand-constructed approximation. Receipts include the original 8-error guard output and failing original-code timing, screen, classifier and fresh-progress checks.

Generated I18n/build files, firmware binaries and toolchain output are excluded from source commits. The only device-look changes are the requested refresh screens. Settings, device-first sizing and footer conventions are preserved.

## Firmware builds and flash reserve

All three installed-toolchain builds and `tools/ci/measure.py` checks pass. Reserve means unused application-slot flash, not runtime heap. Linked static RAM does not include heap, stacks or PSRAM demand.

| Profile | Firmware bytes | Flash reserve | Linked static RAM | Result |
| --- | ---: | ---: | ---: | --- |
| x4-pro | 6,379,424 | 174,176 B | 163,816 B | PASS |
| x4-classic | 6,236,304 | 317,296 B | 160,120 B | PASS |
| default | 6,373,088 | 180,512 B | 100,300 B | PASS |

Source and checksum receipts: [matrix.json](matrix.json). Pro binary and `firmware.bin.sha256` are copied and independently verified in `~/booksync-review/dl/dev012-r5/`.

Pro SHA-256: `a0b4ca4147e495a1d35da407640c4bd464d7ed6f7ad049be9d97449b8c9d5049`.

## Device-look screenshots

Production renderer captures, with native simulator capability profiles matching the two devices:

| State | x4-pro | default (X3/Classic buttons) |
| --- | --- | --- |
| Progress | [progress.png](../device-look/refresh/x4-pro/progress.png) | [progress.png](../device-look/refresh/default/progress.png) |
| Preparing | [preparing.png](../device-look/refresh/x4-pro/preparing.png) | [preparing.png](../device-look/refresh/default/preparing.png) |
| Memory pause | [memory-pause.png](../device-look/refresh/x4-pro/memory-pause.png) | [memory-pause.png](../device-look/refresh/default/memory-pause.png) |

Companion `.txt` files contain the actual rendered labels. [native-results.json](native-results.json) pins the program and image hashes to the implementation commit and records the real two-process one-time-restart check (exit 75 then 0). The progress capture uses a durable 7,600-row stage and the production progress calculation, rather than independent screenshot numbers. Both profiles' screen checks pass; all six images were visually inspected.

## Hardware verification to perform separately

On X4 Pro and X3/Classic, open BookSync → Sync now against a large test library. Confirm the numbered step, its count and overall percentage stay consistent, with one device-appropriate Back action. Interrupt after the 7,600-row checkpoint, reboot, and confirm refresh continues from that checkpoint while the previous complete library remains usable. Exercise a controlled memory-pressure run: Preparing appears before the single recovery restart; a subsequent pause explains that nothing is lost and Start over resumes the saved stage. A quarantined stage must instead start fresh while retaining the complete library. No cache reset is required for the supported r4-to-r5 stage migration. These are proposed device checks, not claimed hardware results.
