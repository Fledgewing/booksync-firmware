# Everyday firmware delta refresh

Status: building on 0.12; fast delta approved by the user, 12-06 (2026-12-06).

The user approved: “fast delta for now; genre and tag only edits do not happen often enough after import to worry about, and they will be covered later another way.” Tag-only and genre-only edits, and equal-count scope or collection swaps, are left to Full refresh. There is no rolling validation or periodic detail sweep. 0.11 and Orbify PR 318 remain unchanged; implementation is in booksync-firmware on dev/0.12-device.
This proposal adds no server code, endpoint, service or physical-device operation.
The implementation base is booksync-firmware `origin/dev/0.12-device` at
`ffb918ba9` (rebased integration base). Orbify PR 318 and the other 0.12 worker worktree are outside this change.

## Platform scope

| Platform | This change |
|---|---|
| Android / KOReader | Unchanged; its companion worker is outside this repository. |
| X4 Pro | The shared bounded ProjectionStore delta; guest measurements required. |
| X4 Classic | The same S3 delta path; physical build and native simulator CI, no matching QEMU machine. |
| X3 | The same streaming protocol and bounded workspace on internal RAM; guest measurements and unchanged memory floors required. |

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

The book-query DTO supports `ids` up to 200 and manifest up to 500, but they
still return normal rich rows (`server/src/modules/koreader/dto/koreader-catalog-query.dto.ts:87,113-121,175,200-208`).
The deployed synthetic API rejects manifest size 500 despite the DTO ceiling; firmware retains the measured size 200. Firmware's JSON projection reduces retained memory, not server response bytes.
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
| Move library | Yes, source-backed | Move writes `books.updatedAt` and file paths | Update accessible IDs and manifest transfer paths. Dedicated offline library membership is not yet represented. Guest move mutation below verifies the existing move API. |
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
runs stay in the report. Pro and X3 results remain pending.

For the real no-change case, acquire the existing shared signed-identity lock,
copy the immutable signed-in Pro snapshot into a new owned run directory and
run only that copy. All real-server traffic stays read-only through existing
plugin routes. The lock was busy during initial investigation; no source
snapshot has been copied or modified and no real API result is claimed yet.

## 0.12 publication contract

This is the implementation target, not a later port. Catalog rows, derived memberships, deleted IDs and the watermark are published by ProjectionStore's single commit pointer. The disposable inventory feed is never the UI's publication authority; a resumed attempt compares against the committed catalog, so an inventory-only completion cannot hide pending author or path changes. Old projection readers remain pinned until publication.

Android and 0.11 behavior are unchanged. No server code, new endpoints, components, physical devices, releases or tags are involved.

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
