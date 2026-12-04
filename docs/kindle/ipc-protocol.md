# Kindle foundation IPC v1 (host experiment)

The receipt-only foundation below remains available. The optional basic daemon
adds separately negotiated reader commands; see [daemon.md](daemon.md#ipc-additions).

This specifies the implemented host codec and socket server. It is sufficient to
implement a private Lua transport **under Library**; no UI module may open this
socket or know a server route. It advertises local receipt/status capabilities
only. It does not implement Library's catalog, settings, account, or reader capture
schemas, execute remote work, install a daemon, or claim Kindle support. Do not
ship opaque experimental captures as a reading integration. Extend/version the
command schemas and capabilities when implementing K5/K6.

## Connection and trust

The composing process mounts its managed storage root through `HalStorage::mount`,
constructs `Endpoint` with caller-owned stable `PublishPaths`, the **exact shared
product identity** (including test/preview/RC suffix), and a nonzero account epoch,
then calls `recover()`. A failed recovery must block service startup. There is no
independent Kindle version clock: production composition must supply the identity
from the existing `booksync::version::product()`/shared manifest build stamp.
The test identity is synthetic, not a release.

`SocketServer::start` accepts an already-created, canonical absolute private
runtime directory. Every ancestor is opened without following symlinks. The final
directory must be owned by the effective UID and have no group/other permission
bits. Ancestors must be root/effective-UID owned and cannot be group/other
writable unless sticky. The installer must separately establish that this directory is on private,
non-USB-exported storage with real Unix permissions. Location/filesystem approval
is deferred; this library does not establish USB invisibility or store secrets.

The server holds a nonblocking exclusive `flock` on `owner.lock` (0600, regular,
owned, single link, no symlink) for its lifetime. Never delete this lock file.
Every process using the same storage must use the **same canonical runtime lock**.
This supplements, and never replaces, the existing `SyncOwner` process-local guard
and serialized storage-reader/writer contract. The host test runs both guards.

Only `library.sock` is bound, AF_UNIX/SOCK_STREAM, mode 0600, backlog 4. There is no
network listener or arbitrary filename parameter in a command. After acquiring
the lock, startup removes only an owned stale socket without group/other bits;
regular files, symlinks, or foreign objects cause refusal. Shutdown closes the
socket without unlinking the persistent name. The next locked start revalidates it.
Do not replace runtime ancestors while the process runs. UID checks do not isolate
other root applications on a jailbroken reader.

Accepted peers must match the effective UID: `getpeereid` on macOS/BSD,
`SO_PEERCRED` on Linux. Platforms without either fail closed. The macOS path was
executed; Linux compilation/credential behavior still needs Linux/QEMU validation.
Descriptors are close-on-exec; framed I/O is nonblocking and suppresses SIGPIPE.

Each connection carries **Hello, Hello response, one command, one response**, then
closes. No pipelining or batches in v1. Reconnect/handshake for the next command.
The single worker uses `serveOnce(absoluteMonotonicDeadline)` to bound the entire
connection, including a silent/partial peer. Caller schedules subsequent accepts;
there is no autonomous background thread. Future supervisor/backoff/orphan logic
is outside this foundation.

## Frame encoding

All integers are unsigned, **little endian**, no C/C++ struct padding. Exactly
72 header bytes followed by exactly `body_length` bytes. Stream reads/writes may
split anywhere. Do not assume a single socket operation equals a frame.

| Byte offset | Bytes | Field |
|---:|---:|---|
| 0 | 4 | ASCII `BSIP` |
| 4 | 2 | Protocol version, exactly 1 |
| 6 | 2 | Command: 1 Hello, 2 Status, 3 Capture; everything else rejected |
| 8 | 4 | Body length, 0–4096; validate before allocating/reading body |
| 12 | 4 | Flags: request 0, response 1; no other bits |
| 16 | 8 | Nonzero request ID, echoed unchanged |
| 24 | 8 | Account epoch; Hello request 0, subsequent requests equal negotiated epoch |
| 32 | 8 | View ticket; Hello request 0, otherwise echoed unchanged |
| 40 | 8 | Absolute `CLOCK_MONOTONIC` deadline in milliseconds, echoed |
| 48 | 16 | Idempotency token; see command rules |
| 64 | 4 | Result; requests must carry 0 |
| 68 | 4 | Reserved, must be zero |

Lua must preserve u64 values as exact bytes or integer/cdata values, never round
through IEEE double. Request IDs correlate responses, **not** execution order or
deduplication. They may be reordered across connections. Independently ordered
captures receive journal sequence IDs in serialized arrival order. A client must
serialize any operations whose application meaning depends on order.

Deadline must be future and at most 30,000 ms ahead when the header/command is
checked. Use the same machine's `CLOCK_MONOTONIC`, not wall time or a UI-relative
stopwatch. Partial body reads and response writes use the earlier of the frame
and connection deadlines. Suspend behavior requires native acceptance; Linux's
monotonic clock normally excludes suspend. Reconnect with a new deadline on wake.

Bad magic/version/flags/result/reserved/length/command/request ID, a truncated
frame, EOF, or a framing deadline failure closes the connection without a reply
and without dispatching a command. A missing response is an **unknown outcome**,
never permission to discard intent. A well-framed product/capability mismatch
receives `VersionMismatch` and closes. A request already expired before dispatch
cannot mutate storage. A mutation started before expiry can finish durably after
expiry: the socket closes without an ACK. Retry it as described below.

## Commands and payloads

**Hello (1).** Request epoch/view/token are zero. Body is `u16 product_byte_count`,
1–64 product bytes with no NUL, then `u64 required_capability_mask`, exact length
`2 + product_byte_count + 8`. Product bytes must exactly equal daemon product.
Unknown required capabilities fail closed. Success uses the same payload layout
with daemon product and its full supported capability mask; header epoch gives
the current account epoch. Supported bits are bit 0 durable local receipts and
bit 1 local receipt status (mask 3). No catalog, networking, authentication,
credentials, hardware, or updates are implied by either bit.

**Status (2).** Empty request body, zero token, current epoch. Success body is four
u32s: total retained receipt count, receipt entry limit, journal bytes, byte limit.
Count includes retained old account epochs; this is capacity evidence, not a
per-account read model. All other result bodies are empty.

**Capture (3).** Current epoch, nonzero 16-byte token, 1–1024 opaque bytes. The token
is generated using the existing entropy callback and persisted with the caller's
intent **before first send**. These bytes are experimental local intent only:
there is no path interpretation, remote dispatch, arbitrary write, or credential
slot. Future Library integration must define and validate neutral capture records
(native locators/revisions, operation type and original-data retention) before
advertising a reading capability. Do not send secrets in this command.

Success body is the durable journal sequence ID, one u64. Result `Ok` means a
complete, validated local generation with file fsync and parent-directory fsync;
it does **not** mean remote delivery. Journal format/layout is reused unchanged
(`LifecycleJournal` v2), not a new frozen Kindle persistent format. The composition
must use dedicated managed receipt paths; it must never alias existing reader files.

Replay scope is `(account epoch, token)`. The exact same bytes return the same
sequence ID after a lost ACK, connection timeout, reordered request IDs, or daemon
restart. Reusing the token with different bytes returns `Conflict` without mutation.
Deadline/request ID/view are not part of the immutable intent, so retries can renew
them. Tokens must never be regenerated just because a response was lost. The view
is only a response correlation ticket; Library must discard late view results and
retain durable intent independently. The server has no UI redraw mechanism.

The bounded journal retains receipts and tokens without eviction. At capacity,
new captures get `Capacity`; existing tokens still replay. No retirement or lossy
migration protocol is provided. A corrupt current tail blocks recovery/mutation
and retains the original files; it must not roll back to forget an acknowledged
token. A missing current after a rename cut can recover a fully validated backup.
An uncertain final directory barrier yields `StorageError`; replay revalidates and
retries the directory barrier before ACK. Storage failure is never remote failure.
An account epoch change rejects stale requests and retains prior scoped receipts.
Epoch issuance must be durable and must never reuse a retired scope in composition;
there is no account-switch command in this version.

| Result number | Name | Meaning |
|---:|---|---|
| 0 | Ok | Command-specific successful result above |
| 1 | Invalid | Invalid command payload/token/shape |
| 2 | VersionMismatch | Product or required capabilities do not match |
| 3 | Unavailable | Reserved for a later explicitly unavailable capability |
| 4 | Expired | Expired at dispatch; framing expiry instead closes |
| 5 | StaleAccount | Epoch differs; refresh through Library, retain original intent |
| 6 | Conflict | Existing token has different immutable bytes |
| 7 | StorageError | Durability/recovery could not be confirmed; retain/retry |
| 8 | Capacity | New intent cannot fit; never evict old unacknowledged work |

## Lua integration constraints and remaining gates

The future private transport runs nonblocking in KOReader's loop under Library.
Paint reads ready immutable Library snapshots, never waits for this socket or
launches subprocesses. No v1 command supplies widget/covers/catalog projections.
When those are added, preserve ≤24 displayed rows, ≤16 KiB/widget, ≤16 requests and
128 KiB/request batch, one Home batch, and four-cover completion windows. This
one-command protocol is below request-count budgets; that does not prove projection
parity or latency. Re-handshake after every daemon restart/version change.

Host verification is self-contained: `cmake -S test/host/kindle -B <build>`,
`cmake --build <build>`, `ctest --test-dir <build> --output-on-failure`.
The new tests use only synthetic data and real local Unix sockets. Linux/QEMU,
old-kernel ABI/TLS, real filesystem power cuts, supervisor lifecycle, native Library
schemas, device suspend and signed packaging remain later work. No device command
is required or authorized by this document.
