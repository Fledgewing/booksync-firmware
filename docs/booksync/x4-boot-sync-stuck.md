# X4 Pro boot sync investigation

Candidate starts at `7ce8b9f5`, with SDK `e35e7680ea4852e91fbede2b851244b4ae9165b9`.
No physical device or serial port was used. All emulator changes use disposable
copies under `emu-runs`; retained snapshots and auth-key files remain untouched.

## What the supplied log proves

The diagnostic is `x4pro-7ce8b9f5-stuck-sync-redacted.log`. Its second boot does
**not** stop after phase 0: phase 1 ends at 13:54:44, settlement is logged at
13:54:45, Home is painted at 13:54:47, and Library/Home/Settings input is accepted
through 13:54:59. A permanently unsettled later boot needs separate evidence.

1. **Network startup.** Wi-Fi readiness alone does not establish a tunnel.
   The baseline socket hook already calls `tailnet_ensure_peer`, but only after
   DeviceHttp has allocated trust/HTTP state. The fix calls a scoped server
   preflight before those allocations and their heap admission check
   (`src/booksync/server/bookorbit/Http.cpp:81`). It resolves the server and
   waits only for a tailnet destination; public servers do not wait for an
   unrelated tailnet session (`tailnet/shim/TailnetResolver.cpp:102`). The
   preflight and first TCP connect share the original startup window
   (`tailnet/shim/Tailnet.cpp:1053`); no extra retry window is granted.
   Navigation can still cancel the wait. The second boot's Library tap at
   13:54:08 immediately precedes its failed connection, so the supplied log
   alone does not distinguish cancellation from transport failure.
2. **Expensive phase 1.** A full-baseline clock failure used to fall through
   into `ProjectionStore::beginResume` before testing the stopped HTTP session
   again. See `src/booksync/server/bookorbit/LiveSync.cpp:336` and
   `src/booksync/storage/ProjectionStore.cpp:728`. Recovery checks the saved
   reference prefix and decodes its index/metadata checksums, formerly with
   field-sized SD reads and no cancellation/progress callback. This is saved
   checkpoint validation, not evidence of a first-ever local index build.
   The physical log's 677,962 reads / 8,927,399 bytes and ~37 seconds fit this
   work. The Home-key light message follows the worker finishing; that key
   toggles the light (`src/main.cpp:1007`), so it is not proof of cancellation.
3. **Home/settlement gaps.** Independently reproducible host cases found a
   deferred Home widget restoration with no Pro retry
   (`src/booksync/system/Bootstrap.cpp:5406`), and cancellation during memory
   restart preparation bypassing the common settlement/restoration path
   (`src/booksync/system/LibrarySync.cpp:256`). Canceled preparation also must
   bypass creation of a hidden/unavailable refresh screen before that common
   path (`src/booksync/system/LibrarySync.cpp:251`). Neither is claimed to prove a
   permanent hang in the supplied second boot.
4. **Sleep drain.** Sleep revokes admission and allows two seconds for owners
   to drain (`src/booksync/system/SleepRuntime.cpp:37`,
   `src/booksync/services/Sleep.h:10`). Uninterruptible saved-prefix validation
   can outlive that interval. The expiry intentionally retains live I/O
   ownership rather than freeing a worker's files/buffers. The fix makes that
   work interruptible; it does not extend sleep's deadline or force deletion.

## Changes

- Establish the server route before admitting HTTP/trust allocations. Public
  endpoints retain independent readiness. Cancellation allocates neither owner.
- Stop before checkpoint recovery when the clock request has stopped HTTP
  admission. A missing optional clock on a still-permitted session continues
  to allow a full baseline.
- Reuse the existing 1,408-byte checkpoint workspace for bounded reads shared
  by both compact decoders. No additional heap owner, cache format change,
  checksum bypass or corruption exception is introduced.
- Sample real checked-row progress, test cancellation between rows, and yield
  every 32 rows on firmware. Cancellation retains the checkpoint without
  quarantining intact bytes. Refresh and parked Home can show row counts.
- Retry deferred Home restoration on an idle main-loop tick under RenderLock.
- Route canceled restart preparation through ordinary joined settlement,
  including when its screen is hidden and allocation is unavailable.

## Host negative controls

| Regression | `7ce8b9f5` | Candidate |
| --- | --- | --- |
| HTTP/trust allocations follow tailnet readiness | FAIL | PASS |
| Terminal clock failure stops before checkpoint decoding | FAIL | PASS |
| 10,020-row checkpoint read limit | FAIL: 440,894 reads | PASS: 30,074 reads |
| Return Home during busy admission, then restore when idle | FAIL | PASS |
| Canceled preparation enters common settlement | FAIL | PASS |

