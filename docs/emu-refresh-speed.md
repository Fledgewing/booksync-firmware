# 0.12 refresh performance

The current `bcdde394c` candidate removes redundant seeks between neighboring
compact references and verifies read-only logical extents without rewinding.
Its 202 selected host regressions and complete synthetic X3 gate pass; the
required real Pro gate also passes, including upgrade, independent refresh and
settings stress. Exact artifacts and complete results are in
[emu-testing-r6.md](emu-testing-r6.md). The superseded query-ownership candidate passes the focused
X3 screens/progress replay at 33,236/27,636 B but is not a qualified artifact.

This work ports the applicable mechanisms from
[Orbify PR 315](https://github.com/Fledgewing/Orbify/pull/315), head
`9ca18ff53c93e039d1e336db54c8176517e4dacb`. Its legacy rank/facet engine and
publication format are not the 0.12 architecture.

Acceptance is a completed real 10,020-book Pro refresh within 900 guest seconds,
with 1,800 seconds the absolute ceiling. X3 must complete the 10,020-book
synthetic workload within 1,800 guest seconds. Both profiles retain internal
minimum/largest-block floors of 32,768/16,384 B, progress within 60 guest
seconds, successful main-loop settlement and no unexpected restart. Final
artifacts require the complete copied-state `tools/emu012 all` gate, including
upgrade and settings stress. Both exact final downloads have passed their complete gates.

The original signed-in X3 transfer is not usable. X3 uses an owned e2e account
and a copied 1025 baseline; the Pro gate uses the retained real sign-in. All
server access stays behind the existing adapter/plugin API. No server code or
API semantics are changed. Classic remains blocked by the absent S3 machine.

## Measurement

Build sequentially with `BOOKSYNC_REFRESH_PROFILE=1 pio run -e default` and
`BOOKSYNC_REFRESH_PROFILE=1 pio run -e x4-pro`. The optional pre-build hook
defines the flag for application and HAL compilation. Without the flag, the
ledger and call scopes have no retained counter storage or timing work.

`R012`, `RIO12` and `RFS12` are numeric-only records split below the logger's
256-byte entry limit. Each phase uses one current-phase snapshot, rather than
a per-library or per-phase RAM table. The host checks bound the ledger at
144 B; generic aggregate counters occupy 104 B. The profiler retains no paths,
headers, reply text, account fields or book records. Concurrent counter tests
check actual transferred bytes, failed opens, short reads, idempotent timing
completion, disabled footprint and the opt-in build hook. The adapter tests
reject nonnumeric extensions and check idempotent sanitization.

| Phase | Work |
| ---: | --- |
| 0 | Selection, recovery, native backfill and network admission |
| 1 / 2 | First inventory / metadata acquisition and publication |
| 3 | First read-only native sweep |
| 4 | Durable native delivery and inspection |
| 5 / 6 | Second inventory / metadata acquisition |
| 7 | Local-copy reconciliation |
| 8 / 9 | Final inventory / metadata acquisition |
| 10 | Final read-only native sweep |
| 11 | Final check/publication and explicit transport cleanup |

Guest phase times and worker CPU time are separate. HTTP elapsed includes
transport handling, callback storage and scheduling; it is not packet-only
latency. Body bytes exclude headers and TLS wire overhead. HAL calls/bytes are
API operations, not physical SD sectors. Metadata includes the guarded HAL
metadata operations and space queries; seeks, opens, closes and explicit syncs
are separate. Inclusive HAL time can overlap HTTP and CPU and must not be
added to them. The gate counts guest boot through first main-loop success, conservatively
including startup and recovery before the `sync selected` marker. Selection-to-
terminal time remains a diagnostic field. The earlier marker follows scope
recovery (`LiveSync.cpp:497–503`) and must not hide that work from the limit.
Phase totals and this conservative end-to-end interval have different boundaries;
CPU/HTTP/HAL intervals must not be added together.

## Retained before evidence

Firmware `84936a4a91e093933b1878b5289cc5a77cf81053` is the pre-speed candidate.
Its completed Pro synthetic diagnostic took 2,397.039 guest seconds, with
72,536/31,732 B heap minima, 459 guest HTTP 200 responses and no restart.
It passed the original functional checks but misses the new timing target.
Its fixture has 10,020 books; do not treat it as byte-identical to PR 315's
shape-matched fixture or derive a speedup ratio across different fixtures.

The old X3 diagnostic took 2,138.870 guest seconds and failed at
11,708/6,644 B with a blank terminal display. The worker's Complete state
was insufficient: the main loop could not restore the framebuffer. It fails
both the new time target and the unchanged memory/display gates.

The real Pro candidate twice completed the first inventory/metadata feeds,
then failed a CLI wait at the reading-state transition. The exit observer
proved QEMU remained alive and exited normally only after requested teardown.
It did not establish a firmware crash. A fresh pre-speed diagnostic now records
fixed control-failure categories and monitor state at that boundary. Incomplete
real runs are not full-refresh speedup denominators. Detailed retained evidence
and hashes are in [emu-testing-r6.md](emu-testing-r6.md).

## Storage invariants

`ProjectionStore::commit()` must continue to seal and sync the payload,
sync and close the reference/catalog stream, then publish through the sole
`index_.commit()` pointer. Existing sector padding prevents a later append
rewriting a sector named by a committed reference. The shared payload must
never receive the legacy engine's exclusive-create/truncate optimization.
Byte checks, hashes, compare/measure behavior and logical offsets remain exact.

The native adapter requests 200 inventory rows and 100 metadata rows: 51 and
101 pages for 10,020 books before auxiliary work. Measurements will distinguish
repeated acquisition, compact payload encoding, reference/numeric joins,
read-only sweeps and local-copy reconciliation. Any retained read window must
have bounded ownership, generation invalidation, exact identity checks and a
sparse/denied-admission fallback. Cancellation and publication cuts must leave
the previously committed projection readable.

Before/after phase ledgers and final artifact verdicts will be recorded here
only after the corresponding runs finish; no partial run is called a PASS.

## Maintained FAT counts

The port enables `MAINTAIN_FREE_CLUSTER_COUNT=1` in shared build flags, not
in a single source file: the switch changes the in-memory FatPartition ABI.
No disk format, API or partition layout changes. The count field is four bytes
per FAT volume; firmware builds must apply the same definition to every user.

The pinned SdFat oracle performs 1,500 queries while creating/deleting files,
then checks growth, truncation, preallocation and fresh-volume scans:

| Geometry | Before query sector reads | After query sector reads |
| --- | ---: | ---: |
| FAT16 | 95,622 | 0 |
| FAT32 | 1,534,314 | 0 |

The unmodified configuration fails the bounded-read regression. The maintained
configuration passes with exact counts against independently remounted volume
oracles. These are real FAT sector reads in a native sparse block-device test;
they are not emulator elapsed-time claims. Profile baselines were preserved
before changing the flag. Emulator phase effects remain to be measured.

## X3 workspace budget iterations

The instrumented before binary is frozen under
`dl/dev012-r6/work/profile-before-9c14c4f18/`. Its owned shape seed contains
10,020 books, 2,725 authors, 1,482 series and 5,135 EPUB files. The upload
setup resumed after an incomplete response; numeric verification completed
before either emulator used it. No firmware acceptance result depends on a
partial seed.

The first budget candidate is frozen under
`dl/dev012-r6/work/memory-662a7b777/default/`, SHA256
`38d32bf53eda8addfe6f4b1261366fb51fbf671737fcb5aade2d7fb9380fc473`.
It includes maintained FAT counts and three serialized workspace changes.
Offline GDB measurements from the exact ESP32-C3 ELFs show:

| Object | Before B | Candidate B | Mechanism |
| --- | ---: | ---: | --- |
| Index | 1,336 | 152 | Compact reference scratch; lazy legacy/summary codec |
| ProjectionStore | 4,288 | 1,704 | Smaller Index; borrowed/lazy checkpoint storage |
| CatalogFrame | 22,960 | 16,784 | One checkpoint buffer; metadata borrows idle journal scratch |
| CopyPass controller | 17,704 | 824 | Borrow existing row, record and scratch during sync |

The copy pass additionally reuses the existing projection and 3,680-byte
binding resolver, avoiding 24,848 B of duplicate live object storage in that
phase (allocator overhead excluded). Standalone download execution retains
owned buffers. These are object budgets, not a claim of equivalent measured
heap improvement at every phase.

The first fresh shape diagnostic already fails the unchanged heap gate:
32,688 B cumulative internal minimum during inventory, **80 B below** 32,768.
The instrumented before run measured 26,548 B at the same stage. The completed
scenario/late-phase verdict is still pending; this candidate cannot be promoted.
Evidence root: `captures/emu012/20261206-203453-64880/x3/`.

Native validation passed 64 index tests, 58 catalog/recovery tests (including
188 power-cut boundaries under two persistence models), 19 acquisition tests,
the refresh-metrics/FAT-count oracles, 35 adapter tests, the server boundary
and 25 UI boundary tests. Full emulator regressions remain authoritative.

## Validated compressed transport port

The PR315 gzip mechanism is adapted as a pull cursor in `lib/miniz`, beneath
the existing DeviceHttp/HttpPort boundary. Pro negotiates `Accept-Encoding:
gzip` for the existing catalog GET routes only. The HTTP framing layer keeps
its existing compressed spool; decoded JSON goes directly to the native row
parser. No second JSON file, DOM, cache format or server API is introduced.
The cursor checks optional header fields/header CRC, deflate completion,
CRC32, ISIZE, maximum output, cancellation and exact single-member EOF.
Unknown/stacked encodings fail. Identity responses remain supported.

The host cursor occupies 43,280 B (the physical ELF size will be measured).
Pro owns it strictly in PSRAM, once per worker session, and releases it at
transport retirement. X3 requests identity explicitly: its measured 32,264 B
largest block cannot admit this dictionary/state, and spending another 43 KiB
would violate its internal floor. This adds optional compression where the
workspace fits; it does not remove an existing X3 catalog feature or reduce
any gate. Native tests cover 959 gzip cases across fragmented inputs/outputs,
and the actual HAL/SDK transport tests cover content negotiation, footer
failure, identity fallback, cancellation and unchanged spool ownership.
Emulator timings for this port are pending.

## Post-metadata stack fault

A separate empty owned e2e server plus one generated local EPUB reproduces the
Pro hang without Tailscale or the real account. Two fresh copies stopped in
`_xt_panic` on CPU 1 while CPU 0 idled. Saved EPC1 points to
`_WindowOverflow8`, exception cause 1. A read-only Unix-socket GDB inspection
of this synthetic guest found the `booksync-worker` stack pointer **36 B below**
its 6,144 B allocation, with only 56 B of untouched prefix. Only code-symbol
names and byte counts were retained; no data registers or stack bytes were
saved. The symbols identify the nested local inspection → journal drain →
lifecycle match → phase HTTP → request construction path.

The worker now reserves 8,192 internal bytes, adding 2,048 B for this nested
path. The 1,064 B proof moves from the whole-sync owner into the already
fallible local scan owner, recovering that storage during catalog work. The
stack stays internal on Pro too. Host tests verify allocation failure, task
creation failure and suspended-before-free cleanup for the new budget; only
the emulator exercises the ESP32 register-window/SDK stack depth. Small-fixture
and required signed-in regression results are pending. Hardware verification
is a Full refresh with at least one local EPUB, successful native inspection
and main-loop completion, positive worker stack watermark and the unchanged
internal heap floors. No cache reset should be necessary.

## C3 display restoration and fixture correction

The first I/O candidate's connected tour fixture failed restoration after its
initial job: 97,064 B free, largest block 51,188 B versus the 52,272 B panel
buffer (1,084 B contiguous deficit). The worker had joined; repeated restore
attempts could not repair fragmentation. The pinned Arduino `Network.begin()`
initializes TCP/IP and network-event control that survives Wi-Fi OFF. The HAL
now prepares that control after parking regenerable foreground caches but
**before** releasing the framebuffer. This preserves the original contiguous
block for transient work rather than placing permanent control inside it.
The host lifetime oracle fails restoration with the old order and passes with
the new order, including control/release failure cleanup. Emulator verification
is pending.

The first complete X3 tour also failed to enter Book detail at 16,136/9,204 B.
The exact C3 ELF contains a 15,640 B Home widget controller, 26,120 B Catalog
controller and 11,192 B detail workspace. Covered parent activities retain
these allocations because pushing a child does not call onExit. That foreground
peak still needs correction; no successful X3 all-gate claim is made.

During the separate tiny stack diagnostic, an empty owned database shared the
shape fixture's Docker network and acquired the duplicate service alias
`postgres`. The shape application consequently returned inconsistent totals
and item counts. The empty project was stopped and the **owned shape app only**
restarted to retire those database connections. Fifteen subsequent page samples
(1, 50, 51, 100, 101, repeated three times) consistently returned total 10,020
and expected row counts. That numeric validation is retained under the fixture
state. The real server and account were unaffected.

Affected synthetic measurements are inconclusive, including late phase timings
from the two instrumented X3 attempts and the I/O all/refresh attempts. Earlier
valid inventory ledgers and independently observable memory/allocation failures
remain findings; they do not establish full timing acceptance. Synthetic parts
of the contemporaneous Pro I/O run also require a fresh gate. Real Pro timing
diagnostics use a different server and retain their evidence. No result files
were changed into passes or discarded.

## Covered foreground owners

Home now parks its 15,640 B widget cache while Library or Book detail covers
it; it restores the same page on return. Network cleanup cannot eagerly
restore a covered Home. Library keeps its 26,120 B cached presentation and
navigation, but retires the idle 41,512 B query scanner before Book detail
allocates. Returning creates a fresh query identity for the same location and
focus; account changes close the stale view. The native provider still resolves
the same BookKey after query retirement. No catalog limits or features change.

Native coverage passes the production cache-hook ownership harness, 99 catalog
surface tests, 65 provider/index tests, 25 UI boundary cases and the UI compile/
link/offline guard. Copied-state X3 tour verification remains pending. Hardware
verification: Home → Library → On card → Book detail → Back, including a paged
or filtered list. Check that Back restores its page/focus and Home restores its
original widget page; no allocation errors, clipped screens or cache reset are
expected.

## Visible-page query budget

`Queries.cpp` formerly retained 24 ranked rows (12,480 B) even for a three-row
page, and `StoredQuerySource` retained a 9,688 B remote catalog row in local-only
lists. Ranking now allocates once for the admitted limit (1,560 B for three,
12,480 B maximum), reuses it, and explicitly fails denied growth. Remote row
storage is allocated once only for a remote scan. These buffers cannot live on
the small task stack and belong to the cancellable query owner. This removes
20,608 B of unused payload from a three-row local query, before owner-pointer
overhead. Full 24-row queries retain capacity and behavior. The query count cap
now follows the durable index's 20,000-book limit; the former 10,000 cap rejected
the real 10,020-book catalog.

All 34 query tests and 65 index/provider tests pass, including allocation
failure/retry, three-to-24 growth, bounded 10,020-book scans and valid legacy
fixed-record compatibility. Copied-state verification is pending. Hardware:
open local and remote Library lists, enter Book detail, and return to the same
page; a 10,020-book saved catalog must not show an unsupported placeholder.

The fixture adapter now checks authenticated plugin pages 1, 51 and the final
page before every owned-server scenario. It retains only counts and page
numbers, fails inconsistent or undersized shapes, and attaches this numeric
proof to every scenario result. This prevents another mixed-database setup
from being accepted as a 10k catalog run. The separate progress-screen state
uses the same selected fixture without modifying or reseeding its catalog.

## Serialized read leases

`Index::reference/findReference` and `ProjectionStore::readCompactRow/Index`
now support an opt-in worker lease. LiveSync's two serialized stores enable it;
UI and standalone stores keep their previous per-call lifetime. Each leased
store retains at most one index reader and one immutable payload reader.
No payload reader is retained while its writer is open. All recover/begin,
resume, commit, cancel and destruction paths retire the applicable handles
before a generation can be selected or reused. A pack-slot change revalidates
its scope header; every row still checks the exact reference, index checksum,
row checksum, byte extent and alias. No table, response cache or new byte
buffer is introduced. HAL wrapper/backend storage replaces the repeated
open/close churn and must still be measured against X3's narrow margin.

A production native regression reads 100 rows and their native records with
two opens instead of 400, zero extra syncs; verifies old-key rejection at a
generation change, corruption rejection with immediate payload retirement,
and zero handles after cancel. All 60 catalog/publication cases pass,
including the existing power-cut oracles. Copied-state speed/heap verification
is pending. Hardware: full refresh twice on a 10k catalog, then browse and
refresh again; check terminal success and the unchanged memory gates.

## Bounded field prefetch

Worker compact index/row decoders reuse the first 512 bytes of their serialized
checkpoint scratch for input prefetch. This scratch is idle during inventory
joins and local scans; metadata backup uses the separate journal scratch.
The decoder returns any unread prefetch to the exact logical checksum boundary
before returning, so the next codec and reference-extent check see unchanged
positions. Standalone/UI readers without a worker lease keep direct reads.
No allocation or per-store byte buffer was added. A native multi-block/short-
final-read oracle verifies more than a threefold field-read reduction, identical
card bytes and row contents, failed seek rejection, safe retry and cleanup.
All 61 catalog/publication cases pass. The emulator must establish actual
guest-time savings and unchanged heap gates before promotion. Hardware:
refresh a large catalog twice and inspect both short and long metadata rows.

The three-row query budget alone does not fix the tour peak: its copied-state
run still measured 19,856/10,152 B at detail and 18,460/6,644 B in the connected
progress fixture. Library now also releases its 26,120 B presentation controller
and optional thumbnails while Book detail covers it. A <2 KiB return value keeps
only locations, source cursor descriptors, route and account identity. Returning
recreates a cancellable controller, validates the account, requests fresh rows
and preserves page, focus and nested Back history. Covered pixels are not
retained as a second framebuffer.

101 surface cases and the 25-case UI compile/link/boundary suite pass, including
actual controller destruction/recreation, nested source history and stale-owner
rejection. Copied-state heap and visual verification remain pending. Hardware:
Library → paged/filtered local or remote list → Book detail → Back → Back,
expect the same location/focus and no stale-account rows or allocation errors.

## Cold foreground buffers

Named heap checkpoints show the X3 local-list low watermark occurs at Library
entry (16,316 B), before detail. LocalState retained a 5,504 B native history
record buffer even with no history. NativeHistory now checks the recovered
stream's pending state at start and admits one fallible buffer only for a
nonempty walk, reuses it across records, and releases it at end/error. The last
borrowed path is cleared before retirement; card bytes are unchanged. Five
archive cases and 65 real facade/index cases pass, including denied admission,
empty streams without allocation, exact retry and multi-generation deduplication.
Emulator verification is pending. Hardware: browse an empty-history card, then
a card with reading history; positions must remain unchanged after reboot.

LocalState's 3,804 B layout editor is now an optional Home-owner allocation
created by an explicit edit, reused for subsequent edits, and retired with
Home. Lists, detail and network restoration do not reserve it. The real facade
regression verifies zero editor allocations on ordinary Home entry, denied
admission without writes or a stuck Pending result, successful retry, durable
Reset and reuse for a second edit. All 66 index/facade cases pass. Emulator
verification remains pending. Hardware: Home widgets → edit/reset → Back;
repeat after a sync, checking that saved layout and navigation still work.

WidgetHost also used to retain statistics (3,528 B), personal widgets (2,880 B),
achievements (720 B) and dust (256 B) on C3 even though its existing WidgetBuild
matrix excludes those widgets. Storage now follows those exact feature flags,
including independent overrides; the supported widget set is unchanged. This
removes 7,384 B of unused payload per C3 Home host, before alignment. No feature
was disabled to meet a gate. The native C3 link/size oracle and all 31 full-host
cases pass, as does the UI boundary suite. Actual copied-state verification is
pending. Hardware: compare the same Home pages before/after Wi-Fi sync, then
open Settings and Back; Pro retains all enabled rich widgets.

The same 512-byte worker prefetch now covers unchanged-payload comparisons in
`samePayload`, which otherwise retained field-sized reads during the second
and third catalog passes. Compare mode returns unused bytes to the logical
boundary and never flushes its read buffer as a write; the enclosing writer
restores its original append position even on mismatch. Three multi-block
comparisons take fewer than 30 field reads and leave both payload packs byte
identical. The existing 10,020-row delta regression now exercises worker mode;
all 62 catalog/publication cases pass. Emulator phase timing remains pending.
Hardware: repeat a full refresh with an unchanged catalog, then change metadata
on the test server and refresh; unchanged payloads must stay reusable and only
changed rows should append.

## Measured phase ledger so far

All times below are guest seconds from completed phases, not host elapsed time.
A stopped or incomplete job cannot establish whole-refresh speedup.

| Profile / phase | Before | Coalesced writes | Streaming gzip |
| --- | ---: | ---: | ---: |
| Real Pro / first inventory | 213.206 | 205.304 | 114.667 |
| Real Pro / first metadata | 556.134 | 551.809 | pending |

The same real first-inventory responses total 8,951,881 received bytes with
identity encoding versus 1,287,800 with gzip. Write coalescing reduced its
732,577 writes to 45,288 before compression, while preserving 16,751,013
written bytes and 442 syncs. It saved only about eight guest seconds there;
it was insufficient on its own. The first metadata phase still made 977,423
reads and 21,066 opens in the write-only build, explaining the subsequent
read-lease/prefetch work.

A valid, repaired X3 shape baseline (`frame-7c392df4f`) completed these phases:

| Phase | Guest seconds | Reads | Opens |
| --- | ---: | ---: | ---: |
| First inventory | 107.144 | 69,343 | 460 |
| First metadata | 395.150 | 975,082 | 21,066 |
| Second inventory | 137.055 | 775,427 | 10,514 |
| Second metadata | 511.179 | 1,724,150 | 30,976 |
| Local-copy reconciliation | 297.033 | 797,707 | 20,052 |
| Third inventory | 145.377 | 775,424 | 10,510 |

It remained unfinished beyond 1,800 guest seconds and was stopped with a
failed-budget diagnostic receipt at 1,813.114 seconds; its last internal
watermark was 33,700 B. Completed ledgers and numeric heap evidence remain
in its capture directory. This is not a passing binary or a full elapsed
baseline. The new monitor enforces the ceiling automatically.

## Shuffled metadata routing hint

The sequential hint cannot help metadata arriving in a different order from
the numeric inventory. Index now caches only the active generation's two end
aliases, probes an overflow-checked interpolated ordinal, and accepts it only
after decoding the complete checksummed reference and matching the exact alias.
Sparse, irregular or nonmatching probes retain the binary-search fallback.
The range is a routing hint, never book identity, and retires at every existing
generation/cancel boundary. Storage overhead is two 64-bit scalars and a flag
per index, with no per-row allocation or format/sync change.

A 10,020-row shuffled permutation, both ascending and descending near UINT64_MAX,
uses at most two reference reads per row plus two initial end reads; sparse and
overflow cases still resolve exact aliases and reject absent aliases. All 67
index/facade and 62 catalog/publication cases pass. Emulator timing remains
pending. Hardware: full-refresh a catalog whose displayed metadata order differs
from its numeric IDs, then repeat after additions/deletions; no missing or
mis-associated rows, altered publication order or lower heap gates are allowed.

## Match-journal absence routing

`MatchBindings::bind` and `retainedCopyClaim` formerly rebuilt a private route
and recovered its three possible journal paths for every remote row, including
server-only books with no receipt. The worker now streams the existing local
directory into a 256-byte bitset (259 B including state flags). Linked C3 DWARF reports
`MatchBindings` at 3,944 B versus 3,680 B before the hints: 264 B including
alignment. The numeric range cache makes each `Index` 200 B versus 176 B.
These are fixed owner costs, independent of catalog size. It proves only
negative routing membership; a positive/collision still runs all original
journal checksum, scope, source, revision and closed-file checks. A fully empty
inventory can skip route hashing too. No catalog-sized map, new format or
server request is added.

Canonical current/tmp/backup names are recognized case-insensitively for FAT.
Ambiguous names or incomplete inventory fall back to exact lookups. Close
failures remain errors. Every receipt mutation invalidates the hint before
publication; subsequent reads use ordinary recovery until the next safe worker
boundary rebuilds it. Both catalog read leases close before enumeration, so a
child handle cannot duplicate a retained reader for the same SD path.

27 native evidence cases pass, including 10,020 absent bindings with fewer than
ten storage lookups, mutation/fallback/rebuild, backup-only recovery, corruption
rejection, admission revocation, failed directory iteration, FAT name case,
unknown future names and bitset saturation. Capped OS-file catalog/resolver
checks also pass with hints enabled; all existing publication barriers remain.
Emulator phase/heap verification is pending. Hardware: cold/warm refresh with
no local copies, then with matched copies and after replacing one local file;
server-only rows must stay server-only and changed files must be revalidated.

## Complete X3 cold refresh: 993 before / 137 after

The before attempt uses frozen `99371eeff`, the after attempt `137d2b35b`, both
against the owned 10,020-book shape. Before failed on guest-clock control during
local-copy reconciliation; later phases are unavailable, rather than assigned a
successful total. After passes the entire gate and reaches first main-loop
success at **790.900 guest seconds from boot (13.18 minutes)**, with
32,948/19,628 B internal minimum/largest. Selection-to-terminal is 783.788 s.

| Phase | Before guest s | After guest s | Before reads | After reads | Before metadata calls | After metadata calls |
| ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 0 | 6.842 | 6.844 | 12 | 12 | 3969 | 3977 |
| 1 | 107.223 | 106.965 | 69343 | 69343 | 10608 | 10608 |
| 2 | 361.917 | 121.980 | 217587 | 83660 | 131645 | 61505 |
| 3 | 0.001 | 0.001 | 0 | 0 | 3 | 3 |
| 4 | 0.000 | 0.000 | 0 | 0 | 3 | 3 |
| 5 | 127.859 | 121.413 | 109622 | 109622 | 60733 | 60733 |
| 6 | 442.546 | 141.434 | 257759 | 123829 | 181518 | 111378 |
| 7 | incomplete | 29.758 | — | 40214 | — | 50120 |
| 8 | unreached | 122.042 | — | 109619 | — | 60727 |
| 9 | unreached | 138.819 | — | 123832 | — | 111386 |
| 10 | unreached | 0.001 | — | 0 | — | 3 |
| 11 | unreached | 0.114 | — | 10 | — | 18 |

The first metadata pass loses 70,140 metadata calls and 133,927 reads; the
second loses 70,140 metadata calls and 133,930 reads. These are the bounded
negative-route inventory and validated numeric lookup mechanisms described
above. There is no additional catalog-sized RAM cache. Explicit sync counts
for phases 1/2/5/6 remain **442/1049/462/889** before and after. First-inventory
write bytes remain 16,484,570 and second-inventory write bytes 9,194,842.
Metadata payload byte totals vary slightly with the per-device API state;
no byte-identical metadata payload claim is made.

The complete numeric timing/CPU/HTTP/storage ledgers are retained in
`~/booksync-review/captures/emu012/20261207-000427-59194/x3/phase-comparison-993-to-137.json`.
The Pro real-server ledger remains pending an exclusive signed-in run.

## Gapped numeric lookup brackets

`Index::findReference()` previously discarded a failed interpolated probe and
restarted binary search over the complete index. A 10,020-row shuffled fixture
with deterministic ID gaps reads **4,412,768 reference bytes** in either numeric
ordering. Keeping each CRC-checked probe as a narrower bracket reduces this to
**1,222,144 bytes**, including the speculative next-reference probe and initial
endpoints. Interpolation is limited to four probes before exact binary fallback;
every accepted row still requires its complete reference checksum and exact
alias. Overflow and sparse/missing cases retain fallback behavior.

There is no new allocation, retained cache or on-card format change. Only bounded
scalar search state is added on the stack; the existing reference scratch is
reused. All 69 index/facade and 62 catalog/publication tests pass, including
ascending/descending gapped input near UINT64_MAX and a corrupt intermediate
probe that must not publish an ordinal. The before regression fails
its six-reference-per-row budget in both directions; the changed implementation
passes. Receipts are `/tmp/emu012-r6-gapped-{before,full,catalog}.log` and
`/tmp/emu012-r6-gapped-full.xml`. Firmware/emulator comparison remains pending;
this host result alone is not a real-catalog speedup claim.

Hardware verification: refresh an unchanged catalog with deleted/gapped IDs,
then add/remove books and repeat. Check exact book/detail association and missing
ID rejection, successful terminal publication, unchanged heap floors and the
phase ledger. No cache reset is needed because the persisted layout is unchanged.

The real-catalog `137d2b35b` before diagnostic completed its first metadata phase
in **246.170 guest seconds**, with 64.256 worker CPU seconds, 61.647 HTTP seconds
and 175.479 inclusive HAL seconds. It made **173,001 reads / 171,851 seeks** and
received 102 complete responses. These overlapping timings must not be added.
The subsequent native boundary completed; this run has not yet reached final
settlement. The new bracket candidate is `b1219c5e2`, built successfully for
default and Pro in 90.79/65.14 host seconds. Fresh complete gates are running;
no after timing or final qualification is inferred from the host reduction.

## Foreground remote-row buffering

The supplemental 10,020-book tour reached Browse library but remained in
`Loading saved data` for 180 guest seconds after its refresh worker stopped.
The expired initial proxy makes that first attempt nonqualifying; a live-proxy
replay also reached the loading list. This prompted a host measurement rather
than an assumed renderer or server fix. `StoredQuerySource::read()` used the
unbuffered `ProjectionStore::read()` path: 100 remote rows caused **10,600 small
reads**. It now borrows the previous row's idle `IndexRecord::path` storage as a
512-byte synchronous codec window, then reloads that record before checking
on-card membership. The same fixture makes **6,300 reads**, with correct title,
author and verified file membership before/after file deletion.

There is no new allocation, static buffer, retained SD reader or scratch owner.
The existing path holds 1,025 bytes and is overwritten by the subsequent index
read anyway. Short or overlapping borrowed windows fail before I/O; a damaged
payload checksum still fails closed and all handles close. Legacy record
formats and worker checkpoint buffering are unchanged. The single commit pointer,
padding and payload/catalog/index sync order are unchanged.

All 35 query, 63 catalog/publication and 69 index/facade cases pass, plus the
query stack contract and 57 adapter/isolation tests. Emulator confirmation is
pending a rebuilt binary and the repeatable loaded tour. Hardware: after a full
refresh, open Library → Catalog → All books and open a remote Book detail; verify
populated rows and correct on-card membership, then remove a local fixture and
repeat. No cache reset is required.

## Complete real `137d2b35b` before phases

The real 10,020-book catalog settles at **1,205.477 guest seconds** from boot
(4,672.672 host seconds, 34,520/29,684 B, no restart). It fails the 900-second
budget and the normal-no-match logging issue described in the r6 findings.
It is retained as before evidence and does not qualify a binary.

| Phase | Guest s | Worker CPU s | HTTP s | Requests |
| ---: | ---: | ---: | ---: | ---: |
| 0 | 7.022 | 0.872 | 0 | 0 |
| 1 | 114.085 | 33.832 | 47.258 | 51 |
| 2 | 246.170 | 64.256 | 61.647 | 102 |
| 3 | 0.028 | 0.007 | 0 | 0 |
| 4 | 2.063 | 0.420 | 1.534 | 1 |
| 5 | 122.989 | 39.976 | 39.454 | 51 |
| 6 | 271.617 | 72.237 | 59.387 | 102 |
| 7 | 35.263 | 7.424 | 0 | 0 |
| 8 | 123.164 | 40.043 | 39.231 | 51 |
| 9 | 280.669 | 73.089 | 59.119 | 102 |
| 10 | 0.083 | 0.014 | 0 | 0 |
| 11 | 0.217 | 0.025 | 0 | 0 |

CPU/HTTP/HAL intervals overlap. The conservative boot-to-main-loop total has
different boundaries from phase sums. After timings must come from the new
exact binary, not from the host lookup-read reduction.

The guarded loaded tour confirms the foreground buffer path can decode the
10,020-book saved catalog and open a remote detail. It remains failed because
intentional query replacement was logged as a storage error; the r6 findings
retain its evidence and the separate cancellation classification fix. No
emulator speedup ratio is inferred from the shorter, interrupted before tours.


## Remaining disabled-card storage on C3

The `f536dbea4` refreshes complete at 787.715/786.950 guest seconds, but its
whole gate fails a later Home/progress fixture's largest block at 16,372 B.
Home still retained 1,032 B of rich-card payloads excluded by the existing C3
matrix, plus their account/publication state. Completing that same ownership
rule reduces its host ABI from 8,256 to 7,168 B, without disabling a feature or
changing book rows, catalog bytes or refresh thresholds. The target ELF also confirms 7,168 B. The focused screen replay passes at
33,272/27,636 B; fresh complete gates still determine qualification. The retained numerical per-phase comparison is
`phase-comparison-993-to-f536.json` in the X3 capture root named in the r6 findings.
Its first/second metadata phases are 121.869/137.688 guest seconds, versus
361.917/442.546 in the earlier completed phases. The older run is incomplete,
so there is no full-refresh before/after speedup ratio.


The exact `713d0e483` default binary now passes the complete synthetic10,020
`all` command (actual exit 0). Upgrade/full refresh take **786.913/786.960 guest
seconds**, with **33,044/28,336 B** and **33,020/28,336 B**. All 20 settings cycles
pass, including 18 guest 200s and one guest 401. The selected six captures were
visually reviewed; the small one-book plural-count wording remains documented.
The real X3 sign-in remains unproven, and required Pro after timing is still
pending the shared signed-identity lease. No final artifact is promoted yet.

## Adjacent compact-record read window

The device-1108 port at `e602349d4` completed the real Pro upgrade refresh at
**981.724 guest seconds** from boot. Its only qualification failure was the
unchanged 900-second timing limit; internal minimum/largest were
**34,496/29,684 B**. The retained case is
`~/booksync-review/captures/emu012/20261207-060549-22478/x4pro/upgrade/`.
It is a failed qualification, not a passing refresh candidate.

The compact-index decoder and row decoder previously each prefetched and
rewound the same payload file. They now share a window of up to 1 KiB borrowed
from existing worker/caller scratch across those adjacent records. Prefetch
stops at the validated reference's end. Each record still resets and validates
its own checksum; the caller checks the exact logical extent and alias before
returning any unused prefetch once. No allocation, retained cache or disk format
changes.

The regression for a small retained row fails before the change with three
reads, four seeks and 1,027 read bytes. Afterward it meets two reads, two seeks
and exactly 192 bytes, including its index reference. All 64 catalog/refresh
lifecycle tests pass, including multi-window rows, corruption, read failure,
recovery and unchanged publication bytes. This I/O result does not establish a
whole-refresh speedup; rebuilt Pro/X3 candidates must pass complete fresh
qualification.

The combined `ec770eee9` candidate then reached first main-loop success at
**929.756 guest seconds**, still above the unchanged 900-second limit. Its only
qualification failure was `refresh-time-budget`; internal minimum/largest were
**34,560/29,684 B**. The complete X3 gate passed all six scenarios (upgrade/full
refresh **721.115/721.099 guest seconds**), and the original signed-in snapshot
remained unchanged. Retain `captures/emu012/20261207-085534-5905/` as failed Pro
evidence; do not retry that source unchanged. The next combined build includes
the target branch's validated join-reference cache and native allocation budget
below, and must qualify both readers again.


The device-1108 branch then integrates target `f16116732`, whose local
`ReadWindow` also spans unchanged-payload comparisons. Keep that shared cursor
and its mode validation; extend it with the caller's bounded capacity (up to
1 KiB) and validated reference end. Both compact reads and comparisons stop at
that end, preserve independent checksums, and retain exact boundary/append
cursor recovery. The cursor remains local and borrows existing scratch.

