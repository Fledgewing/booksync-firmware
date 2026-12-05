# BookSync 0.12 emulator findings

Historical first-round evidence. The firmware fix round and current qualification
status are tracked in [emu-testing-r6.md](emu-testing-r6.md); do not interpret the
original candidate verdict below as a verdict on later binaries.

Candidate firmware source: `a78aaa3e4`, branch `dev/0.12-device`. Firmware was
built without test hooks for `x4-pro`, `default`, and `x4-classic`; all three
builds passed. No firmware/SDK fix was made. The acceptance gate is **FAIL**;
this candidate is not qualified for human device handoff.

Evidence root: `~/booksync-review/captures/emu012/`. Host times below include
startup and heap walking. Guest observations include boot. Heap columns are
bytes, aggregate firmware/independent INTERNAL minima, excluding PSRAM.

| Device | Scenario | Result | Internal min / largest B | Host / guest s | Evidence directory |
|---|---|---|---|---|---|
| X4 Pro | Screens | FAIL | 117,996 / 77,812 | 271.680 / 83.597 | `20261205-010122-3599/x4pro/screens/` |
| X4 Pro | 0.11 → 0.12 upgrade | FAIL | 117,792 / 65,524 | 86.937 / 27.224 | `20261205-005446-99409/x4pro/upgrade/` |
| X4 Pro | Full refresh | FAIL | 17,576 / 31,732 | 248.516 / 93.585 | `20261205-005446-99409/x4pro/full-refresh/` |
| X4 Pro | Settings: no Wi-Fi (7) | PASS | 131,128 / 90,100 | 483.638 / 143.539 | `20261205-005732-1882/x4pro/settings-no-wifi/` |
| X4 Pro | Settings: Wi-Fi (7) | FAIL | 68,020 / 31,732 | 563.839 / 155.044 | `20261205-010443-6287/x4pro/settings-wifi/` |
| X4 Pro | Settings: rejected sign-in (6) | FAIL | 68,048 / 31,732 | 578.915 / 138.477 | `20261205-011409-10204/x4pro/settings-failed-sign-in/` |
| X3/default | Screens | FAIL | 9,488 / 17,396 | 192.624 / 123.111 | `20261205-010123-3626/x3/screens/` |
| X3/default | 0.11 → 0.12 upgrade | BLOCKED | — | — | `20261205-005447-99466/x3/upgrade/` |
| X3/default | Full refresh | BLOCKED | — | — | `20261205-005447-99466/x3/full-refresh/` |
| X3/default | Settings: no Wi-Fi (7) | PASS | 32,976 / 17,396 | 352.762 / 171.356 | `20261205-005731-1862/x3/settings-no-wifi/` |
| X3/default | Settings: Wi-Fi (7) | FAIL | 9,488 / 17,396 | 387.889 / 214.268 | `20261205-010444-6313/x3/settings-wifi/` |
| X3/default | Settings: rejected sign-in (6) | FAIL | 9,488 / 17,396 | 377.898 / 185.271 | `20261205-011114-9105/x3/settings-failed-sign-in/` |
| X4 Classic | Screens/boot | BLOCKED: incompatible machine | — | — | `classic-machine-compatibility/` |
| X4 Classic | 0.11 → 0.12 upgrade | BLOCKED: incompatible machine | — | — | `classic-machine-compatibility/` |
| X4 Classic | Full refresh | BLOCKED: incompatible machine | — | — | `classic-machine-compatibility/` |
| X4 Classic | Settings stress | BLOCKED: incompatible machine | — | — | `classic-machine-compatibility/` |

The upgrade row measures the new 0.12 boot. The preceding successful 1025 boot
has its own receipt in `20261205-005446-99409/x4pro/upgrade-old/`. Minima and
largest blocks can occur at different times; historical free minima need not
equal a contemporaneous largest allocation. A complete `--only` diagnostic still
exits 1 by design; a PASS row does not qualify the entire candidate.

Build receipts: `builds/result.json`: x4-pro 65.41 s, default 48.28 s,
x4-classic 64.10 s, all PASS.

## Findings