The read comparison transfers the same 3,587,050 bytes, writes no prefix bytes,
and measures native fake-card calls, not physical elapsed time. The mechanism
is fewer SD calls, not less content validation. The row-64 cancellation test
also proves handle closure, no quarantine, and successful later recovery.

The candidate passes the 89 catalog/progress tests and 91 originally selected CTest cases
(including runtime terminal/cancel cases). The revised resolver, tunnel late-handshake, cached-control retry, cancellation
and session-window tests pass, including a preflight/first-connect shared-window
check. The revised selection of 45 transport/catalog CTest cases, 51 production
HTTP/trust cases, and 132 emulator adapter tests pass.

## Emulator coverage

`tools/emu012:451` deliberately removes startup Home input for monitored
upgrade/refresh runs. `upgrade-sync` uses a missing AP, so it never reaches
catalog recovery. Successful full refreshes retire their checkpoints. These
cases did not combine an interrupted large prefix with a failed first request.

The supplemental recovery command prepares a published 10,020-book synthetic
catalog with two 10,000-row pending prefixes using the production codecs. Its
copy acknowledges upgrade onboarding (production RecoveryStore plus the
Activation notice marker), so screenshots test ordinary Home. The failure case
rejects the first dashboard request with 503. The cancel case waits until that
request reaches the owned proxy, holds it until actual Back input, and bounds
settlement observation on the same guest clock as the input. Firmware millis
and the guest clock have different origins across USB sleep and cannot be
subtracted. Home checks require an actual Library scene before returning.

```sh
tools/emu012 upgrade-library .pio/build/x4-pro/firmware.bin \
  --synthetic-state <owned-011-state-with-complete-10020-library> \
  --fixture-state <owned-10020-backend-state>
tools/emu012 boot-sync .pio/build/x4-pro/firmware.bin \
  --synthetic-state <completed-owned-012-state-from-upgrade-library> \
  --fixture-state <owned-10020-backend-state>
tools/emu012 boot-tailnet .pio/build/x4-pro/firmware.bin \
  --signed-state <completed-copied-10020-Pro-state>/x4pro
```

`--baseline` on a boot regression never qualifies a handoff. `--boot-case`
selects one recovery case for a focused rerun after fixing a genuine fixture or
firmware failure. Existing error, reset, timing and memory gates remain active;
only the receipted 503 at Catalog::status's verified site is expected.

The slow-tailnet case buffers QEMU link exchanges for three guest seconds
**after** Wi-Fi joins. A separate private monitor controls the fault, and a
numeric receipt proves activation. It reads only HTTP counters and a tunnel
readiness flag from the matching ELF, and hashes the signed source before and
after. No signed screenshots or account/packet data enter its report.

## Results

- Delayed tailnet over a copied 10,020-book catalog: baseline FAIL (HTTP
  before tunnel), candidate PASS. Post-readiness heap capture: baseline internal
  minimum 34,432 / largest 28,816; candidate 35,768 / 30,220 bytes. Candidate
  PSRAM minimum 4,749,480 / largest 5,184,492 bytes. Both source hashes remain
  unchanged. An earlier capture-only-at-USB-boot attempt is non-qualifying for
  working-heap coverage.
- Full 0.11 library replay: build 1166 boots with all 10,020 committed legacy
  IDs retained. Candidate imports the sign-in and settles with 10,020 published
  records at 149.828 firmware seconds. Internal minimum 67,892, largest block
  31,732, PSRAM minimum 2,203,540, largest PSRAM block 2,162,432 bytes.
- Failed first request with a saved prefix: baseline performs 706,201 reads /
  9,191,225 bytes in phase 1 (34,532,481 us in HAL) and settles at 43.882
  firmware seconds. Candidate skips phase 1, settles and restores normal Home cards; internal
  minimum 72,448, largest block 38,900.
- Earlier invalid delay/Wi-Fi/monitor/onboarding attempts are retained and do
  not qualify. The initial cancel attempted input before HTTP began and is
  invalid; the corrected baseline holds one dashboard request and fails the two-second
  cancellation bound. Candidate observes settlement within 871 guest ms and
  restores Home; internal minimum 75,024 bytes.

A clean 0.11 migration is a positive control. The expensive negative control
is interrupted **0.12 checkpoint recovery**, not a claim that 0.12 decodes the
old bulk journal into its new projection. A permanent second-boot hang remains
unproven by the supplied log.

The baseline Library/Home round trip passes after correcting the test tap to
the center of the catalog Back capsule. This is a positive control, not an
emulator reproduction of the deferred-restoration gap. The host regression for
that exact busy/idle transition still fails the baseline and passes the fix.
The corrected candidate round trip also passes with normal Home cards.

