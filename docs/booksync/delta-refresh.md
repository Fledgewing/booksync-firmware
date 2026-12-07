# Everyday firmware delta refresh

Status: building on 0.12; fast delta approved by the user, 12-06 (2026-12-06).

The user approved: “fast delta for now; genre and tag only edits do not happen often enough after import to worry about, and they will be covered later another way.” Tag-only and genre-only edits, and equal-count scope or collection swaps, are left to Full refresh. There is no rolling validation or periodic detail sweep. 0.11 and Orbify PR 318 remain unchanged; implementation is in booksync-firmware on dev/0.12-device.
This proposal adds no server code, endpoint, service or physical-device operation.
The implementation base is booksync-firmware `origin/dev/0.12-device` at
`b1219c5e2` (rebased integration base). Orbify PR 318 and the other 0.12 worker worktree are outside this change.

## Platform scope

| Platform | This change |
|---|---|
| Android / KOReader | Unchanged; its companion worker is outside this repository. |
| X4 Pro | The shared bounded ProjectionStore delta; guest measurements below. |
| X4 Classic | The same S3 delta path; physical build and native simulator CI, no matching QEMU machine. |
| X3 | The same streaming protocol and bounded workspace on internal RAM; guest measurements below; unchanged memory floors. |

A short Home/Library activation requests delta. A one-second hold, the Full refresh menu and the refresh screen's **Start over** action request the full baseline repair; that intent survives warm restart. A normal request with a compatible checkpoint uses delta. A missing checkpoint needs one full baseline; there is no rolling or periodic detail validation.

## Measurement before implementation

The source reference throughout is BookOrbit
`c1dd6b4f1947ff50843a155e12e70f1e7d15f0c7` (the repository pin).
The preserved Orbify `tools/e2e/probe_delta.py` investigation observes catalog replies through the existing plugin
interface; its optional mutations use only the disposable kit's admin API.
The helper refuses arbitrary origins and requires the owned Docker project.
Only response field names, counts, host durations and boolean comparisons are
written to its report. The recorded [observations](../../test/host/catalog_jobs/delta-api-observations.json)
include passing assertions for the measured clock and membership behavior.
These are API measurements, not emulator guest timings.

The isolated shape seed failed during upload at ordinal 7,912 with a malformed
HTTP status line. This is retained as a setup failure, not retried into a passing
10k result. The initial matrix experiments used that partial synthetic catalog. The transport bug was then fixed by draining and reusing the owned local HTTP connection, with no replay of failed uploads. A separate fresh seed completed all 10,020 uploads and its final count was verified. Only that verified fixture is eligible for the guest timing runs.

Measured response structure:

| Existing route | Observed information | Limit / missing information |
|---|---|---|
| `catalog/books` | `total`, `size`, `page`, `hasNext`, book `updatedAt`, `addedAt`, authors, primary series, formats, cover presence, read state, progress, last-read time | 100 accepted; 200 and 500 rejected with 400. No membership digest or list revision. |
| `catalog/manifest` | Cursor, `manifestVersion`, `restartRequired`, IDs, titles, authors, primary series, files with `contentVersion`, hash, device path and size | 200 accepted; 500 and 501 rejected on the verified 10,020-book fixture. No book clock, tags, genres, read state, total or page size in response. |
| `sections/libraries` | Complete `items` array with member count, reading count, previews | No library membership revision or book-ID digest. |
| `sections/collections` | Collection entries and counts/previews | No collection revision in the plugin projection. |
| `sections/smart-scopes` | Scope entries and optional counts/previews | No predicate, predicate revision or membership digest in the plugin projection. |
| `catalog/books?fields=id` | HTTP 400 | There is no server-side field-selection option. `ids=` is an input filter, not an IDs-only output. |

The book-list input filter accepts up to 200 IDs and the manifest input
filter up to 500 IDs; both return normal rich rows. Page-size ceilings are
100 books and 200 manifest rows, matching the measurements
(`server/src/modules/koreader/dto/koreader-catalog-query.dto.ts:87,113-121,175,200-208`).
Firmware's JSON projection reduces retained memory, not server response bytes.
Book-list mapping is `koreader-catalog.service.ts:1187-1205`; manifest mapping
is `:599-669`; collection/library/scope projections are `:852-916`.