1. **Signed-state refresh stalls at 0% and crosses the internal heap floor.**
   The fresh signed-in copy used synthetic emulator-AP provisioning before 0.12
   import. Progress stayed at Inventory, done=0, total=0, 0%, running=true from
   guest 33.208 s through 93.585 s. The 60-second progress gate stopped it.
   Internal minimum was **17,576 B**, below 32,768 B; largest block was 31,732 B.
   Host elapsed was 248.516 s. No firmware terminal success, panic or unexpected
   restart occurred; the two resets were cold boot and modeled USB sleep wake.
   No positive WireGuard milestone was retained, so this is a failed attempt at
   the Tailscale scenario, **not proof of successful Tailscale transport**.

   Report: `20261205-005446-99409/x4pro/full-refresh/result.json`.
   The sanitized log repeatedly contains:

   ```text
   [84409] [ERR] [ADMISSION] Sync TLS cleanup pending; reserve retained
   [84609] [ERR] [ACT] pendingActivity while pushActivity is not expected
   ```

   These symptoms do not establish a root cause. The app-stack constraint lives
   in `src/activities/ActivityManager.cpp`; refresh/admission coordination lives
   in `src/booksync/system/LibrarySync.cpp` and `NetworkPhase.cpp`. Signed-in
   screenshots are intentionally disabled. The safe synthetic progress-screen
   counterparts are `20261205-010122-3599/x4pro/screens/refresh-progress.png` and
   `20261205-010123-3626/x3/screens/refresh-progress.png`.

2. **App-only upgrade restores local login/Wi-Fi records, but does not prove
   usable retained connectivity.** The supplied 1025 image boots successfully;
   the candidate then boots with NVS/SD retained and identical partition tables.
   Logs show BookOrbit imported, Wi-Fi imported, credential activation restored
   and service selected. The new boot has three publication-open errors and no
   positive retained WireGuard evidence. It cannot pass “no re-entry required.”
   The unmodified snapshot's open emulator AP also lacks a saved credential,
   a pre-existing 0.11 baseline limitation documented by the external runner.

   Report: `20261205-005446-99409/x4pro/upgrade/result.json` and `firmware.log`.

   ```text
   [IMPORT] BookOrbit imported
   [IMPORT] Wi-Fi imported
   [IMPORT] activation restored
   [IMPORT] service selected
   [ERR] [BSP] Publication candidate open failed
   ```

   `src/booksync/storage/FilePublish.cpp:88` emits the last message when opening
   a candidate for validation fails. The artifact does not identify which
   candidate; no filename or credential value was retained. No partition-table
   rewrite is needed. The tested replacement follows the runner's USB app-only
   path, **not the in-app OTA downloader**. See `docs/booksync/F29.md`.

3. **Upgrade notice text overlaps on X4 Pro.** All three section headings touch
   or overlap their first body line. This is visible in the synthetic fixture,
   independent of private server data. Screenshot:
   `20261205-004355-83377/x4pro/screens/home-probe-0.png`.
   `src/booksync/system/Bootstrap.cpp:4292` advances Section content by a fixed
   design height before painting the following body. This is a location to
   investigate, not a diagnosed or implemented fix.

4. **A synthetic X4 Pro catalog run panics.** With the owned healthy e2e proxy,
   the screen tour records core 0 “Unhandled debug exception”, one software reset
   and no emulator reboot hang. The exact matching ELF decodes 40 frames. The
   stack includes `tailnet_packet_malloc`, lwIP `pbuf_alloc`/TCP output, catalog
   page opening, `LiveSync::run` and the network worker. The packet allocator also wraps ordinary lwIP allocations;
   its name does not prove that Tailscale was active. This is an emulator
   finding; neither heap corruption nor a specific firmware cause is inferred.

   Report: `20261205-010122-3599/x4pro/screens/result.json`.
   Decoding receipt: the same directory's `decoded-panic.json` (ELF descriptor
   SHA verified by the external runner). Log evidence is the fixed panic/reset
   projection; the original console is not persisted. The subsequent safe
   `refresh-progress.png` shows the screen after recovery, not the panic itself.

5. **X3 fails the heap floor during synthetic connected catalog work.** The
   corrected-fixture screen tour samples **9,488 B** internal minimum and
   **17,396 B** largest block, with zero panics. This is below the internal
   minimum gate despite the largest-block floor passing. It does not establish
   the same behavior on hardware. Compare the no-Wi-Fi stress result, which
   stays just above the gate at 32,976 B / 17,396 B.

   Report: `20261205-010123-3626/x3/screens/result.json`; safe visual evidence:
   `refresh-progress.png` in that directory. Numerical heap walks are retained
   in `result.json`; generic error text is not used to infer an allocation cause.