A comparison regression now requires exactly the wire-reference and payload
bytes for sixteen unchanged rows. The target's prior reader fails with 8,306
bytes against the 3,064-byte bound; the integrated reader passes. All 68
catalog/refresh, 74 index and 36 query cases pass, including the target's new
corruption and cursor-recovery cases. Physical Pro/X3 builds pass. Fresh
copied-state gates and exact-head CI are required for this integration; earlier
candidate results are retained separately.

## Repeated and reverse joins (r6 follow-up)

`Index::findReference` predicted only the next physical row. Metadata can walk
the inventory backwards, and `ProjectionStore::append` repeated an alias lookup
after probing an unrelated pending ordinal. A retained immutable reader now
keeps one checksum-validated 32-byte wire reference, follows either adjacent direction,
and reuses the exact alias during append. Positional probes and pending writes
cannot overwrite that cache. Closing, failed reads and generation transitions
retire it. No disk format, padding, commit pointer or synchronization order changes.

The 10,020-row gapped, reverse/repeated host regression reads 10,297,152 reference
bytes before and 641,376 after, in both stored directions. The cache adds 32 bytes
per Index owner; firmware budget and emulator results must include that cost.
74 index, 28 catalog, 19 live acquisition, 63 catalog jobs and 36 query tests pass,
including corrupt candidates, failed closes and generation retirement.

