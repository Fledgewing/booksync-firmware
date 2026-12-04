# Kindle BASIC Library daemon — 2026-12-04

This is an experimental host-tested composition of the 0.12 C++ Library services,
not a device-tested Kindle release. PW11 and Oasis use `kindlehf` first; older
Paperwhites use `kindlepw2` second, subject to kernel/ABI acceptance. Tailscale is
required. No devices, real service accounts or attested routes were used.

## Contract and composition

The live authority is the sibling plugin worktree's `docs/kindle/library-ops.md`.
`host/kindle/library/Bridge.cpp` implements command 32 and the real encoder;
`runtime/Library.cpp` composes existing ProjectionStore, Queries, SourcePaths,
LifecycleJournal and verified acquisition. `library/Progress.cpp` composes
PositionStore, PositionSync, PositionPolicy and the single SyncOwner. These reuse
the X4 services and their durable store formats rather than introducing another
catalog or reading policy engine. Host parser/query workspaces are allocated once
on the heap because they exceed embedded stack budgets; they are not linked into
firmware. BookOrbit-specific routes, credential derivation and bootstrap adapter
names remain solely in `host/kindle/server/bookorbit/`.

The contract inventory has 178 rows: 65 BASIC, 90 LATER, 23 N/A-on-Kindle.
The daemon serves 46 BASIC rows in that original audit (17 reads, 17 commands,
eight actions, four catalog controls); native device/provider/JNI/facade code owns the other 19. Three of the
read rows also have native device implementations; daemon fallbacks are bounded
unavailable snapshots. `device.sleep` is native. Repeated names in different
layers are separate inventory rows, not additional wire command numbers. LATER
operations return `{["error"]="unsupported"}` and advertise false capabilities.

Supported operations cover account/bootstrap state, catalog refresh and queries,
details, counts/summary/sources, download preparation/start/status/resume/cancel,
reader lookup/binding/capture, position preview and explicit choices. Only EPUB
acquisition is offered. There is one transfer at a time. The current immutable
selection and job handle are retained per account; replacing the current job
expires its old handle. On restart, completed bytes are independently verified;
a partial requires explicit resume and may restart from zero. No persisted ETag
or cross-restart HTTP range proof is claimed. Catalog queries are bounded to
10,000 saved rows, 24 rows per page. The host query source uses stable saved order
for tied local text matches and supports validated UTF-8 strings. Unsupported
predicates fail instead of being silently ignored. Per-book copy registries retain
older revisions and resolve the actual open path, not simply the newest copy.

## IPC additions

The existing 72-byte protocol-v1 header, exact shared product handshake and fresh
account epoch remain. Production advertises capability mask 10: local status
(bit 1), Library command 32 (bit 3). Legacy ad-hoc commands 16–22 were removed;
bit 2 is not advertised. The receipt-only foundation remains independently tested.
Production refuses opaque Capture receipts so sign-in cannot enter that journal.
The Kindle extension adds two BASIC commands, network.status and network.pair,
bringing daemon coverage to 48 BASIC entries. Command 32 accepts at most 8192 bytes of JSON and returns at most 128 KiB.

Envelopes are the plugin's `read`, `state` or `command` shapes. A read reply is
u16 view count, followed by repeated u32 literal byte length and Lua literal.
Other replies contain one literal. Integers are little-endian. The encoder emits
only literals, never executable Lua. Parsing has bounded depth, node count and
text storage and rejects duplicate keys. See the exact generated requests and
bodies in `test/fixtures/kindle-library-ops/`; its README names the generator.
The generator re-reads the live contract and runs the actual plugin consumer.

## Durable reading progress

A binding independently hashes the managed file and verifies KOReader's sampled
MD5. Full source identity, native locator, captured revision and time are retained
in the existing LifecycleJournal before capture is acknowledged. Oversized or
full-queue captures are refused without truncation or eviction. Boundaries are
4096 payload bytes and 64 pending intents. Bindings and retained-copy records are
scoped per document/book and account rather than imposing a global 64-book cap.

