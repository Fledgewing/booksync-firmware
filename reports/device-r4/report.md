# 0.12 refresh port, round 4

Implementation: `7b67b3800` on `dev/0.12-device`, based on `0d9b3992a`.
Source reviewed read-only: Orbify #308 through `401989b3`, including `fdbabb07`, `0363e618` and `401989b3`.

| Item | Defect present on 0d9b3992a? | 0.12 implementation / proof | Regression evidence |
|---|---|---|---|
| One saved warm restart, Preparing before memory pause | Yes | `src/booksync/storage/RefreshControl.h:108` persists Requested/Spent/Pending; `src/booksync/system/LibrarySync.cpp:65` and its poll gate wait for a painted Preparing frame and 750 ms. Exact catalog/TLS owners reserve before fonts/network on the resumed boot. | `OneDurableWarmRestartThenPreparingBeforeMemoryPause`, marker failure/cancel, queued/active cancellation and ordinary interrupted-boot tests; two real simulator processes per profile exit 75 then 0. Preparation integration contract fails on the baseline. |
| Durable page resume, prior complete generation retained | Yes | `src/booksync/storage/ProjectionStore.cpp:310`, `src/booksync/storage/Index.cpp:120`, `src/booksync/server/bookorbit/Catalog.cpp:94` checkpoint synced unpublished streams after envelope/framing validation. BCP5/BSI3 allow an ignored physical tail beyond the committed prefix. | `Row7600ResumesWithoutReplacingPublishedGenerationOrRewritingPrefix`, every-publication-operation power cuts, failed checkpoint head, foreign-owner copied checkpoint; actual production cursor benchmark resumes at 7600 and fails baseline's restart-at-zero assertion. |
| Start over resumes valid stage; bypasses quarantine | Yes | `src/booksync/system/LibrarySync.cpp:430`, `src/booksync/server/bookorbit/LiveSync.cpp:466`: valid same-owner stages retain checkpoints and the held request’s spent latch. Quarantined pointers are retired under durable bypass before repair is authorized. | Valid-stage Start over cannot rearm restart; rejected inventory/metadata enumeration quarantines before retry; stage-only bypass keeps complete catalog; foreign checkpoints and foreign active-quarantine repair are rejected. |
| Real counters, named steps, smoothed ETA, progress never decreases | Yes | `src/booksync/server/bookorbit/LiveSync.cpp:180`, `src/booksync/services/RefreshProgress.h:69`, `src/booksync/system/RefreshScreen.cpp:107`. Counters come from acknowledged durable pages; weighted overall percentage retains a persisted maximum. ETA uses elapsed real row samples, an EWMA and bounded upward adjustment; unknown totals have no invented estimate. | Real-sample/idle/wrap/resume test and burst/overflow test; production integration contract fails on baseline. Native captures use a reopened 7600-row checkpoint, production screen and production memory-preparation controller. Touch labels contain no button hints. |
| Round 9(a): unbounded publication / failed allocation into STL writes | **No** in the 0.12 bulk publisher | Existing fixed row/index streams and reusable owners already avoid whole-library STL publication. Checked sync-owner allocation failures now return Memory at `src/booksync/server/bookorbit/LiveSync.cpp:466`. No growing author collection is introduced. | Both baseline and new code complete the actual three production catalog joins with 10,020 different authors under a **49,152 B** C++ allocation cap: baseline peak 39,688 B, new peak **44,184 B**. A 24,576 B cap rejects the fallible owner before any publication write. Production admission test verifies terminal Memory rather than repeated launch deferrals. |
| Round 9(b): quarantine actual boot authority before decode | Yes: boot recovery read physical catalog/index files without a persistent crash bypass | `src/main.cpp:1767`, `src/booksync/storage/RefreshControl.h:96`, `src/booksync/storage/ProjectionStore.cpp:195` and `:225`. BRC2 guards the actual physical index/catalog decode, including writer recovery; records the affected namespace; active bypass is durable before decoding. A failed guard write blocks decoding for that boot. | Poison actual catalog files, reboot twice, verify no decode; failed bypass publication remains blocked after storage recovers; foreign account cannot clear an active quarantine. Boot integration contract fails on baseline. |

The baseline negative controls use the exact detached `0d9b3992a` tree. The resume control executes its original production code and fails at the cursor assertion. Preparation/progress/quarantine controls inspect the original production wiring and fail the missing-gate assertions; their new runtime behavior is separately exercised by the host and two-process simulator tests.

235 cases in 11 touched host suites pass. All nine refresh CTest checks pass, as does the existing device sizing/navigation test and the server boundary check. The UI boundary check still reports eight existing errors (generic private-symbol collisions and the existing Settings label include); all eight also occur on the baseline. The previously uninventoried fixed TLS arena is now inventoried. No guard was weakened.

