# Kindle K3 basic daemon — 2026-12-04

This is a host-tested daemon and offline ARM cross-build, not a Kindle release or
an installed KOReader integration. PW11 and Oasis use `kindlehf` first; older
Paperwhites use `kindlepw2` second. On-device Tailscale remains mandatory. No
physical devices, releases, tags or merges were used for this work.

## Authentication finding

There is **no supported per-device scoped API-key creation operation in either
inspected adapter**. This is a finding about the local supported contracts, not
proof that every server version lacks another API. No server endpoint was probed.

- Firmware `src/booksync/server/bookorbit/Auth.h:14` keeps account, sync and
  acquisition credentials separate and prohibits probing/forging attested routes.
  `Auth.cpp:31` accepts an existing derived sync key or derives the KOReader key.
- Orbify Android companion, under
  `android/companion/app/src/main/java/net/fledgewing/orbitcompanion/server/bookorbit/`:
  `BookOrbitAccount.kt:51` uses native account login, `:86–97` deliberately
  allowlists authorized operations, and `:99–146` reuses an existing KOReader
  connector or creates one only when absent. That is not a separately named,
  independently revocable key for each reader. `:153–163` creates an independent
  OPDS identity, not the sync credential covering this catalog/download contract.
- This daemon therefore uses the owner's approved fallback: explicitly supplied
  **KOReader sync** credentials, transformed inside the adapter into the existing
  derived sync key. It never stores the sync password or takes a web-account
  password as a replacement. No App Attest implementation or bypass is present.

The POSIX adapter lives in `host/kindle/server/bookorbit/`. Library, IPC, vault
and HTTP know only neutral interfaces/values. The second-backend socket test
uses a different credential kind/secret shape to detect accidental wire coupling.

## Vault and device trust

`Vault` derives a 256-bit AES-GCM key with HKDF-SHA256 from a random 256-bit
installation seed and the device hardware identity. Each save uses a fresh
96-bit nonce and a 128-bit tag. AAD binds the format version and connector slot.
The encrypted payload contains credential kind, derived flag, origin, identity
and adapter-prepared secret; password input and transient secret buffers are
explicitly erased. Maximum plaintext is 4096 bytes. No passphrase is used.

The supervisor must configure a **model-verified hardware identity file**, read
independently of the vault at each start. A reader's display name or a copied
identifier in its vault directory is not acceptable device binding. This slice
provides that read boundary but does not guess kernel file availability on an
untested Kindle. The host test supplies a synthetic protected identity file.

Provision a private, non-USB-exported directory with real Unix permissions:
0700 directory, 0600 seed/vault/stages/lock/socket, owned by the daemon UID. Every
vault ancestor is opened without following symlinks. Unsafe modes, ownership,
hard links, symlinks and invalid ciphertext fail closed. The daemon never selects
USB storage as a fallback for private state. The installer must establish mount
privacy; UID/mode checks alone cannot prove USB invisibility. A private mount
must be verified on each model before installation is supported.

A save fsyncs its encrypted same-directory stage, renames it and fsyncs the
directory. An interrupted stage is never authoritative; startup removes only a
validated owned private stage. A corrupt seed/vault is retained and rejected,
not silently regenerated into a working login. A failed final directory barrier
is an unknown publication outcome; recheck status or explicitly sign in again.

**Root limitation:** a rooted-device application can read process memory, copy
hardware identity/seed material, alter the program or spoof the identity source.
Device binding and private files do not defend against that attacker. Copying a
vault to another honestly identified device fails authentication. No hardware
secure element or root-resistant key protection is claimed.

## Transport and downloaded books

Only HTTPS is accepted. wolfSSL 5.7.2 is compiled from the already-local vendor
source, with CA/hostname verification, SNI, TLS 1.2/1.3 and timing protections.
A CA file must be supplied; absent/untrusted roots or hostname mismatch cannot
fall back to an insecure connection. There are no trust-on-first-use prompts.

The explicit SOCKS5 endpoint uses a numeric proxy address and DOMAIN requests:
the proxy resolves the origin. The daemon always requires this proxy and never
tries a direct origin connection after refusal/failure. No process-wide proxy
environment or Amazon/KOReader browser traffic is configured. See the required
userspace Tailscale design in the `kindle/0.13-tailscale` branch's
`docs/kindle/tailscale.md`; this daemon does not install, pair or supervise it.

