# Foundation host validation — 2026-12-04

## K3 daemon continuation

Working-tree base: `e70f4ab8c`; same branch. Design and remaining integration gates
are documented in [daemon.md](daemon.md). All network data below was synthetic;
no device or real server was accessed. Nothing was downloaded.

- **22/22 host CTest groups passed**: the original 18 groups plus vault, HTTP
  faults, neutral second-backend IPC and actual daemon end-to-end groups.
- Vault checks include round-trip, AAD mismatch, wrong hardware identity,
  directory/file/seed permissions, four corruption positions (marker, nonce,
  ciphertext, tag), interrupted-stage recovery and symlink-stage refusal.
- **14 HTTP/TLS/SOCKS scenarios**: successful fixed/chunked bodies, same-origin
  redirect, cross-origin refusal, redirect-loop bound, truncated body, valid resume,
  invalid range, pre-cancel, mid-transfer cancel, TLS failure, untrusted CA,
  hostname mismatch and proxy refusal. All origin DNS is delegated to the fixture
  SOCKS proxy; no real hostname is resolved.
- A second backend with a different credential kind/shape passes real Unix-socket
  sign-in/status, query/pagination/search, detail, download/status, stale-key and
  slow-transfer cancel tests. Busy queries are refused without losing selection.
- The actual `booksyncd` passes synthetic SOCKS/TLS sign-in, browse/search, detail,
  selected-file revalidation, sampled-digest-verified download, encrypted-storage
  inspection and restart/stale-socket/vault restoration. This is not native UI or
  ARM execution evidence.

Both targets use local GCC 14.4.0 toolchains in an existing `ubuntu:24.04` image,
`DOCKER_CONTEXT=colima`, `--pull=never`, disabled networking and static linking.
Local emulator/compiler signal failures were retried with a bounded policy;
ordinary compiler errors were corrected (POSIX timer declaration, 32-bit seek
check, old-libc aligned allocation and librt linkage). Neither binary was run on
ARM. The exact shared-manifest test identity was `0.12.1-0.test.1`.

| Daemon target | Stripped bytes | ELF |
|---|---:|---|
| kindlehf | 693,624 | ARM EABI5, hard float, static, no interpreter |
| kindlepw2 | 687,620 | ARM EABI5, soft float, static, no interpreter |

Final shared-header change was followed by successful **three firmware builds +
three measure.py gates**. Images, free slot reserve and linked static RAM match
the existing foundation baseline exactly; reserve policy remains 131072 bytes.

| Profile | Image bytes | Free app-slot bytes | Static RAM bytes | Reserve/RAM delta |
|---|---:|---:|---:|---|
| default | 6,346,336 | 207,264 | 100,092 | 0 / 0 |
| x4-classic | 6,212,944 | 340,656 | 159,920 | 0 / 0 |
| x4-pro | 6,356,048 | 197,552 | 163,616 | 0 / 0 |

Pre-existing untracked reports were preserved. New raw local evidence remains
outside the repository under `~/booksync-review/build/`, `k3-firmware/`, and
redacted build/test logs in `~/booksync-review/`. Binaries and logs are not staged.
No budget, reserve baseline, generated asset or submodule gitlink was changed.

Progress push, durable resume/job recovery, KOReader Lua/native-open integration,
suspend/network/orphan supervision, model-specific private mount/hardware identity
approval and native RAM/ABI/Tailscale acceptance remain next work. No Kindle
release support is claimed by host tests or a successful cross link.

## Earlier receipt-only foundation validation

Base: `8f09e6dbccdabfcf1bf4a8fbbe567542da372dce` (`origin/dev/0.12-device`).
Branch: `kindle/0.13-foundation`. All data was synthetic. No device was accessed.
No toolchain or package was downloaded; installed PlatformIO dependencies were
copied locally, and pinned SDK/MicroLink objects came from local checkouts.

## New host target

AppleClang 21 on macOS, C++20, warnings as errors and exceptions disabled for the
runtime library. Standalone CMake has no FetchContent/package download step.

