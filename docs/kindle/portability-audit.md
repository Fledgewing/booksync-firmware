# Kindle 0.13 foundation portability audit

This is the historical foundation audit. The current BASIC composition, durable
progress and supervisor are described in [daemon.md](daemon.md); the unsupported
features listed below describe the audit baseline rather than current host scope.

Audited 2026-12-04 from `origin/dev/0.12-device` at
`8f09e6dbccdabfcf1bf4a8fbbe567542da372dce`, not the older study's slice commits.
SDK gitlink: `1bcdf48d765ddfaabd4c512da7dc00defe27e645`.
The complete approved-direction `Orbify/docs/design/kindle/DESIGN.md` informed
scope; this work is only the explicitly requested host K1/K3/K4 foundation.
No support floor, route/Tailnet policy, vault policy, account coverage, UI,
launcher, device operation, shipped capability cell, or persistent compatibility
promise is selected here.

## Findings and evidence

The services are substantially reusable **source**, not a ready Kindle daemon.
The native probe compiled 100/110 translation units: 99 byte-unchanged service/store
sources plus the small FilePublish platform branch added here. The probe uses
AppleClang/C++20, no exceptions, real POSIX HAL headers, and no ESP/Arduino/FreeRTOS
stubs. Syntax success is not full linking, operation parity, old-ARM compatibility,
or measured memory/latency. Every translation unit is listed below, including
failures. Header-only interfaces are assessed through their actual consumers.

| Classification | Evidence | Port/reuse consequence |
|---|---|---|
| Unchanged policy and bounded value projections | `src/booksync/services/Clock.cpp:4`, `services/Account.cpp:2`, `services/PositionPolicy.cpp:2`, `services/Queries.cpp:2`, `services/ReadModel.h:14` (all paths under `src/booksync/`) | Pure policy/projection implementations compile without OS emulation. Supply worker scheduling, native evidence and bounded frozen sources; never move scans to paint. |
| Unchanged owner and lifecycle policy over storage | `src/booksync/services/SyncOwner.h:25`, `services/SyncOwner.cpp:35`, `storage/LifecycleJournal.h:26` | Existing single-owner token/atomic guard and phased journal survive process restarts when composed with POSIX storage and a process lock. Linked in the new host target; guard and five-phase persistence execute in tests. No HTTP transport is implied. |
| Unchanged flat stores/index over a platform implementation | `src/booksync/storage/Index.cpp:85`, `:113`, `:146`; `storage/LifecycleJournal.cpp:150`; `storage/FilePublish.h:4` | Services already use HalStorage/FsFile. Reimplement that contract at the host include boundary rather than introduce a second storage service API. All 21 store translation units compile; journal and index link and execute with real POSIX files. |
| File publication needs a real platform barrier | `src/booksync/storage/FilePublish.cpp:52`, `:215`; `host/kindle/platform/HalStorage.cpp` | Shared source gets only a `BOOKSYNC_POSIX` directory-sync branch. Existing validation, staging/backup selection, file sync, rename sequence and uncertain-publication semantics are retained. The firmware branch preprocesses identically to the audited base. |
| Time/entropy already have injection seams | `src/booksync/services/SyncWork.h:14`, `:16`; `services/BookFileAccess.h:8`; `services/LocalLibrary.h:26`; `services/Clock.cpp:4` | Host monotonic u32/u64 clocks, wall epoch seconds and entropy match existing callbacks. No duplicate Library API. Raw OS wall time does not prove trusted provenance; composition must establish clock validity before binding to verified-time consumers. |
| Read model/native evidence needs different sources, not a reader-engine transplant | `src/booksync/services/ReadModel.h:14`, `services/HistorySource.h:2`, `services/NativeHistory.h:7`, `storage/Identity.h:9` | Preserve opaque adapter/account aliases, independent book/edition UUIDs and exact revisions. KOReader XPointer/native stats ingestion and Android semantic parity still require K5/K6 fixtures. Do not translate into firmware locators or numeric server IDs. |
| Download/catalog/copy/series policy still crosses hardware admission | `src/booksync/services/DownloadJobs.h:7`, `CatalogJobs.h:6`, `CopyJobs.h:3`, `SeriesQueue.h:3`, `SeriesFlow.h:4`; `system/Admission.h:8`, `:53`, `:63` | Five units fail through the Tailnet admission include. Port cancellation/worker/resource admission away from firmware display/network leases before claiming unchanged Linux execution. HTTP/TLS, proxies, CA/redirect rules remain adapter transports, not IPC features. |
| Cover decoder/jobs require a codec/dependency port | `src/booksync/services/CoverDecode.h:4`, `CoverJobs.h:2` | Two units fail on JPEGDEC. Audit bounded decode and allocator behavior; do not copy decoder stubs or promise image support from host compile tests. |
| Hash/compressed native-provider code needs platform/dependency selection | `src/booksync/services/PersonalReading.cpp:16`, `:27`, `:143`; `SavedNativePassages.cpp:6` | SHA selection currently keys off SIMULATOR, not a production POSIX build. One unit needs an explicit supported crypto port; one needs bounded decompression/native source composition. Do not globally define SIMULATOR to hide these dependencies. |
| Firmware Library composition needs replacement below its public interface | `src/booksync/services/Library.cpp:2`, `:3`, `:33`; `src/booksync/interface/Library.h:48` | One unit fails its device capability configuration first and also depends on bitmap/native SD sources. Retain the public Library semantics; new Lua transport belongs underneath Library. This slice does not claim to instantiate the complete firmware Library on POSIX. |
| ESP/Arduino/FreeRTOS-bound implementations stay out | `src/booksync/system/Worker.cpp:13`, `:68`; `system/Memory.cpp:18`; `system/LibrarySync.cpp:4`, `:21`; `system/SettingsSecurityRuntime.cpp:26`, `:101`; `system/Bootstrap.cpp:32` | Replace platform composition/scheduler/display admission, NVS/device secret and native reader hooks; do not compile them into the daemon. Worker has a simulator thread branch, which does not establish production orphan/suspend behavior. |
| Adapter transport and authentication remain isolated | `src/booksync/services/ServerAdapter.h:2`, `AuthAdapter.h:2`; `src/booksync/server/bookorbit/` | Shared services depend on neutral interfaces. Existing server-specific routes/auth/normalization remain inside their server adapter. New host platform/IPC sources have no backend names, server includes, HTTP routes or client stacks; source guard enforces it. No adapter is ported in this slice. |