6. **Library/Book detail coverage is incomplete on both profiles.** Corrected
   tours verify and capture Home, Settings, Device settings and refresh progress.
   The supplied default layouts/empty retained catalog did not reach a verified
   Library and Book detail through the attempted route. X3's failed Library
   target is still Home with Browse focused; Pro lacks a verified Library shot.
   These are coverage/navigation failures, not a claim that the captured Home
   image is Library, or that a generic action menu is Book detail.

   Evidence: `20261205-010123-3626/x3/screens/library.png`, both corrected-fixture
   `screenChecks` maps, and their action timelines. An additional fresh offline
   Pro pager probe (`pager-20261205-013451/x4pro/pager/`) also remains on Home
   after the source-derived two pager taps. Its `library-page.png` is the failed
   target, not a Library capture. This leaves a navigation/emulator-adapter gap
   even without network work; the test does not assign that gap to firmware.
   New captures show no raw
   paths or clipped rows on the screens actually reached. Empty-state captions
   are truthful; earlier transient “Loading saved data” shots are not presented
   as a confirmed persistent-placeholder defect.

7. **X3 upgrade/user-server refresh and every X4 Classic scenario remain
   unavailable.** No matching X3 signed-in baseline was supplied. The adapter
   fails rather than copying the S3 identity into a C3 flash image. Classic's
   S3 image chip ID 9 conflicts with the emulator `x4` machine's C3 ID 5; the
   emulator's own `mkflash.detect_chip(..., 'x4')` rejects it before boot. The
   Classic build itself passes. No Pro result is substituted for Classic.

8. **Twenty UI cycles complete on each profile, but connected/rejected-auth
   stress remains unqualified.** Seven no-Wi-Fi cycles pass per profile. Seven
   saved-network and six wrong-credential cycles also complete and verify the
   actual Settings/Device settings screens, but the owned proxies record zero
   guest requests and zero guest 401 responses. Thus neither required network
   precondition is proven. Pro logs publication/pending-activity errors; C3 also
   logs the allocation failure below and repeats the 9,488 B internal minimum.

   ```text
   [29468] [ERR] [ADMISSION] Cannot reserve sync TLS arena before networking
   [32931] [SYNC] result=7 catalog=0
   ```

   This excerpt is from `20261205-010444-6313/x3/settings-wifi/firmware.log`;
   `SyncWorkResult::Memory` is value 7 in `src/booksync/services/SyncWork.h:30`.
   The table's four connected/auth receipts retain cycle counts and numeric-only
   `syntheticHttp` response counts. Their `settings.png` and
   `device-settings.png` capture the actual loop surfaces. The negative fixture
   is known to return 401 when reached, but a host fixture probe is not substituted
   for a guest authentication rejection. This case uses wrong imported connector
   credentials; standalone AccountForm keyboard entry is not covered. No claim
   is made that a failed-sign-in lifecycle was successfully exercised.

## Visual review and test provenance

Inspected the safe Home, Settings, Device settings, upgrade notice and progress
captures against `reports/device-look/`. The reference files and all existing
untracked `reports/` artifacts were left alone. The clear layout fault is the
upgrade notice overlap; missing Library/Book detail captures remain failures.

Exploratory runs first exposed recorder problems: 0.12's missing release activity
markers, two onboarding overlays, X3's physical menu-key mapping, unresolved
macOS screenshot paths for OCR, and OCR treating focused menu rules as pictures.
Those were test-only corrections. Earlier artifacts remain under the capture
root. The original shared fixture proxy was also unavailable; its synthetic
HTTP failures are **not attributed to firmware**. The corrected adapter owns a
fresh proxy per synthetic scenario, verifies the existing local test server,
retains only numeric response counts, and intercepts negative-auth requests with
an isolated 401 rule. It never applies faults to the user's server.

The signed upgrade/refresh findings above were not retried into green. Fixture
and navigation replays use the same firmware bytes and are distinguished in
this report. No firmware, SDK, shared Orbify runner, original emulator state,
original signed-in snapshot, physical reader or serial port was modified.
Before/after image comparisons in completed runs report
`signedInSnapshotUnchanged: true`. Privacy audits compare all textual artifacts
against the private account values in memory; none were found.

Nine focused adapter checks pass, including ingress privacy, idempotent marker
projection, rejection of canonical state adaptation, rejection of a mismatched
ELF before memory inspection, failure on missing screens and rejection of Home
Continue Reading as a Book detail target. The owned fixture's independent health/negative-response checks return
200/401. This does not turn incomplete firmware scenarios into passes.

Runner generalizations and human-only hardware verification are listed in
[emu-testing.md](emu-testing.md). The aggregate command's nonzero result must
block handoff until the findings and coverage gaps are addressed.