The preceding source `713d0e483` completed the real Pro upgrade refresh at
983.527 guest seconds (3692.310 host seconds), terminal result 0/catalog 1, no
restart, internal minimum 32,084 B and largest 29,684 B. It fails both the 900-second
target and 32,768-byte minimum. Evidence: `captures/emu012/20261207-083653-95827/`
under the review directory. The existing signed snapshot remained unchanged.
Its X3 synthetic complete gate passed, but neither result qualifies a later binary.

## Native inspection allocation budget

The Pro upgrade run's low-water mark falls during native delivery/inspection,
from 35,524 to 32,084 B, then free memory recovers. Several cold, CPU-only
workspaces still used ordinary `new`, which follows libc's size-dependent heap
preference rather than promising PSRAM. Target ELF sizes include a 1,136-byte
queue walk, 2,688-byte NativeFrame and 2,936-byte PreparedCapture. Their nested
lifetimes compete with transport buffers despite available PSRAM. They, the
inspection scan/envelope, and native evidence/phase owners now use the existing
CopyWorkspace policy: explicit PSRAM on S3 and the original fallible unique owner
on C3. Allocation failure remains a visible deferred/error result; there is no
internal fallback on S3. No task, DMA or ISR storage moves.

A capability-allocator regression holds three sub-4-KiB owners concurrently,
checks internal free bytes are unchanged, injects nested PSRAM failure and
checks destruction releases every owner. All three allocator and 27 native
evidence cases pass, plus the compiled production native-phase admission and
empty-sweep checks. The following emulator run must establish the actual gain;
source analysis alone does not qualify the heap watermark. Hardware verification
is a Full refresh after importing 1025, with a native local file present: expect
no re-entry, pending unmatched capture retained, terminal catalog success, and
internal min/largest at least 32,768/16,384 B. No physical hardware was accessed.