SyncOwner serializes transport work, with no shared adapter HTTP activity while
a transfer is busy. Reconnect retries occur at startup and every 30 seconds.
Before a PUT, a fresh remote read and existing position policy arbitrate newer
remote progress. An uncertain PUT is retained for review and never blindly
resent. A confirmed PUT first commits a KPA1 checkpoint tied to the immutable
intent; restart can then update local policy and acknowledge without repeating
that write. Equal remote values alone do not prove an uncertain write committed.
Consent tokens bind account, source identity and position revision. A bounded
atomic Lua snapshot mirrors authoritative position state for the native plugin;
that cache cannot grant a choice after an account or source change.

## Authentication and private storage

The supported fallback is explicitly supplied KOReader sync-connector credentials.
A password is transient; the server adapter derives its sync credential. Only
that derived credential is saved, with origin and identity, in the device-bound
AES-GCM vault. No web-account password is stored and App Attest is never bypassed.
The adapter uses a stable opaque installation ID derived from the vault's key,
not a shared device name. Account routing hashes include adapter authority,
origin and identity without storing these values in filenames or logs.

Private state is under `/var/local/booksync`, on a model-verified private Unix
filesystem, with owned 0700 directories and 0600 files/sockets. The hardware
identity source is read independently at startup. The proposed `/proc/usid`
source, actual mount privacy and root application threat model still need model
acceptance. USB storage holds books and public bundle files only. Corrupt/unsafe
vault, file ownership, symlinks, hardlinks and process-lock conflicts fail closed.
Never delete owner.lock files. Uninstall keeps books, sidecars, journals, vault
and paired node identity. A root application can still inspect another process.

## Supervision and pairing

`runtime/Supervisor.cpp`, entered by `booksyncd --supervise`, owns its child daemon
and tailscaled. The launcher verifies bundle checksums. The supervisor's stdin is
the plugin lifetime pipe; EOF/termination stops and reaps only its children.
Linux parent-death signaling and bounded restart/backoff limit orphaned processes.
It observes an existing non-loopback default route and never toggles reader Wi-Fi.
Tailscaled uses userspace networking, private state/socket and SOCKS5 on
127.0.0.1:1055. Child stdout/stderr go to /dev/null; no login link is logged.

`network.pair` calls the protected local API, disables DNS/SSH management and
returns an allowlisted transient login URL only in IPC. Repeated pairing polls
reuse the challenge; `network.status` never exposes the URL. There are no keys
in arguments, configuration or environment. The pinned plugin commit
`daac6e0c8aea2b73b4e2fe1ae053165d7e50e4ad` includes the Settings → Private
connection QR action. Host loader tests cover presentation, polling and cleanup.
Native sleep hooks and real Wi-Fi/suspend lifetime behavior still require device
acceptance; host tests are not evidence of successful Kindle pairing.

The daemon's protected stdin configuration remains six path/proxy lines: private
state root, managed book root, hardware identity file, CA file, numeric SOCKS
address, SOCKS port. No server URL, username or password enters this file.
The paired bootstrap descriptor is generated by the server adapter and exact
shared product identity. An incompatible descriptor blocks startup; reinstall
may remove that derived descriptor, never the reading stores.

## Reproduction and hardware verification

Use `host/kindle/generate_fixtures.py`, `cross_build.py` and `build_bundle.py` for
reproducible local outputs; fixture README and bundle BUILD.json record inputs.
Cross builds use existing local images/toolchains only, DOCKER_CONTEXT=colima,
--pull=never and --network=none. The product remains the exact shared manifest
identity `0.12.1-0.test.1`; Kindle has no separate version clock.

On each intended Kindle, follow the numbered bundle INSTALL.md: check uname -r
first, reject below 3.2, run the exact bundled tailscaled --version, verify the
private mount/identity source, then test QR pairing, sign-in, EPUB download/open,
progress across lost Wi-Fi/restart, and suspend/exit child cleanup. Measure native
RAM and ensure private files are invisible over USB. A newer kernel is a candidate,
not proof of the bundled Go runtime's complete syscall/ABI support. No EPUB cache
reset is required. Device support remains unclaimed until those checks pass.