Paths shortened within a table cell keep the preceding `src/booksync/` prefix.
This is a source audit of service/storage units and direct runtime collaborators,
not an audit of the whole EPUB/UI/SDK subsystem. No changed SDK gitlink is required.

## Host implementation and failure contract

The host target selects `host/kindle/platform/HalStorage.h` ahead of firmware
`lib/hal/HalStorage.h`. It preserves HalFile/FsFile and Storage operations used by
the reused services. It is a production syscall implementation, separate from the
old fake-card host stubs. Additional methods needed by future native providers must
extend this implementation of the same contract, not introduce parallel stores.
Managed paths are rooted under one pinned inode/device, reject traversal/symlink
components and special-file opens, and reject a detached/replaced root. Directory
iteration distinguishes EOF from failure and supports opaque saved cursor offsets.

Publication uses the existing complete-file validator and same-directory `.tmp` /
`.bak` protocol. POSIX write/read loops handle short operations and EINTR; fsync
retries EINTR; close is never retried because a released descriptor may be reused.
File fsync precedes close/rename, and every publication metadata transition uses a
parent-directory fsync. A failed final barrier is uncertain, not evidence that
intent failed. Reconcile the validated current file and barrier before ACK.
No staging prefix is authoritative; no failure discards an unsent capture.

`ProcessLock` adds flock to the existing in-process guard. The socket server holds
it while serving. Runtime path/peer validation, codec, tokens and receipt details
are specified in [ipc-protocol.md](ipc-protocol.md). There is no device installer,
private-filesystem claim, network executor, secret persistence, or released data
format. The receipt store reuses the existing bounded journal format unchanged.