A blank-state run of the exact old Pro `713d0e483` binary reads the allocator's
`malloc_alwaysinternal_limit` after startup: **4096 bytes**. This is runtime
evidence rather than an assumption from `platformio.ini` (whose custom setting
says 1024). The 1136/2688/2936-byte native owners are below that actual internal
preference threshold. The diagnostic seeds no account, reads no signed state,
returns success and retains only the numeric word plus ordinary synthetic
evidence under `captures/emu012/allocator-profile-*/`. New owners explicitly
request PSRAM regardless of libc preference; the required real gate must still
measure the resulting watermark.

## Shared compact-record read window

The real `c2e6d4461` upgrade refresh completes successfully at **921.255 guest
seconds**, 3640.461 host seconds, minimum **35,568 B**, largest **29,684 B**, no
restart. It fails only the unchanged 900-second target. Old boot, retained
login/Wi-Fi imports and WireGuard readiness pass; the signed snapshot is unchanged.
Compared with `713d0e483`, the native budget fix removes the observed heap breach,
but reference reuse alone is insufficient for the time target.

| Upgrade phase | Before `713d0e483` guest s | After `c2e6d4461` guest s |
| ---: | ---: | ---: |
| 0 | 7.121121 | 9.067248 |
| 1 | 113.005698 | 108.749315 |
| 2 | 179.801166 | 162.035119 |
| 3 | 0.028697 | 0.028671 |
| 4 | 1.061550 | 1.004941 |
| 5 | 123.305034 | 120.782122 |
| 6 | 198.458601 | 180.094272 |
| 7 | 34.622363 | 34.708799 |
| 8 | 122.930070 | 121.070230 |
| 9 | 199.425894 | 181.196418 |
| 10 | 0.082996 | 0.085314 |
| 11 | 0.217004 | 0.217465 |