### Change-detection matrix

The measured columns describe isolated API writes on synthetic EPUBs, before
and after each write. A negative clock result does not mean the detail stayed
unchanged. In particular, tag/genre details changed without a manifest-row
change. Author-only edits changed the manifest but not the book clock.

| Change | Book clock advances? | Other observed / source signal | Required refresh action |
|---|---|---|---|
| Added book | Yes, measured (new row) | Newly visible ID and total; insertion initializes clock | Hydrate new ID, update every affected index. |
| Title edit | Yes, measured | Manifest row changes | Watermark walk plus changed-row hydration. |
| Description edit | Yes, measured | Manifest row unchanged; detail changes | Clock selects the changed row; descriptions are not exposed by the current 0.12 offline model. |
| Author-only edit | **No**, measured | Manifest authors change | Full lightweight manifest or list census; invalidate affected author facets. |
| Tag-only edit | **No**, measured | Detail changes; manifest row unchanged | Approved exception: manual Full refresh; no tag projection is added here. |
| Genre-only edit | **No**, measured | Detail changes; manifest row unchanged | Approved exception: manual Full refresh; no genre projection is added here. |
| Age/content policy | No independent age field in the pinned book-edit DTO | Policy is user tag/genre inclusion/exclusion; changing account rules need not write books | Census the whole accessible ID set, including equal-count replacements. Source-backed, not mutation-measured yet. |
| Cover added/replaced | Yes, measured | Manifest row unchanged; detail changes | Hydrate the clocked row and publish a new catalog generation (cache keys include generation). |
| Primary/secondary series replacement | Yes, measured | Manifest changes for primary series; secondary relation needs scoped reconciliation | Rebuild primary-series membership from the committed rows; secondary-series offline membership is not yet represented. |
| Removed book | No surviving row to timestamp, measured | Total decreases; recent head can remain identical | Complete accessible-ID census; do not rely on net total difference alone. |
| Move library | **Yes**, measured on the verified 10,020-book fixture | Move writes `books.updatedAt` and file paths | Update accessible IDs and manifest transfer paths. Dedicated offline library membership is not yet represented. The existing move API also changed the filtered manifest row and preserved visibility in the destination library. |
| Collection add/remove | **No**, measured | Detail collections change; scoped membership changes | Outside fast delta: manual Full refresh. This store currently refreshes collection totals only. |
| Equal-count collection replacement behind page 1 | **No**, measured | **Same total and same first 100 IDs** | Approved exception: manual Full refresh; equal heads/totals cannot detect it. |
| SmartScope predicate change | **No**, measured | Book detail can remain identical | Outside fast delta: manual Full refresh; opaque offline memberships are not yet represented. |
| Reading / read / unread / want-to-read | **No**, measured for all four | Book detail changes; manifest unchanged | Reconcile state using a full list-row census and shelf membership. |

Source corroboration: recently-updated sorts `books.updatedAt`, not metadata,
file or user-state clocks (`server/src/modules/opds/opds-book.service.ts:91-92`).
Scalar book edits call `BookRepository.updateMetadataFields`, which bumps the
book clock (`server/src/modules/book/book.repository.ts:2586-2606`). Author,
genre and tag replacements are separate calls
(`server/src/modules/book/book.service.ts:2133,2159-2178`). Collection membership
writes only `collectionBooks`
(`server/src/modules/collection/collection.repository.ts:102-111`). Library
moves explicitly bump the book clock
(`server/src/modules/book-move/book-move.repository.ts:385-397`). Secondary series
replacement bumps it too
(`server/src/common/services/series-membership.service.ts:149-166`). Account
content filters live separately from books
(`server/src/modules/user/content-filter.repository.ts:85-116`;
`server/src/common/utils/content-filter-sql.utils.ts:11-26`).