Host handle names, frame vectors and handshake strings own bounded metadata and
payloads for asynchronous/process lifetime: borrowed string_views would dangle.
These allocations live only in the separate host target. The endpoint reuses one
fixed scratch buffer rather than allocate per journal record. Incoming bodies are
bounded before allocation (4 KiB framing; 1 KiB Capture). This is not an OOM/RSS
acceptance result. The existing firmware's C3/S3 allocations and task stacks are
unaffected. Large index/scratch objects in tests use the host process stack/heap,
not a firmware FreeRTOS stack.

| DESIGN §5 / acceptance failure | New host evidence | Limits |
|---|---|---|
| Short I/O and EINTR | `kindle_short_io`, byte-at-a-time read/write plus interrupted open/read/write/file fsync | Production syscall retry loops, not only fake service returns |
| ENOSPC/read-only/mount-loss/I/O errors | `kindle_faults`: 20 syscall positions × ENOSPC/EROFS/ENODEV/EIO; `kindle_capacity`: sustained byte quota | Quota and errno injection do not require privileged tmpfs/remounts; detached-root simulation also rejects live-handle writes/sync |
| Power loss during generation/publication | `kindle_crashes`: 40 before/after syscall crash points; `kindle_generations`: 82 data-slot/manifest crash points | Child `_exit` skips cleanup; recoverable old/new complete generation required. Process death does not discard kernel/device caches, so real power-cut/FAT guarantees remain unverified |
| Lifecycle phase restarts | `kindle_phases`, `kindle_owner` | Five durable attempts/ACKs and two owners with the neutral adapter; no network parity claim |
| Corrupt journal tail / unknown outcome | `kindle_journal`, `kindle_timeout`, `kindle_uncertain`, `kindle_restart` | Block corrupt-current recovery, retain files; local timeout after durable commit replays one ID. No HTTP server/remote-commit transport exists here |
| IPC truncation/oversize/protocol mismatch | `kindle_codec`, `kindle_ipc` | Every truncated frame boundary, hard header limit, bad version/flags/reserved/command; exact product and required capability mismatch |
| Lost ACK/duplicate/reordered requests/daemon restart | `kindle_restart`, `kindle_ipc` | Actual Unix socket, process exit, stale-socket replacement and journal replay; request IDs do not define event ordering |
| Malicious paths/ownership/account switches | `kindle_paths`, `kindle_lock`, `kindle_ipc`, `kindle_restart` | Symlinks/traversal/FIFO, unsafe directory/lock/socket, effective-UID peer validation, stale epochs, old-scope retention |
| Network TLS/cancellation, sleep/USB ownership, updater activation | Not connected to any service in this slice | Later adapters, supervisor and signed paired installer need their own host faults; physical USB/suspend and real power loss require maintainer-run acceptance |

See [validation.md](validation.md) for measured firmware reserves and the final host test counts.
No existing unrelated test suites run. The standalone target downloads nothing:

```sh
cmake -S test/host/kindle -B /tmp/kindle-foundation
cmake --build /tmp/kindle-foundation
ctest --test-dir /tmp/kindle-foundation --output-on-failure
python3 test/host/kindle/audit.py /tmp/kindle-audit.json
```

## Decisions, toolchains, and next slice

The four open owner decisions remain open: supported device families, gateway vs
on-device Tailnet, secret protection, and initial account coverage. No private-key
location or vault is selected. The study also requires a data/paired-update promise
before freezing a Kindle persistent format; these host receipts are experimental
reuse of an existing format, without destructive migration or token retirement.

The host compiler and all three installed firmware toolchains/dependencies were
available locally. No toolchain/package downloads were needed. An actual Kindle
ABI/sysroot/compiler, QEMU loader, old-kernel HTTP/TLS and Linux credential path
were not exercised. K2 must pin the selected kindlepw2/legacy/hard-float toolchain
and libc/kernel floor after support decisions; if unavailable locally, the no-download
rule blocks that part until an owner supplies approved artifacts. No ARM binary,
RSS ceiling or physical-device support is claimed from this Mac run.