GET redirects are limited to three and stay within the original HTTPS origin;
credentials never cross origins. POST/PUT redirects are refused. Header bytes,
line lengths, framing, chunk sizes and request bodies are bounded. Ambiguous
lengths/encodings and incomplete bodies fail. Connect/TLS/headers have a bounded
request window; a progressing body renews a bounded idle window. Cancellation
is checked during socket/TLS waits (100 ms poll slices).

Downloads stream in 8 KiB chunks into a same-directory `.partial` file, up to
512 MiB. A complete revalidated manifest selection, size when known, reader
sampled digest, framing, file fsync, rename and directory fsync precede completion.
Server download hints never become destination paths. Library chooses an opaque
random operation filename with `.epub`; existing files are not intentionally
replaced. The managed destination must have one writer under the daemon's
private runtime lock. Use a separate managed directory per installation.

The generic transport supports strict ETag/If-Range resume: exact offset/range,
validator, terminal length and complete entity are checked; a 200 response restarts
at zero. The basic daemon currently starts a fresh random download operation;
it does not persist resume validators or resume jobs across restart. Interrupted
partials remain for recovery/explicit cleanup and are never exposed as complete
books. Cancel can race with a transfer already completing; poll its final status.

Downloaded EPUBs can be opened through KOReader's existing file browser in the
configured managed directory. A Lua Library client, native open handoff and
automatic file-browser refresh are subsequent integration work, not implemented UI.

## Start/configuration contract

The daemon accepts no arguments containing configuration or secrets. Its stdin
contains six newline-separated bounded fields, supplied from a protected file or
pipe by the supervisor:

1. Canonical private runtime/vault directory.
2. Existing managed book-storage root (may be USB-visible; never stores secrets).
3. Absolute, protected hardware identity source file, maximum 256 bytes.
4. Protected CA trust file.
5. Numeric local SOCKS5 endpoint address.
6. SOCKS5 port.

No server origin, username or password is in that configuration. Those enter
only through the same-UID private socket sign-in command. Do not place credentials
in shell commands, environment variables, logs or support exports. The supervisor
must verify executable/config/CA integrity and hold the same canonical private
runtime choice across restarts; never delete `owner.lock`. Configure hardware
identity and mount approval outside the USB-visible installation.

Startup acquires the private socket process lock, mounts the POSIX storage port,
recovers its existing journal and opens the vault. Failure blocks startup. Missing
or invalid login leaves sign-in explicitly unavailable until the user supplies
credentials; it never deletes the original vault. SIGTERM/SIGINT request shutdown,
join the transfer worker and close descriptors. An idle accept can take up to
30 seconds to notice termination; a supervisor can wake the private socket to
shorten this. Full Wi-Fi/suspend/orphan supervision remains required integration.

## IPC additions

The foundation's 72-byte framing and Hello exchange remain. Basic composition
advertises mask **6**: local status (bit 1), basic reader schema (bit 2). It does
not advertise local Capture receipts, and refuses Capture so passwords cannot
accidentally be journaled as opaque captures. The foundation-only executable/tests
retain mask 3 and their existing receipt behavior. Each new command requires a
zero token and the negotiated epoch; startup chooses a fresh random epoch.

Integers below are little-endian. `text` is u16 byte length plus bytes, no NUL.
A `key` is u32 query generation plus u32 row ordinal, scoped to the latest query
and current daemon epoch. Refresh keys after sign-in, re-query or restart.

| Command | Request | Successful response |
|---|---|---|
| 16 SignIn | text HTTPS origin, text sync username, text sync password | Empty; sensitive request buffers erased |
| 17 SignInStatus | Empty | u8 sync ready, u8 catalog ready |
| 18 Query | u32 offset (0–10000), u16 limit (1–24), text title substring (≤512 bytes) | u16 count, u8 has more; repeated key + text title |
| 19 Detail | key | text title, text author, text series, u8 file count; repeated u8 choice, text format, u64 bytes, u8 size known |
| 20 Download | key, u8 file choice | u64 random operation ID |
| 21 DownloadStatus | u64 operation ID | u64 ID, u64 received, u64 total, u8 DownloadState, u8 DownloadError, u8 total known |
| 22 CancelDownload | u64 operation ID | Empty, acceptance only; poll final state |