## Approved implementation on 0.12

Normal refresh walks recently_updated pages back to the last successful server-clock watermark with a 120-second overlap, including tied timestamps across page boundaries. A complete manifest supplies the cheap author check, exact ID census and updated transfer paths for library moves. Missing IDs become tombstones by omission from the staged canonical index. A bounded list-row state census catches reading changes that do not advance book timestamps; it does not fetch details or perform rolling validation.

Tag-only and genre-only edits, and equal-count collection/SmartScope swaps, are outside fast delta and are left to manual Full refresh. This 0.12 model does not yet expose tag, genre, description or opaque-list memberships offline; Full refresh rebuilds all fields the current model represents. No probe claims to detect those invisible changes. Optional asynchronous file embedding is never required for correctness of this approved scope.

ProjectionStore stages changed payload records, the exact surviving reference set (including derived author/series/reading memberships), totals and watermark. The new reference index is the only commit pointer. Unchanged payload references are reused, rather than copying or parsing the whole catalog into RAM. Failure or interruption leaves the old pointer and watermark selected. A full repair rebuilds a baseline when the saved layout has no delta checkpoint. The current 0.12 store materializes author, primary-series and reading memberships, plus manifest transfer paths. Opaque library/collection/SmartScope member lists are not yet represented by this store; this change does not add those offline list features. Counts still come from the existing dashboard.

The worker uses bounded scratch allocated once, including an eight-ID hydration batch, two 20,000-bit sets, and 512-byte reference transfer buffers. The inactive full-refresh checkpoint shares storage with the delta workspace. SHA-256 summaries stored in each committed reference avoid reading full payloads during the census; older references receive one complete baseline. No per-book heap allocations or catalog-sized JSON trees are introduced. Both Pro and X3 must retain the required internal free/largest-block floors of 32,768/16,384 B. UI code continues to call BookSync's library interface; protocol access stays private to the BookOrbit adapter.

## Regression and emulator acceptance plan

Cover every matrix row, including a metadata change on an old book behind the
watermark; >100 changed books; equal timestamp ties crossing pages; the 120 s
overlap; clock rollback and missing clocks; duplicate/moving offset-page rows;
net-zero add/remove; equal-count membership swaps behind page 1; inaccessible
books; and a scope whose policy changes without modifying its books.

Inject cancellation, network failure and failed writes before/after every
publication boundary. Assert byte-equivalent previous responses and unchanged
checkpoint until commit. Retry from staging must be idempotent; never retry a
failed scenario into green. Compare all offline filters and sorts against the
existing server oracles after publication, not just detail fields.

After implementation and source-appropriate host checks, build all three
firmware profiles. On copied synthetic cards with one identical committed
10,020-book baseline, run independent N=0, 10, 500 cases plus deletion and
membership replacement. Report refresh-only guest seconds separately from
boot/navigation, requests/bytes, internal minimum and largest block. Failed
runs stay in the report. The completed results follow.

### Guest results on the verified 10,020-book fixture

All ten runs passed, using instrumented physical firmware from
`877ad7b740d4cd917b9ad8a3981a726edea230cb`. Later changes repair native UI
paging, test instrumentation and Wi-Fi event readiness; the measured catalog
acquisition algorithm is unchanged. See the [numeric receipt](delta-refresh-results.json), including
firmware hashes, changed/removed counts, heap evidence and failed-attempt history.
Both cards start from the same committed BSI5 baseline and advance together.
N=10 and N=500 are metadata edits; removal and library move each affect one book.
There is no Full/start-over flag in these runs.

| Change | Pro refresh s | X3 refresh s | Pro boot → success s | X3 boot → success s |
|---|---:|---:|---:|---:|
| N=0 | 75.542 | 125.451 | 85.680 | 136.271 |
| N=10 | 73.480 | 125.927 | 83.615 | 136.730 |
| N=500 | 84.895 | 136.422 | 95.025 | 147.225 |
| Removal | 74.500 | 125.838 | 84.637 | 136.641 |
| Library move | 73.479 | 125.841 | 83.615 | 136.644 |