First metadata reads fall from 68,468 to 41,234 and seeks from 67,318 to
40,084; syncs remain 1,049. Completed numeric ledgers and the comparison are
retained beside the failed case, which is not relabeled as a pass.

The next root cause is a redundant 512-byte read at the boundary between the
compact index and catalog-row codecs. Each codec independently rewound its
unconsumed prefetch, making the following codec read the same bytes again.
A local three-word cursor now spans both independently checksummed sections,
then returns unused bytes once at the exact referenced boundary. It borrows
the existing worker/foreground buffer and adds no heap allocation. Unchanged
payload comparisons use the same rule and always restore the append position.
Write encoding, sector padding, payload/catalog/index sync order and the sole
index commit pointer remain unchanged.

The new regression reads 17 short records in **34 calls / 8,850 bytes**, versus
51 / 16,891 before; 16 unchanged comparisons take **32 / 8,306**, versus
48 / 15,835. Both checksum sections reject corruption, failed reads retire the
read window, and a failed comparison preserves the published prefix and restores
the append cursor. All 196 catalog, index/facade, query and acquisition host
cases and three stack/lifecycle contracts pass. New physical-profile builds and
fresh complete copied-state gates are still required.

Hardware check after qualification: repeat Full refresh with an unchanged
catalog, then open Library and Book detail. Expect the same data and final
success, fewer SD reads, and no extra internal-heap buffer. No hardware was used.