Suggested next host slice: define neutral Library Capture and snapshot schemas,
opaque locator/revision fixtures, durable epoch issuance, and KOReader sidecar/stat
preservation with a fake second adapter, then implement the nonblocking private Lua
transport against this framing. Supervisor backoff/session shutdown and orphan
handling should be composed before any native launcher or network work. No UI
mockup, network topology, account scope or vault decision is required to write
those synthetic contract fixtures.

Future hardware verification is **maintainer-only**, after approval/toolchain and
packaging gates: use the eventually accepted reader/launcher and disposable test
library; enqueue offline intent, interrupt/restart around publication, verify old
or new complete state and exactly one retained receipt, then test suspend/wake and
USB ownership without changing stock reader data. Preserve sidecars and all original
journals. This agent has not connected to, flashed, or operated any device. No EPUB
cache changes or cache reset are needed for this foundation.

## Translation-unit inventory

`Pass` means native syntax proof with the real POSIX headers; it is not a blanket
linkability or semantic-parity claim. `Port` records the first blocking dependency,
with its exact source location. The separate host CMake target links FilePublish,
LifecycleJournal, Index, Identity, Clock, SyncOwner and Finish, and executes the
storage/owner paths above. Its compile options include `-Wall -Wextra -Werror
-pedantic -fno-exceptions`.