Refresh time is normal job selection through successful publication, measured
on the guest clock. Boot-inclusive success time is reported separately, rather
than discarding startup/admission cost. The minimum internal heap was 67,956 B
on Pro and 33,076 B on X3; the smallest observed internal blocks were 31,732 B
and 17,396 B respectively. These combine heap walks with numeric SDK admission,
post-publication and historical minimum/integrity evidence. All meet the
32,768/16,384 B floors. Every final heap walk was complete and integrity passed.
These are emulator results for an unbound catalog, not physical-device evidence
or a qualification of every possible local-copy workload.

**The one-minute goal is not met on this 10k fixture.** Even N=0 requires a
complete manifest and reading-state census because the existing API has no
membership revision or user-state clock. The fixed cost is roughly 75 s on Pro
and 125 s on X3. There is no claim that small deltas complete in under a minute,
and no rolling validation or silently omitted reading-state changes.

The library-move fixture initially created its owned destination directory as
root. The SSE stream reported a permission failure and no book moved; both
failed setup requests are retained. Giving that disposable directory application
write permission fixed setup. Only after confirming the move through the plugin
API did either guest run. No user server was mutated.

The real no-change protocol uses the shared signed-identity lease and an
owned copy of the signed-in Pro snapshot. It prepares a compatible baseline
read-only, then times a second no-change delta. Results and lease status are
reported separately in PR #140; this receipt covers synthetic measurements.
The original snapshot is never run or modified; its hashes are checked before
and after the owned-copy experiment. An earlier read-only baseline failed
unreachable after 12 GETs; its failure and unchanged-original receipt are retained.
A later read-only baseline completed 10,020 books, but the following cold-boot
delta failed on its first TCP connection before any response bytes. Its failed
receipt and unchanged-original hashes are retained. The lazy Tailnet readiness
flag was being cleared by every unrelated Wi-Fi event; a compiled callback
regression reproduces the failure on scan/IPv6/other notifications. The fix only
clears readiness on address loss, disconnection or stop. Post-fix real timing
and qualification are reported in the PR, separately from this synthetic table.

### Validation evidence

`DeltaRefreshTest.cpp` and `RefreshLifecycleTest.cpp` cover clocked edits,
author-only changes, state-only changes, net-zero accessible ID replacement,
removal, library-path changes, overlap/ties, more than one recent page, rejected
feeds and writes, and publication interruption. Approved invisible tag/genre and
opaque-list changes remain explicitly manual Full cases. The native process
power-cut oracle passed 64 scenarios with 18 cut points and compares every
catalog authority file. The 10k bounded model also exercises resume and rejected
staging. Legacy references get one baseline rather than an unsafe partial delta.

Physical Pro, Classic and X3 builds pass the 512-byte application-frame gates.
The local retained host suite passed all except a renderer stub subsequently
fixed and verified by the focused memory suite; exact-head CI remains the final
aggregate authority. Emulator adapter regression tests cover hard host/guest
time budgets, incomplete heap walks, SDK fragmentation and privacy filtering.
The seed transport tests assert drained connection reuse and no replay of a
failed POST. The 0.11 Android scheduler changes do not apply to this repository
and were not copied or pushed to that line.

## 0.12 publication contract

The requested 0.12 port is implemented here, rather than deferred. Catalog rows, derived memberships, deleted IDs and the watermark are published by ProjectionStore's single commit pointer. The disposable inventory feed is never the UI's publication authority; a resumed attempt compares against the committed catalog, so an inventory-only completion cannot hide pending author or path changes. Old projection readers remain pinned until publication.

Migration uses BCP7's checksummed watermark trailer, BCS2 baseline-start clock,
and BSI5/BSD5 immutable row summaries; BCP2–6 and BSI4 remain readable. A legacy
catalog without the required watermark/fingerprint gets one Full baseline.
Stage records, surviving references/tombstones, derived memberships, totals and
the watermark; flush/validate the stage; publish only the canonical reference
commit pointer. After interruption discard or resume private work against that
same committed generation. Never make inventory completion an independent
publication. Future Android integration must use its owned worker and the same
adapter capabilities; opaque offline memberships require their own model work.