A second partial Pro all attempt was retained when the strengthened hidden-
preparation cancellation host check failed. Cancellation now bypasses screen
allocation before common settlement. The final acceptance runs use firmware source `8ee35b51d`. Each required
`all` gate has one passing complete run; interrupted attempts do not qualify.
Emulators ran sequentially. Floors, deadlines and handshake budgets are unchanged.
Both canonical signed snapshots hash unchanged before/after the runs.

| Gate | Result | Artifact | Internal minimum / smallest observed largest block |
| --- | --- | --- | --- |
| X4 Pro `all` | PASS 9/9 | `20261215-164257-36503` | 35,328 / 29,684 bytes |
| X3 `all --device x3 --x3-baseline e2e` | PASS 10/10 | `20261215-183523-85042` | 33,056 / 20,468 bytes |

Pro PSRAM minimum is 1,855,708 bytes; smallest observed largest PSRAM block is
1,829,548 bytes. The numeric report records the exact binaries, source commit,
per-scenario measurements and artifact IDs. Supplemental clean-0.11 migration
was run on an earlier candidate; the final `all` gates cover upgrade on the
final binary. The clean full-library migration and ordinary Home round trip
remain positive controls, not baseline failures. Human hardware verification
is still required; no physical device was touched.

## X3 flash reserve follow-up

PR #162 initially failed the unchanged 131,072-byte free app-slot budget.
Both comparison builds used `pio run -e default -j 6`, the same installed
RISC-V 14.2.0 toolchain, and SDK `e35e7680ea4852e91fbede2b851244b4ae9165b9`.
The base was the fetched `origin/dev/0.12-device` (`7ce8b9f5a`); the branch
before this follow-up was `5d418cdf6`.

| Local X3 build | Image bytes | Free app-slot bytes | Gate |
| --- | ---: | ---: | --- |
| Base | 6,425,248 | 128,352 | FAIL |
| Branch before follow-up | 6,426,544 | 127,056 | FAIL |
| Follow-up | 6,422,128 | 131,472 | PASS |

The base already misses the reserve with this local toolchain. The branch
adds 1,296 image bytes; local images also contain different build identity
strings from CI. Linked text/rodata symbols attributed back to their source
objects using `riscv32-esp-elf-nm -S -l --size-sort -C` show these main deltas:

| Source object | Branch minus base, bytes |
| --- | ---: |
| `tailnet/shim/TailnetResolver.cpp` | +618 |
| `src/booksync/storage/ProjectionStore.cpp` | +220 |
| `src/booksync/server/bookorbit/LiveSync.cpp` | +140 |
| `tailnet/shim/Tailnet.cpp` | +92 |
| `src/booksync/system/Bootstrap.cpp` | +66 |
| `src/booksync/server/bookorbit/Http.cpp` | +58 |
| `src/booksync/system/LibrarySync.cpp` | -28 |
| `src/booksync/system/RefreshScreen.cpp` | +14 |

The allocated map-object comparison is retained too. Application LTO emits
partition objects rather than one machine-code object per source, so the
final linked DWARF attribution supplies the source comparison above. Symbol
sums exclude unassigned padding/string pools and are not a replacement for
the actual image-size gate. Evidence is under
`emu-runs/x3-flash-budget` outside the checkout (`comparison.txt`,
`delta-objects.json`, both build logs, maps and ELFs).

The fix saves 4,416 image bytes without removing transport preflight,
checkpoint checksums, blocked-read reduction, cancellation, yielding or common
settlement. Home's paint dispatch now honors the same widget build flags as
its filtered registry; C3 excludes rich statistic/action/menu renderers.
X3's existing Settings-list editor policy is made constant at its rendering
checks, allowing the compiler to discard the unused spatial-editor fallback.
No workspace, heap allocation, storage format, timeout or budget changes.
Static RAM stays at 100,884 bytes. `tools/ci/measure.py default` passes the
partition, reserve, map, retained-pipeline and stack-evidence checks.

The dispatch regression compiles the production switch with disabled
renderers absent, then exercises every enabled kind for full, C3 and seven
C3 feature opt-ins. It also checks that X3 selects its text editor without
reading a projection, while the full profile retains its runtime selection.
The affected catalog, HTTP, runtime, trust, admission, layout, editor,
widget-profile and Home viewport suites pass (367 selected CTest cases).
Only the C3 profile's generated behavior changes; full-profile render calls
and the runtime editor selector remain the same.

## Human verification after the emulator gate

On an X4 Pro, upgrade a signed-in build 1166 card with the full library. Let the
tunnel connect, then cancel from the refresh Back button while saved rows are
being checked. The count should advance, cancellation should settle, and Home
should regain its cards and Settings/Library navigation. Repeat with a failed
first catalog request and with sleep requested during preparation; no long
checkpoint walk should follow a terminal failure. On X3, use the logical Back
button; its existing framebuffer lease retains a static frame during I/O and
must restore it after drain. No cache reset is required: saved checkpoint and
catalog formats are unchanged.
