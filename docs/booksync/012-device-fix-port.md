# 12-02 device-fix comparison

Compared Orbify #308 (`fix/ts-memory-011`), #310, #311 and #312 with
0.12's owner branches and combined r10. Orbify was read only.

## Changed owner: #137

A failed transport or HTTP 5xx used to leave the session enabled, allowing
later books/phases to spend another network timeout. Both now stop the session
at its first failure. Only the BookOrbit adapter classifies HTTP replies:
transport failure becomes neutral `Unreachable`; 5xx becomes `ServerBusy`.
Missing progress (404) still means absence. Failed preflight without a started
request and cancellation (including Wi-Fi join) retain local deferral rather
than blaming an unreachable server. Mutation-start evidence remains attached to its operation.

The existing joined publication reports “Can't reach your server” or
“Server isn't ready (busy or starting up)” in Library and the Sync widget.
Retry submits the existing Sync intent, including with a retained sync login
and no web account. A transport or server failure requires explicit Retry; local deferrals retain
the existing periodic schedule;
there are zero unattended retries. Auth rejection remains durable across reboot
until credentials change, with no Retry action. Throttling retains its existing
one-minute backoff. No allocation, task, buffer, store or network client is added.

## Different 0.12 paths

0.12 has no 0.11 Full refresh runner, manifest-per-row journal, percent/wait
screen or retry-at clock. LiveSync streams inventory and metadata into alternate
ProjectionStore/Index generations and checks permission between rows. The old
manifest-save heartbeats, named storage waits, 30-second storage watchdog and
120-second Full refresh memory admission loop are therefore not transplanted
as a new feature. Admission fails immediately rather than waiting in a worker.

0.12 keeps its network-phase lease through worker join, tunnel shutdown and
Wi-Fi shutdown, in that order. There is no refresh-owned Wi-Fi hold released
under a live tunnel. Polling a pending worker is nonblocking. A further real-input regression exposed
C3's screen-level display gate dropping navigation keys while its framebuffer
was parked. ActivityManager now buffers released navigation keys for the exact
foreground owner, revokes the network phase immediately, and dispatches once after
worker/tunnel/display ownership drains. A replaced owner or pending navigation
retires that buffered input. This adds only a borrowed owner identity and byte
mask to existing manager state, with no heap buffer. Global Home/Power routing and
reader/sleep permission revocation retain their existing ownership contracts. Native sleep
keeps its bounded cooperative drain. C3 still parks its framebuffer during
network phases; a host capture cannot prove physical C3 display responsiveness.

#133 retains native sleep artwork; its proposed BookOrbit cover pool/placeholder
is disabled. #311's unflushed placeholder and pool replacement path are absent.
The actual native sleep/wake simulator regression is the verification here.
#119 already validates decoded credential text and rejects undecodable/binary
payloads without putting them in the editor or migrating them as legacy text.

ProjectionStore/Index append does not sync per row. Commit publishes the complete
generation; the real HAL anchors the first allocation and checkpoints growth in
32-KiB batches. The 208-row regression and HalFileWriteAnchor small-write test
cover both layers. No throughput claim is made from host storage.

## Verification

Use #137's complete command in `012-sync-progress-all.md`, the three unchanged
guards, and default/x4-pro/x4-classic builds with `tools/ci/measure.py` and their
exact logs under reports/. Also run unfiltered CTest. On each native profile run
library_progress.py, sync_widget.py, saved_changes.py, catalog_surface.py and
`sync_failures.py <profile> <output>`; existing captures must stay byte-identical.
Also run `network_input.py <profile> <output>` (registered in boot.py). It uses
the real ActivityManager, Catalog controller and admitted blocked worker; old C3
ignores Back for the complete five-second test deadline, whereas the fix cancels,
drains and applies Back/Next. S3 proves its unparked input path remains live.
The new failure scenarios invoke the production Catalog activity's mapped
Confirm action and verify exactly one Sync submission from Retry. Captures add
only the two new failure states; no exact approved mockup exists for their copy.

Maintainer hardware verification (not run): on X3, Pro and Classic use an
unreachable server, then a responding 503 server. The first failure must show the
distinct message and Retry, remain stopped across Wi-Fi changes, and send one new
attempt after Retry. Check Cancel/Home/Power during tunnel startup and HTTP
connect, then native sleep/wake with and without a cached current cover. Reject
credentials, reboot and verify no requests until credentials change. Verify
unchanged reading position and saved catalog after interruption. Inspect internal
heap, largest block and worker high-water mark (also PSRAM on S3). No EPUB cache
reset, device access, release, tag or merge is needed.

## Coordinator review: r12

Error rows keep the saved book count, plus the age of the last successful scoped
check when it is available. Missing timestamps or an untrusted clock explicitly
show unknown age; X3 does not manufacture a timestamp from a failed request.
The error is 18px regular, context 14px regular and Retry 16px bold. Retry is a
thin rounded button; its active outline comes from the kit's SurfaceAction focus
helper. Exactly one control owns focus. The longer busy wording wraps in the row
without colliding with Retry or the first shelf.

Sync-widget errors use the kit WidgetAction role (12px semibold, 18px line) for
Retry. The error fixtures expose their synchronized ClockStatus to the Home
header; older fixture states retain their approved unknown-clock evidence.

X3's capability-gated Settings-list editor is unchanged. Its page projection is
always text-only, so the spatial-editor paint branch is compiled out on X3 to
pay for these corrections. Check the final measured image against r11's
6,407,120-byte owner image, not only against the 131,072-byte floor.

On hardware, check Library with an unreachable server and a 503 response;
move focus between Retry and the saved shelves, then press Retry. Check the full
busy text, both known/unknown saved-age states, and the secondary action on Home.
The coordinator's broader control audit and owner-specific Series/Home editor
changes are recorded with the combined r12 artifacts. No device test is claimed.
