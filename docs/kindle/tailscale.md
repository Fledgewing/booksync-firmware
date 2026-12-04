# Kindle on-device Tailscale feasibility — BookSync 0.13

Assessment date: 2026-12-04. No Kindle devices were connected or tested.

Owner decision, 2026-12-04: **on-device Tailscale is required**. Priority is
Paperwhite 11th generation (PW5/PW11), Oasis 2, then Oasis 1; older Paperwhites
are secondary. A LAN gateway does not satisfy this requirement. A device whose
kernel cannot support a maintained Tailscale runtime remains blocked; do not
silently replace on-device networking with a gateway or an abandoned binary.
This is a design and feasibility note, not an implemented transport or support claim.

## Inspected official binary

Only the official stable ARM archive and its published checksum were downloaded:

- [tailscale_1.106.4_arm.tgz](https://pkgs.tailscale.com/stable/tailscale_1.106.4_arm.tgz)
- [Published SHA-256](https://pkgs.tailscale.com/stable/tailscale_1.106.4_arm.tgz.sha256)
- Verified archive SHA-256: `6ecc5b5f00c904fb2d43c4cde328093e7fce112f3b4a844012d455dc4671550a`.
- Archive: 37,514,550 bytes (35.78 MiB). Extracted binaries: 70,653,097 bytes
  (67.38 MiB), excluding the supplied service files.

Inspection used `readelf -h -A -l -d` and `go version -m` from an already-local
`golang:1.27` image, under `DOCKER_CONTEXT=colima`, with `--pull=never` and
`--network=none`. No image or additional tool was downloaded.

| Fact | `tailscale` CLI | `tailscaled` daemon |
| --- | --- | --- |
| Version in Go module metadata | 1.106.4 | 1.106.4 |
| File size, unmodified | 32,176,704 bytes / 30.69 MiB | 38,476,393 bytes / 36.69 MiB |
| ELF | ELF32, little-endian, ARM, EXEC, EABI5 | Same |
| ELF flags | `0x05000002`; no hard-float ABI declaration | Same |
| ARM / float target from Go metadata | `GOARCH=arm`, `GOARM=5`: ARMv5 baseline, software floating point | Same |
| Linkage | Static; no PT_INTERP, no dynamic section; `CGO_ENABLED=0` | Same |
| Compiler embedded in binary | `go1.27.4` | `go1.27.4` |
| Other metadata | `GOOS=linux`, `osusergo,netgo`, debug info present, not stripped | Same |

`readelf -A` emits no ARM attribute table: it does not independently establish an
ARM ISA or VFP calling convention. `GOARM=5` supplies the software-float target
evidence; this is not a hard-float libc executable. Static linking avoids a
Kindle libc/loader dependency, but preserves the Go runtime's kernel/syscall
requirements. All requested models are expected to have 32-bit ARM userspace;
ARM64 was not relevant to this target set and was not downloaded.

### Kernel floor and limits of this assessment

**From prior knowledge, not browsed or freshly verified:** the
[Go 1.24 release notes, Linux ports](https://go.dev/doc/go1.24#linux) raise Linux/ARM
support to Linux 3.2; Go 1.23 was the last release line supporting Linux 3.1 on
ARM. Thus Linux 2.6.x/3.0.x is outside that modern supported baseline.
The [Go Linux support table](https://go.dev/wiki/Linux) is a reference for the
future release audit, not a source fetched in this assessment.

The inspected compiler is **Go 1.27.4**. Its exact published minimum Linux
version is **unknown in this assessment**: recollection of Go 1.24 does not
establish whether a later release raised the floor again. Use Linux 3.2 only as
a provisional inherited lower bound, not a verified Go 1.27.4 support promise.
No Go release notes were downloaded or browsed under the download restriction.
Before shipment, verify the exact Go 1.27 support policy and any additional
Tailscale kernel requirements, then test the accepted firmware's actual kernel.
Adding TUN or changing the C++ toolchain cannot fix an unsupported Go kernel ABI.

## Local execution and RSS result

The local inventory contained 114 distinct Docker images. None exposed
`qemu-arm` or `qemu-arm-static` at the standard `/usr/bin` or `/usr/local/bin`
paths; one image could not be inspected through `/bin/sh`. The simulator,
Ubuntu and Go images were also checked through command lookup. This is not an
exhaustive search of every custom directory in every image.

Direct execution of `tailscaled --version` in the existing ARM64 Go image failed
with **`Exec format error`**. No usable ARM32 binfmt execution was available there.
Consequently:

| Check | Result |
| --- | --- |
| `tailscaled --version` under qemu-arm | Not run: usable qemu-arm unavailable |
| Userspace-networking startup with fresh private state | Not run |
| Signed-out idle RSS | **Unknown; no measurement** |
| Signed-in idle / transfer RSS | **Unknown; no login attempted** |

All containers used disabled networking. No login command was run, no auth URL
or key was printed, and no real Tailscale state was created. The version above
comes from offline metadata, not successful execution. Even a future successful
QEMU user-mode run on a modern host would not validate an old Kindle kernel.
When a local emulator becomes available, run the daemon with the flags below
and a disposable 0700 state directory, do not call login, sample `/proc` RSS
at 10/30/60 seconds, then terminate and delete that disposable directory.
Report emulator-inclusive RSS separately from later native device measurements.

## Required integration design

### Private state and process boundary

Use a model-verified, writable, non-USB-exported directory, provisionally
`/var/local/booksync/tailscale`, owned by the service account, mode **0700**,
with `umask 077`. Persist node identity/state there, with files mode 0600.
Place the Unix control socket in the same protected hierarchy and verify its
permissions after creation. Validate the path, ownership, mount and available
space on each firmware; refuse symlinks or a fallback into USB-visible storage.
Do not put node keys, control sockets, pairing material or state backups under
`/mnt/us`, KOReader settings, support exports or ordinary BookSync caches.

Versioned executables may live in the BookSync installation on user storage;
they contain no device credentials. Their integrity must be verified before
execution, including after USB access. Private partition space is independently
budgeted below; do not assume a 67 MiB binary pair fits there.

Start the supervised daemon with `--tun=userspace-networking`, explicit
`--statedir=/var/local/booksync/tailscale`,
`--state=/var/local/booksync/tailscale/tailscaled.state`, a private `--socket`,
plus `--socks5-server=127.0.0.1:1055` and
`--outbound-http-proxy-listen=127.0.0.1:1056`. These loopback literals are the
intended bindings, not device or tailnet addresses. No `/dev/net/tun`, TUN module,
route installation, subnet advertisement or exit-node service is needed.
Validate flags against the pinned binary's help before implementation; startup
has not been exercised here. Disable upstream log upload and capture raw daemon
output only through a redacting supervisor; never inherit its output into shared
logs. Keep Tailscale SSH and other unnecessary listeners disabled.

Only the BookSync daemon's dedicated HTTP client is configured to use these
proxies. Prefer SOCKS5 with remote hostname resolution (SOCKS5 domain-name
address type; `socks5h` semantics), or HTTP CONNECT carrying the origin hostname.
Do not resolve the origin through local DNS first. Preserve origin TLS chain and
hostname verification. Configure neither process-wide proxy environment variables
nor Amazon/KOReader browser traffic. Proxy refusal, DNS failure, expired pairing,
or daemon death must fail closed: retain queued work and never retry directly.
Loopback is not per-process authentication: other local processes may reach an
unauthenticated proxy. Restrict local access by UID/firewall where supported and
record the rooted-device trust boundary; protect the control socket separately.

### Wi-Fi, suspend and lifetime

Use KOReader's network and suspend hooks, not a second Wi-Fi controller. Start
only within the active BookSync/KOReader session after an actual usable Wi-Fi
connection; supervise one daemon with a PID lock and bounded restart backoff.
Wait for both local proxy readiness and authenticated backend state before sync.
On Wi-Fi loss, cancel requests, preserve the journal and stop tailscaled rather
than polling. On ReadyToSuspend, stop new work, checkpoint, cancel transfers,
terminate tailscaled gracefully within the suspend deadline, and reap it. Use
forced termination only after that deadline; preserve the last durable state.

On resume, wait for Wi-Fi readiness, restart from private state and recheck
pairing/expiry before retrying queued work. Do not delete identity on ordinary
sleep. Stop on KOReader exit or orphaned session; no boot-time always-on daemon
in 0.13. Preserve manual Wi-Fi ownership and release only BookSync's own lease.

### Login in KOReader

An explicit Pair action obtains the login challenge through the protected local
control API and passes it in memory to a KOReader QR-code view. The user scans
it on another device. Never send pairing URLs or auth keys to stdout/stderr,
telemetry, logs, crash reports, command-line arguments, history or persistent UI
settings. Do not launch a browser on the Kindle. Validate the challenge origin,
expire the view on timeout/cancel/suspend, clear its memory and refresh the e-ink
screen when dismissed so the QR does not remain visible. Display only redacted
status to ordinary logs. This assessment never initiated that flow.

Pair with least-privilege access to the BookSync service only. Unpair revokes the
node when online and removes private state only after explicit user action;
offline removal must explain that server-side revocation is still pending.

## Device expectations and proposed budgets

Hardware capacity figures below come from the already-local Orbify Kindle
design, section 2 (model table, lines 83–92 at assessment time). Kernel families
are **unverified recollection**, not device observations or newly checked
community documentation. Firmware-specific kernel and configuration remain
unknown for every target. Firmware version numbers are not Linux versions.

| Device | Nominal RAM | Recalled kernel family, unverified | Expectation for the inspected binary |
| --- | --- | --- | --- |
| Paperwhite 11th gen / PW5 (2021) | 512 MiB | 4.1.x, often recalled as 4.1.15 | Plausible first candidate: above the provisional 3.2 floor; exact Go 1.27 floor and real firmware still unverified |
| Oasis 2 (2017) | 512 MiB | 4.1.x on i.MX7, exact version unknown | Plausible priority candidate for the same reason; no support claim yet |
| Oasis 1 (2016) | 512 MiB | 3.0.35 family | Likely blocked by the modern Go kernel floor if recollection matches firmware; adequate RAM cannot repair this |
| Paperwhite 4 (2018) | 512 MiB | 4.1.x family | Plausible secondary candidate, with the same kernel verification gate |
| Paperwhite 3 (2015) | 512 MiB | 3.0.35 family | Likely blocked if that kernel is confirmed |
| Paperwhite 2 (2013) | 256 MiB | 3.0.35 family | Likely blocked; additional memory pressure even if kernel compatibility is solved |
| Paperwhite 1 (2012) | 256 MiB | 2.6.x family | Likely blocked; oldest kernel and low-RAM risk |

These are conditional expectations. Unknown firmware/kernel means unknown support;
no target has passed. If Oasis 1's old kernel is confirmed, required support is a
release blocker needing a maintained runtime/OS compatibility solution and a new
assessment. Pinning an obsolete Tailscale/Go version is not an accepted fix.

| Budget, additional to KOReader and BookSync C++ daemon | PW11 / Oasis 2 / Oasis 1 / PW4 / PW3 | PW2 / PW1 |
| --- | --- | --- |
| Unmodified binary pair, measured disk | 67.38 MiB | 67.38 MiB |
| Installation and rollback reserve, proposed | 160 MiB for two extracted pairs plus margin | Same; verify actual free user storage |
| Compressed download staging, if retained | Add 36 MiB; streaming extraction may avoid this | Same |
| Private state quota, proposed | 8 MiB, verify private mount free space | Same; reject install if unavailable |
| tailscaled native signed-in idle RSS ceiling, proposed | 48 MiB | 32 MiB |
| tailscaled native active RSS ceiling, proposed | 96 MiB | 48 MiB |
| Native measurements | Unknown | Unknown |

RAM limits are acceptance proposals, not measured consumption or evidence of fit.
Budget transient CLI RSS too, or use the local control API to avoid a second Go
process during pairing/status. Measure total system available RAM with Amazon
services and KOReader open; passing a daemon RSS limit alone is insufficient.
Use one transfer at a time and cap application buffers. Observe peaks during
pairing, DERP relay, reconnect and large downloads; no claim of steady-state fit
comes from binary size. Private storage quota must cover durable state plus
bounded diagnostics; stop safely on low space, never truncate keys to enforce it.

## Updates and hardware acceptance

Pair the exact official Tailscale artifact, checksum and compiler metadata with
each BookSync release. No independent auto-update on the Kindle. Verify signed
BookSync release metadata and the pinned archive digest before staging; keep the
previous executable pair for atomic rollback. Check state-format compatibility
before rollback and never export a key-bearing rollback snapshot to USB storage.
Reassess kernel support and native RAM on every Tailscale/Go change. A security
fix can require a new BookSync release outside the ordinary cadence.

For each actual model and firmware: record a sanitized kernel version, CPU/ABI,
private mount capacity/permissions, native `--version`, signed-out idle RSS and
signed-in idle/active/peak RSS. Test QR pairing without log leakage, origin DNS
through the proxy, TLS verification, DERP-only transfer, Wi-Fi loss/reconnect,
suspend/resume mid-download, expiry/revocation, full private storage, and daemon
crash. Expect retained queues, no direct connection when the proxy fails, no TUN
requirement, no residual process during sleep, and uninterrupted offline reading.
Verify proxy bindings and private state remain inaccessible over USB. No EPUB
cache reset is required; use disposable Tailscale state for signed-out tests and
never clear an existing paired identity without explicit unpair authorization.

Community Kindle Tailscale packages were not inspected. I do not have sufficiently
reliable prior knowledge of their exact patches, versions or kernel workarounds
to describe them as evidence. No community package was downloaded or browsed.