## Retained reference cursor proof

The completed `f16116732` first real metadata phase records 31,231 reads,
30,064 seeks and 94.143162 guest seconds inside HAL calls. Its 161.143746
guest seconds are only slightly below the preceding 162.035119: HTTP elapsed
rose from 52.943293 to 59.118398 seconds. The existing shared codec window
reduces reads; a separate remaining cost is seeking to the position where the
retained reference reader already sits.

`Index.cpp` now retains a one-bit cursor proof alongside the existing validated
reference cache. A next-ordinal read can consume that proof instead of seeking.
Every physical positional probe, fallback probe, failed operation or reader
retirement invalidates it. Only a successful exact lookup can re-establish it.
Repeated cached aliases preserve their independent validity after positional
probes, but cannot claim that the physical reader moved back. Every reference
still passes the existing checksum and alias checks; missing/gapped/reversed
lookups retain exact fallback. No buffer or heap allocation is added. Publication
files, sector padding, payload/catalog/index sync order and the sole commit
pointer are unchanged. Target object sizes and guest effect require the fresh
build and gate; no full-run improvement is inferred from partial phases.

Three regressions cover a 10,020-reference feed in both stored directions,
interleaved positional/cache reads, misses, damaged candidates and reopened
leases. After the first reference, the sequential path performs **zero seeks**
versus **10,019** before, retaining **320,608 read bytes** in each direction.
The prior implementation fails both seek-budget tests when linked against the
new regressions; the new implementation passes all **77 index, 67 catalog-job,
38 query and 19 acquisition cases** (201 total). All three admission, native
phase and query stack contracts pass. Counterfactual receipts are under
`/tmp/emu012-r6-cursor-counterfactual/`; current XML receipts use
`/tmp/emu012-r6-reference-cursor-*.xml`.