| Translation unit / source evidence | POSIX probe |
|---|---|
| `src/booksync/services/Account.cpp:2` | Pass, source unchanged |
| `src/booksync/services/AccountSignIn.cpp:2` | Pass, source unchanged |
| `src/booksync/services/Acquisition.cpp:2` | Pass, source unchanged |
| `src/booksync/services/Battery.cpp:2` | Pass, source unchanged |
| `src/booksync/services/BatteryCapture.cpp:2` | Pass, source unchanged |
| `src/booksync/services/BatteryWorker.cpp:2` | Pass, source unchanged |
| `src/booksync/services/BookFileAccess.cpp:2` | Pass, source unchanged |
| `src/booksync/services/BookRemoval.cpp:2` | Pass, source unchanged |
| `src/booksync/services/BookStatus.cpp:2` | Pass, source unchanged |
| `src/booksync/services/CardControls.cpp:2` | Pass, source unchanged |
| `src/booksync/services/CatalogJobs.cpp:2` | Port: `src/booksync/system/Admission.h:8:10: fatal error: 'TailnetNetPhase.h' file not found` |
| `src/booksync/services/CatalogSource.cpp:2` | Pass, source unchanged |
| `src/booksync/services/Clock.cpp:2` | Pass, source unchanged |
| `src/booksync/services/Connections.cpp:2` | Pass, source unchanged |
| `src/booksync/services/CopyJobs.cpp:2` | Port: `src/booksync/system/Admission.h:8:10: fatal error: 'TailnetNetPhase.h' file not found` |
| `src/booksync/services/CoverDecode.cpp:2` | Port: `src/booksync/services/CoverDecode.h:4:10: fatal error: 'JPEGDEC.h' file not found` |
| `src/booksync/services/CoverJobs.cpp:2` | Port: `src/booksync/services/CoverDecode.h:4:10: fatal error: 'JPEGDEC.h' file not found` |
| `src/booksync/services/Delivery.cpp:2` | Pass, source unchanged |
| `src/booksync/services/DeviceBridge.cpp:2` | Pass, source unchanged |
| `src/booksync/services/DeviceIndex.cpp:2` | Pass, source unchanged |
| `src/booksync/services/DownloadJobs.cpp:2` | Port: `src/booksync/system/Admission.h:8:10: fatal error: 'TailnetNetPhase.h' file not found` |
| `src/booksync/services/DustCapture.cpp:2` | Pass, source unchanged |
| `src/booksync/services/DustWorker.cpp:2` | Pass, source unchanged |
| `src/booksync/services/Finish.cpp:2` | Pass, source unchanged |
| `src/booksync/services/FontAssets.cpp:2` | Pass, source unchanged |
| `src/booksync/services/IncomingFinish.cpp:2` | Pass, source unchanged |
| `src/booksync/services/Layout.cpp:2` | Pass, source unchanged |
| `src/booksync/services/LayoutEditor.cpp:2` | Pass, source unchanged |
| `src/booksync/services/LayoutGeometry.cpp:2` | Pass, source unchanged |
| `src/booksync/services/Library.cpp:2` | Port: `include/AppCapabilities.h:7:2: error: "Define CROSSINK_APP_CAP_TOUCH as 0 or 1 in the PlatformIO environment"` |
| `src/booksync/services/LookupHistorySource.cpp:2` | Pass, source unchanged |
| `src/booksync/services/LookupPool.cpp:2` | Pass, source unchanged |
| `src/booksync/services/NativeHistory.cpp:2` | Pass, source unchanged |
| `src/booksync/services/NativePersonalSource.cpp:2` | Pass, source unchanged |
| `src/booksync/services/NativeYearAgo.cpp:2` | Pass, source unchanged |
| `src/booksync/services/PersonalReading.cpp:2` | Port: `src/booksync/services/PersonalReading.cpp:27:10: fatal error: 'mbedtls/sha256.h' file not found` |
| `src/booksync/services/PersonalWorker.cpp:2` | Pass, source unchanged |
| `src/booksync/services/PositionPolicy.cpp:2` | Pass, source unchanged |
| `src/booksync/services/ProgressView.cpp:2` | Pass, source unchanged |
| `src/booksync/services/Queries.cpp:2` | Pass, source unchanged |
| `src/booksync/services/ReadModel.cpp:2` | Pass, source unchanged |
| `src/booksync/services/ReaderTools.cpp:2` | Pass, source unchanged |
| `src/booksync/services/ReadingStats.cpp:2` | Pass, source unchanged |
| `src/booksync/services/Recovery.cpp:2` | Pass, source unchanged |
| `src/booksync/services/Reminders.cpp:2` | Pass, source unchanged |
| `src/booksync/services/RemindersFacade.cpp:2` | Pass, source unchanged |
| `src/booksync/services/RemindersFormat.cpp:2` | Pass, source unchanged |
| `src/booksync/services/SavedChanges.cpp:2` | Pass, source unchanged |
| `src/booksync/services/SavedLookupPoolSource.cpp:2` | Pass, source unchanged |
| `src/booksync/services/SavedNativePassages.cpp:2` | Port: `src/booksync/services/SavedNativePassages.cpp:6:10: fatal error: 'uzlib.h' file not found` |
| `src/booksync/services/SdIndexSource.cpp:2` | Pass, source unchanged |
| `src/booksync/services/SeriesFlow.cpp:2` | Port: `src/booksync/system/Admission.h:8:10: fatal error: 'TailnetNetPhase.h' file not found` |
| `src/booksync/services/SeriesPlan.cpp:2` | Pass, source unchanged |
| `src/booksync/services/SeriesQueue.cpp:2` | Port: `src/booksync/system/Admission.h:8:10: fatal error: 'TailnetNetPhase.h' file not found` |
| `src/booksync/services/SettingsControls.cpp:2` | Pass, source unchanged |
| `src/booksync/services/SettingsSecurity.cpp:2` | Pass, source unchanged |
| `src/booksync/services/Sleep.cpp:2` | Pass, source unchanged |
| `src/booksync/services/StorageStatus.cpp:2` | Pass, source unchanged |
| `src/booksync/services/SyncOwner.cpp:2` | Pass, source unchanged |
| `src/booksync/services/WordWorker.cpp:2` | Pass, source unchanged |
| `src/booksync/services/widgets/Achievements.cpp:2` | Pass, source unchanged |
| `src/booksync/services/widgets/AchievementsWorker.cpp:2` | Pass, source unchanged |
| `src/booksync/services/widgets/Battery.cpp:2` | Pass, source unchanged |
| `src/booksync/services/widgets/BookList.cpp:2` | Pass, source unchanged |
| `src/booksync/services/widgets/Buddy.cpp:2` | Pass, source unchanged |
| `src/booksync/services/widgets/Clock.cpp:2` | Pass, source unchanged |
| `src/booksync/services/widgets/Continue.cpp:2` | Pass, source unchanged |
| `src/booksync/services/widgets/Forecast.cpp:2` | Pass, source unchanged |
| `src/booksync/services/widgets/Glyph.cpp:2` | Pass, source unchanged |
| `src/booksync/services/widgets/Goal.cpp:2` | Pass, source unchanged |
| `src/booksync/services/widgets/Highlight.cpp:2` | Pass, source unchanged |
| `src/booksync/services/widgets/Library.cpp:2` | Pass, source unchanged |
| `src/booksync/services/widgets/Light.cpp:2` | Pass, source unchanged |
| `src/booksync/services/widgets/Lists.cpp:2` | Pass, source unchanged |
| `src/booksync/services/widgets/Monthly.cpp:2` | Pass, source unchanged |
| `src/booksync/services/widgets/Moon.cpp:2` | Pass, source unchanged |
| `src/booksync/services/widgets/NextStop.cpp:2` | Pass, source unchanged |
| `src/booksync/services/widgets/Pages.cpp:2` | Pass, source unchanged |
| `src/booksync/services/widgets/PersonalWidgets.cpp:2` | Pass, source unchanged |
| `src/booksync/services/widgets/QuickControls.cpp:2` | Pass, source unchanged |
| `src/booksync/services/widgets/Records.cpp:2` | Pass, source unchanged |
| `src/booksync/services/widgets/StatsWorker.cpp:2` | Pass, source unchanged |
| `src/booksync/services/widgets/Streak.cpp:2` | Pass, source unchanged |
| `src/booksync/services/widgets/Sync.cpp:2` | Pass, source unchanged |
| `src/booksync/services/widgets/Today.cpp:2` | Pass, source unchanged |
| `src/booksync/services/widgets/Week.cpp:2` | Pass, source unchanged |
| `src/booksync/services/widgets/When.cpp:2` | Pass, source unchanged |
| `src/booksync/services/widgets/Word.cpp:2` | Pass, source unchanged |
| `src/booksync/services/widgets/Year.cpp:2` | Pass, source unchanged |
| `src/booksync/storage/BatteryJournal.cpp:2` | Pass, source unchanged |
| `src/booksync/storage/FilePublish.cpp:2` | Pass (FilePublish platform branch) |
| `src/booksync/storage/Identity.cpp:2` | Pass, source unchanged |
| `src/booksync/storage/Index.cpp:2` | Pass, source unchanged |
| `src/booksync/storage/LayoutStore.cpp:2` | Pass, source unchanged |
| `src/booksync/storage/LifecycleJournal.cpp:2` | Pass, source unchanged |
| `src/booksync/storage/LocalReading.cpp:2` | Pass, source unchanged |
| `src/booksync/storage/NativeArchive.cpp:2` | Pass, source unchanged |
| `src/booksync/storage/PageJournal.cpp:2` | Pass, source unchanged |
| `src/booksync/storage/PositionStore.cpp:2` | Pass, source unchanged |
| `src/booksync/storage/ProjectionStore.cpp:2` | Pass, source unchanged |
| `src/booksync/storage/RecoveryStore.cpp:2` | Pass, source unchanged |
| `src/booksync/storage/RemindersStore.cpp:2` | Pass, source unchanged |
| `src/booksync/storage/SavedChangesScan.cpp:2` | Pass, source unchanged |
| `src/booksync/storage/SeriesQueueStore.cpp:2` | Pass, source unchanged |
| `src/booksync/storage/ServiceChoice.cpp:2` | Pass, source unchanged |
| `src/booksync/storage/SettingsGeneration.cpp:2` | Pass, source unchanged |
| `src/booksync/storage/SourceAuthority.cpp:2` | Pass, source unchanged |
| `src/booksync/storage/SourceFile.cpp:2` | Pass, source unchanged |
| `src/booksync/storage/SourcePaths.cpp:2` | Pass, source unchanged |
| `src/booksync/storage/SyncCheck.cpp:2` | Pass, source unchanged |