Device sizes, Settings destinations, shared presentation metrics and existing footers are unchanged. X4 Pro paints progress at durable page boundaries with a five-second display throttle. C3 preserves its last truthful static frame while its framebuffer is parked for networking and refreshes when display ownership returns; it cannot paint live counters while that RAM is borrowed. Runtime heap and device throughput have not been measured. `refresh-stack.txt` records compiler stack evidence: C3 checkpoint resume has a bounded 1,216-byte static frame (including checkpoint reset/codec temporaries) within the 6 KiB worker. It returns before HTTP parsing, so its frame does not overlap the streaming parser’s frame; row/index scratch remains in the owned heap workspace. Hardware stack high-water is still unmeasured.

## Firmware verification

| Profile | Firmware bytes | Free OTA-slot reserve | Static RAM | Build + measure.py |
|---|---:|---:|---:|---|
| x4-pro | 6,370,832 | **182,768 B** | 163,800 B | PASS |
| x4-classic | 6,228,000 | **325,600 B** | 160,104 B | PASS |
| default | 6,363,696 | **189,904 B** | 100,300 B | PASS |

All three builds use existing installed toolchains with network access denied. `tools/ci/measure.py` runs against each actual image, including partition/map/stack/retired-writer checks. Reserves above are free OTA-slot bytes, not runtime heap. Original report directories and logs are restored after measurement.

X4 Pro `firmware.bin` and `firmware.bin.sha256` are copied and verified at `~/booksync-review/dl/dev012-r4/`.

SHA-256: `da5eb36631e7bae4716b00d763fbc5864cad7f65d24768c16669b4db724562fc`. The image embeds implementation commit `7b67b3800408add6e41b4b063309dcf0daad1355`; the later validation/report commit changes no firmware source.

## 10,020-book host timing

`refresh_round4_benchmark.py` runs the production streaming cursor, projection/index codecs, inventory join and real receipt-binding lookup with OS-backed SD files. The server fixture has 250 padding bytes and a distinct author for every book. Firmware application C++ allocations are capped; fixture/server JSON and OS disk backing are excluded from that cap.

The SD cost model reuses the executable constants in `benchmarks/fix308-1010/full_sd_model.cpp`: 20 ms sync, 2 ms open, 0.2 ms lookup, 512 bytes/ms sequential I/O and two HTTP temporary-file passes with 20 ms final sync. The source model's JSON summary calls this 512 KiB/s, while its actual formula is bytes/512 per millisecond; this measurement follows the executable formula. The 0.12 HAL does not do the 0.11 whole-journal budget scan on catalog writes, so none is invented here.

- Uninterrupted, three catalog passes: **2,204.353 s** (about **36m45s**): SD model 2,192.818 s + host elapsed time 11.535 s. 459 requests, 153 manifest pages, 653,982,591 physical write bytes, 3,650 barriers.
- Interrupted after row 7600 and then resumed: **2,366.052 s total**, including the work before interruption and prefix validation. The first new manifest request is cursor **7600**. Total request count and bytes written equal the uninterrupted run; durable prefix validation adds reads rather than replaying its writes or requests.
- A single inventory/metadata pair models **734.398 s** (12m14s); this is not the three-pass refresh total.
- Distinct-author publication peaks at **44,184 B** of capped application C++ allocations (fixed checkpoint state adds 4,496 B to baseline's 39,688 B). This cap covers catalog owners/resolver/scratch; TLS, the rest of the app, and synthetic server/disk storage are outside this catalog-only allocation probe.

See `timings.json` and the checked-in benchmark for exact counters. The legacy `cpuSeconds` field is host elapsed execution (including OS I/O), not a CPU profiler reading. Host timing varies with machine load; the modeled SD cost is deterministic for these operations.

This models the **three inventory/metadata catalog passes used by 0.12**. It excludes authentication, real Wi-Fi/Tailscale latency, reading-history delivery, local book hashing, and copies/downloads. It is not a hardware or end-to-end sync measurement. The fixed-width 0.12 catalog writes about 654 MB over those three passes; that is why its modeled time differs substantially from 0.11's compact journal benchmark. Checkpoints add page barriers rather than per-row syncs or whole-generation replay. The prior complete generation stays published until metadata commit in every pass.

## Device-look evidence

| Profile | Progress | Preparing | Memory pause |
|---|---|---|---|
| X4 Pro, 480×800, touch | [Progress](../device-look/refresh/x4-pro/progress.png) | [Preparing](../device-look/refresh/x4-pro/preparing.png) | [Memory pause](../device-look/refresh/x4-pro/memory-pause.png) |
| Default, 528×792, buttons | [Progress](../device-look/refresh/default/progress.png) | [Preparing](../device-look/refresh/default/preparing.png) | [Memory pause](../device-look/refresh/default/memory-pause.png) |

These are native simulator panel captures from the production renderer, not redrawn mockups. Text inventories accompany each PNG. No physical device was accessed.

For later hardware verification: on C3 and X4 Pro, open Library → Sync now with an existing complete catalog, interrupt after a saved page, then retry/Start over. Expect the saved catalog to remain available and the same owner's stage to resume. Under memory pressure, expect Preparing, at most one warm restart, then Preparing followed by memory pause if pressure remains. Start over must bypass a quarantined stage and preserve books and reading journals. No EPUB cache reset is required; recovery retires only the relevant catalog/checkpoint pointers.