Hardware verification after emulator qualification: refresh the large saved
catalog, then open Library, page forward/back, enter Book detail and return.
Repeat after a network failure and a fresh refresh; titles and counts must stay
correct, no stale generation may appear and the saved catalog must survive a
restart. No cache reset is required because the format is unchanged.

## Read-only logical extent without a physical rewind

`readCompactRow()` previously rewound unused prefetched bytes, then queried
the file position again to check the declared record length. Its private
read-only pack handle always seeks before the next record; no caller observes
that intermediate cursor. The decoder now validates
`physical position - unread bytes == declared end`, guarding both subtraction
and cursor bounds. It retains both independently checked sections, complete
reference extent and alias validation. Standalone codecs and comparison/writer
cursors retain their existing rewind and append-position recovery. There is no
new storage, allocation, on-disk encoding, padding or sync-order change.

The existing 17-row shared-window regression now enforces at most **34 seeks**
versus **51** with the old decoder, with the same reads and transferred bytes.
A new regression builds validly checksummed references with lengths one byte
short/long; both buffered and unbuffered decoders reject them. Exact records
remain readable with nonzero prefetched padding, and reads leave the payload
byte-identical. The old implementation fails the seek budget; the new one
passes all **202 selected host cases** and all three stack/phase contracts.
Counterfactual evidence is `/tmp/emu012-r6-logical-end-counterfactual/`; current
receipts are `/tmp/emu012-r6-logical-end-*.xml`. Guest speed remains a fresh-gate
measurement, not an extrapolation from these call counts.

Both intermediate `a8efa5c66` firmware builds succeed. The X3 ELF confirms
`Index` remains **232 B**: the cursor bit fits existing padding. `Queries` is
**8,320 B**, retaining the 9,792-byte reduction. These intermediate bins are
frozen under `work/cursor-a8efa5c66/` and are not qualified or promoted; the
logical-extent change requires new exact binaries and complete gates.