Status enums are the existing `booksync/interface/Downloads.h` values. Basic
progress reports received bytes and state; total size remains unknown in this
initial projection. Results reuse Invalid/Unavailable/Expired/StaleAccount. All
responses remain below 4 KiB. Query is a bounded, case-sensitive title substring
scan; detailed metadata is the cached manifest title/author/series/file choices,
not a claim of full Android book-detail parity. At most 10000 rows are examined.

Queries/sign-in execute on the daemon's serialized socket worker, not UI paint.
Downloads use one checked, joined POSIX worker with a 256 KiB stack so status/cancel remain responsive. A Lua
client must use nonblocking IPC and cached Library snapshots. Lost replies are
unknown outcomes: do not blindly retry sign-in/download as if nothing happened.
Basic job status is process-local, not a durable transfer queue; retain complete
files and partials after daemon restart. Never infer remote progress delivery
from the foundation's separate local receipt journal.

**Reading-progress push is not advertised or implemented.** The owner's basic
scope made progress sync conditional on cost. The existing progress adapter
requires durable intent, native locator evidence and reconciliation of uncertain
PUTs (`src/booksync/server/bookorbit/LifecycleProgress.h:15–65`). A direct PUT
would lose those guarantees. That work is deferred with the KOReader native
reader observation bridge; unsupported progress must stay local.

## Reproduce without downloads

Use the shared identity inputs already used by firmware. No independent Kindle
version clock is introduced; the measured artifacts used the local shared
manifest's test identity `0.12.1-0.test.1`, not a release-version change.

```sh
BOOKSYNC_VERSION_FILE="$HOME/GitHub/Orbify/shared/version.json" \
  cmake -S "$HOME/booksync-review/wt/kindle-013/host/kindle" \
  -B "$HOME/booksync-review/build/kindle-host" -DCMAKE_BUILD_TYPE=Debug
cmake --build "$HOME/booksync-review/build/kindle-host" -j4
ctest --test-dir "$HOME/booksync-review/build/kindle-host" --output-on-failure
python3 "$HOME/booksync-review/wt/kindle-013/host/kindle/cross_build.py" kindlehf \
  --toolchains "$HOME/booksync-review/toolchains" \
  --out "$HOME/booksync-review/build/kindlehf-k3" --product 0.12.1-0.test.1
python3 "$HOME/booksync-review/wt/kindle-013/host/kindle/cross_build.py" kindlepw2 \
  --toolchains "$HOME/booksync-review/toolchains" \
  --out "$HOME/booksync-review/build/kindlepw2-k3" --product 0.12.1-0.test.1
```

The default cross image is the already-local `ubuntu:24.04`; `--pull=never`,
`--network=none` and `DOCKER_CONTEXT=colima` are fixed. No `orb`, package installer
or fetching dependency is used. Compiler processes under local x86 emulation
occasionally segfaulted; the script retries only signal/internal-error exit codes,
at most three times, retaining logs. Ordinary compiler errors stop immediately.
A cross build is not execution on an ARM kernel. Stripped ELF headers must have
no interpreter; the direct-DNS path's static glibc NSS linker warning is retained
in the local link log. The daemon always uses numeric SOCKS endpoints, which do
not invoke origin DNS or an NSS hostname lookup.

## Hardware verification still required

On PW11, then the intended Oasis model, use the matching `kindlehf` artifact and
verify actual kernel/ABI compatibility, the protected hardware identity source,
private mount and CA bundle. Confirm the socket/seed/vault cannot be exported over
USB. Run the required maintained on-device Tailscale userspace daemon, then sign
in with an explicit sync connector, browse/search a small catalog, inspect a book,
download it and open the resulting EPUB in KOReader. Expect only generic status
logs, no secrets/addresses, and complete files only after verification/publication.

Test proxy refusal, denied/revoked credentials, wrong CA/hostname, Wi-Fi loss,
truncation, cancel during transfer, full storage, crash before rename, restart,
and suspend/exit cancellation. Expect no direct fallback, no published truncated
book, unchanged completed books and retained partials. Move only a vault copy to
a differently identified test reader and expect authentication rejection. Confirm
native idle/active/peak RSS with KOReader running before claiming device fit.
Repeat on older Paperwhite/`kindlepw2` only after its kernel passes the separate
maintained-Tailscale gate. No EPUB cache reset is needed; EPUB parsing/layout and
cache formats are unchanged.