- 18/18 CTest groups passed (17 C++ groups plus the source guard).
- 20 publication syscall failure positions × four errno classes = 80 injected
  ENOSPC, EROFS, ENODEV and EIO scenarios, plus sustained byte quota exhaustion.
- 40 hard process-crash publication checkpoints and 82 index-generation checkpoints.
- Five lifecycle phase restart/ACK checks, both ownership guards, detached/replaced
  storage and stale handles after remount, traversal/symlink/special-file rejection.
- Every truncated frame boundary, oversize/invalid headers, required capability and
  product mismatch, real Unix sockets, lost ACK, reordered request IDs, token conflict,
  account epoch isolation, daemon restart/stale socket, silent-peer deadline, timeout
  after durable commit, and uncertain final-directory-barrier reconciliation.
- Source guard: all six platform/IPC source/header files exclude backend names,
  server dependencies and ESP/Arduino/FreeRTOS headers; firmware publication
  preprocessing equals the audited base without BOOKSYNC_POSIX/SIMULATOR.

The K1 syntax probe compiled 100/110 service/storage translation units with the
POSIX headers and no SDK stubs. The ten failed probes are explicit portability
work in [portability-audit.md](portability-audit.md), not hidden test skips.

Reproduce only this target:

```sh
cmake -S test/host/kindle -B /tmp/kindle-foundation
cmake --build /tmp/kindle-foundation
ctest --test-dir /tmp/kindle-foundation --output-on-failure
python3 test/host/kindle/audit.py /tmp/kindle-audit.json
```

## Firmware regression gates

The BookSync firmware profiles are `default`, `x4-classic`, and `x4-pro`, as defined
by `tools/ci/measure.py` and `budgets.json`. Each built successfully using installed
compilers; each passed `measure.py` including partition, stack, map, retained-pipeline,
retired-writer and reserve checks. Minimum unchanged application reserve: 131,072 bytes.

| Profile | Foundation image bytes | Free app-slot bytes | Static RAM bytes | Reserve delta vs original source | RAM delta |
|---|---:|---:|---:|---:|---:|
| default (X3/C3 X4) | 6,346,336 | 207,264 | 100,092 | 0 | 0 |
| x4-classic | 6,212,944 | 340,656 | 159,920 | 0 | 0 |
| x4-pro | 6,356,048 | 197,552 | 163,616 | 0 | 0 |

For a direct baseline comparison, the only shared firmware-source change
(`FilePublish.cpp`'s POSIX-only branch) was temporarily replaced with its exact
base content in the same worktree, preserving commit/branch build identity. All
three profiles were rebuilt and measured, then the POSIX branch was restored.
Both versions have identical image lengths, reserves and static-RAM totals.
This is a measured zero delta, inside the requested 1 KiB tolerance, not a
comparison against older unrelated 0.12 size reports. Host runtime sources live
outside `src/` and do not enter the firmware source filters.

Use `pio run --disable-auto-clean -e <profile>`, then
`python3 tools/ci/measure.py <profile>` while retaining that profile's build
artifacts and `reports/<profile>.log`. Auto-clean removed earlier environment
artifacts during initial environment switches, so those two builds were repeated
with auto-clean disabled. No unrelated test suites, simulator flows, or devices
were run. Raw local build/measure logs, ELF evidence and comparison JSON remain
under the worktree's uncommitted `reports/` directory; generated outputs were not
staged. No reserve baseline or budget was edited.

## What these checks do not establish

No Linux/QEMU/ARM binary, Kindle ABI/kernel compatibility, real storage power-cut
behavior, USB private-mount policy, RSS/latency/power budget, network/TLS transport,
vault, native account coverage, supervisor, Lua Library schemas, UI, signed updater,
or physical Kindle support is claimed. Linux peer credentials need their native
run; macOS getpeereid and portable poll/urandom paths executed here. The four owner
product decisions stay open, as does the study's prerequisite data/update promise
before freezing a Kindle-specific persistent compatibility contract.