Hardware verification after the emulator gate: Full refresh, open Library and
Book detail, repeat a refresh with unchanged books, then restart and verify the
saved catalog. Interrupt network connectivity during a repeat and retry;
previously published rows must remain readable. No cache reset is required.

## Complete `bcdde394c` X3 phase ledger

Both cases use the same owned 10,020-book fixture. The before `f16116732`
independent refresh completes in **719.623 guest seconds**, the after case in
**718.268**; this is a small observed reduction, not a claimed large gain from
seek counts. The after binary passes the whole `all` command. Earlier larger
speed reductions and their separate causes remain above.

| Phase | Before guest s | After guest s | Before reads | After reads | Before seeks | After seeks |
| ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 0 | 6.844362 | 6.844362 | 12 | 12 | 0 | 0 |
| 1 | 107.023488 | 107.015851 | 69343 | 69343 | 1 | 1 |
| 2 | 112.607438 | 112.509885 | 63626 | 63626 | 30064 | 20044 |
| 3 | 0.001641 | 0.001635 | 0 | 0 | 0 | 0 |
| 4 | 0.000430 | 0.000431 | 0 | 0 | 0 | 0 |
| 5 | 113.386968 | 113.331290 | 99606 | 99606 | 40085 | 30066 |
| 6 | 120.545121 | 120.233951 | 93815 | 93815 | 70147 | 50108 |
| 7 | 21.783744 | 21.490099 | 30234 | 30234 | 30059 | 20040 |
| 8 | 114.119720 | 114.020477 | 99603 | 99603 | 40085 | 30066 |
| 9 | 121.663345 | 121.175212 | 93819 | 93820 | 70147 | 50108 |
| 10 | 0.000778 | 0.001636 | 0 | 0 | 0 | 0 |
| 11 | 0.115434 | 0.114270 | 10 | 10 | 0 | 0 |

Complete CPU/HTTP/HAL/request/byte/sync measurements and the source comparison
are in `full-refresh/complete-phase-ledger.json` and
`full-refresh/phase-comparison-f16-to-bcdd.json` under
`~/booksync-review/captures/emu012/20261207-135847-92957/x3/`.
The real Pro before/after table must come from its own completed cases.

## Complete `bcdde394c` Pro upgrade phase ledger

Both cases complete the real 10,020-book catalog. Before `f16116732` fails its
900-second target at **902.294 guest seconds**; after `bcdde394c` passes this
scenario at **895.792**, with 35,524/29,684 B internal heap and no restart.
The independent Pro refresh and whole command remain pending. Host elapsed
rises from 3001.300 to 3638.511 seconds; no host-time improvement is claimed.

| Phase | Before guest s | After guest s | Before reads | After reads | Before seeks | After seeks |
| ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 0 | 8.978817 | 9.598307 | 12 | 12 | 0 | 0 |
| 1 | 118.468382 | 117.685373 | 1004 | 1004 | 1 | 1 |
| 2 | 161.143746 | 159.451128 | 31231 | 31231 | 30064 | 20044 |
| 3 | 0.029176 | 0.029465 | 7 | 7 | 0 | 0 |
| 4 | 1.106853 | 1.032724 | 182 | 182 | 28 | 28 |
| 5 | 117.551870 | 116.810219 | 31280 | 31280 | 40085 | 30066 |
| 6 | 175.190677 | 172.146285 | 61590 | 61590 | 70147 | 50108 |
| 7 | 25.791129 | 25.468052 | 30402 | 30402 | 30059 | 20040 |
| 8 | 117.932221 | 117.834276 | 31277 | 31277 | 40085 | 30066 |
| 9 | 173.494583 | 173.083390 | 61593 | 61593 | 70147 | 50108 |
| 10 | 0.087673 | 0.086628 | 8 | 8 | 0 | 0 |
| 11 | 0.226932 | 0.222995 | 11 | 11 | 0 | 0 |

Full CPU/HTTP/HAL/request/byte/sync fields are in the complete phase ledger and
`phase-comparison-f16-to-bcdd.json` under
`~/booksync-review/captures/emu012/20261207-140018-93564/x4pro/upgrade/`.
The before failure remains failed; a passing individual scenario does not
qualify the complete Pro command.

## Final real Pro full-refresh ledger

Completed real 10,020-book refresh: **1,205.477 → 841.748 guest seconds**
(`137d2b35b` before, `bcdde394c` after). The before run completed but failed its
time/error-line gate; it is a timing denominator, not a qualified artifact.
The after run passes its complete gate, with internal min/largest
**35,524/29,684 B**, no restart and main-loop
result 0/catalog 1. CPU/HTTP/HAL values overlap and must not be added.

| Phase | Before guest s | After guest s | After CPU s | After HTTP s | Before / after reads | Before / after seeks |
| ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 0 | 7.022412 | 8.829199 | 0.910513 | 0.000000 | 12 / 12 | 0 / 0 |
| 1 | 114.084520 | 103.886855 | 33.160123 | 38.549605 | 1004 / 1004 | 1 / 1 |
| 2 | 246.169627 | 151.250375 | 48.904212 | 53.260231 | 173001 / 31231 | 171851 / 20044 |
| 3 | 0.028161 | 0.028570 | 0.006711 | 0.000000 | 7 / 7 | 0 / 0 |
| 4 | 2.063363 | 1.081829 | 0.371407 | 0.549548 | 182 / 182 | 28 / 28 |
| 5 | 122.989127 | 111.358990 | 37.861226 | 37.790343 | 41283 / 31280 | 50105 / 30066 |
| 6 | 271.617205 | 161.473492 | 54.102998 | 54.466917 | 213188 / 61590 | 221954 / 50108 |
| 7 | 35.262666 | 24.160801 | 5.262308 | 0.000000 | 40230 / 30402 | 40079 / 20040 |
| 8 | 123.163815 | 110.198235 | 37.810658 | 35.552027 | 41280 / 31277 | 50105 / 30066 |
| 9 | 280.668880 | 166.910215 | 54.090474 | 58.619399 | 213191 / 61593 | 221954 / 50108 |
| 10 | 0.083006 | 0.083047 | 0.013796 | 0.000000 | 8 / 8 | 0 / 0 |
| 11 | 0.217084 | 0.221191 | 0.027479 | 0.000000 | 11 / 11 | 0 / 0 |

Complete numeric bytes, writes, opens, metadata calls, closes and explicit
syncs are in `full-refresh/complete-phase-ledger.json` and
`full-refresh/phase-comparison-137-to-bcdd.json` under the final Pro evidence
root. No publication format, padding, single commit pointer or durability
ordering is changed. No API/server change is needed.