Android and 0.11 behavior are unchanged. No server code, new endpoints,
components, physical devices, releases or tags are involved.

## Radio and transport ownership

C3 reads the existing acquisition clock after radio startup, then reserves its
catalog owners before enumeration, with explicit free-heap and largest-block
headroom checks. It does not reserve a
32 KiB TLS arena while its framebuffer is live at boot; an admitted TLS worker
reserves that arena after display parking and before connection. S3 keeps its
PSRAM reservations. These lifetime changes address failed X3 heap-floor and
framebuffer-restoration runs; qualification remains required.

Catalog GETs opt into the pinned SDK's clean, origin-scoped keep-alive support.
Only completely consumed, validly framed network responses may retain a socket.
Private request headers are cleared between pages. Other requests and writes
start fresh; worker teardown closes all sockets and releases trust/TLS ownership.
There is no retry of an uncertain write. Confirming outgoing remote work causes
a new incoming snapshot when necessary, without forcing every file binding to
be hydrated again. Actual file-binding changes retain the rebinding path.

The private inventory namespace rejects native source/path/state data and mirrors
the manifest label exactly. Its unchanged SHA-256 row summaries can therefore
reuse a reference without seeking through the payload pack to compare an
unbound index prefix. Canonical native bindings retain the exact index-payload
comparison. This targets the redundant per-row seeks observed in a quiet
10k census without adding an authority, sweep or server endpoint.

C3 catalog paging returns the idle 5,504-byte lifecycle scratch and uses one
metadata-sized merge buffer only when the complete registry census proves no
local bindings. Exact binding workspaces are allocated once on the first real
receipt operation; empty catalogs retain only the small routing hint. The
manifest cursor reuses its token buffer after sending a request, retaining a
64-bit repeat fingerprint (a collision conservatively rejects the page).
Socket-control and SHA first-use locks initialize before lending the display;
the existing acquisition-clock GET precedes the large C3 catalog allocation.
These changes preserve normal TCP teardown and the heap floors.

C3 teardown also rebinds the renderer after framebuffer reallocation, before
restoring any activity caches. The old network path freed/reallocated display
storage while `GfxRenderer` retained the old pointer; repaint could overwrite
freed heap blocks. A moved-buffer regression runs the production pixel writer
against retained heap canaries. Opt-in measurement builds emit numeric SDK heap
minimum/integrity proofs after publication. An incomplete emulator heap walk
fails explicitly; omitted regions are never presented as numeric floor samples.
The raw FreeRTOS worker explicitly calls lwIP's thread cleanup after its clients
return and before terminal suspension, releasing that task's netconn semaphore.
The pre-display SHA warm-up uses an update above the SDK DMA threshold so shared
GDMA channels are initialized at that same early control boundary.
The C3 warm-up input must be mutable internal RAM: the SDK silently takes its
non-DMA fallback for flash input. A compiled physical-path regression checks
DMA threshold, alignment and stack lifetime, plus socket/hash failure cleanup.


## Post-integration checks

A further X3 no-change run after the library move completed the catalog but
failed the largest-block floor (12,276 B). That run is retained as a failure.
Persistent Tailnet flag/NVS controls are now initialized before lending the
framebuffer. The production park/restore lifetime oracle fails against the
previous callback and passes with this ordering. The same 10,019-book case
passes at 125.768 refresh guest seconds (136.588 boot-inclusive), 33,132 B
internal minimum and 17,396 B largest block, with complete/integral heaps.
Its source and immutable firmware hash are in the numeric receipt.

The successful real baseline also wrote the firmware's existing `relay_regions`
cache. That was the sole field its next boot's identity audit did not recognize.
The audit now accepts this named typed cache while keeping the identity
fingerprint unchanged across cache updates; unknown fields and wrong types
remain errors. Two independent read-only process boots and all 58 read-fault
cuts pass. The original signed-in snapshot remains unmodified.
