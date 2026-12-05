# BookSync 0.12 emulator gate

Run the emulator gate on every candidate before handing a build to a human.
A failed or incomplete scenario blocks handoff; it is not a reason to retry the
firmware until it passes. Recorder/navigation corrections may replay a scenario,
with the earlier evidence retained and the correction recorded.

```sh
pio run -e x4-pro -j 6
tools/emu012 all .pio/build/x4-pro/firmware.bin
pio run -e default -j 6
tools/emu012 all .pio/build/default/firmware.bin --device x3
python3 tools/test/test_emu012.py
```

The command returns zero only when every required scenario passes. `--only`
selects one diagnostic scenario and always returns nonzero: it cannot bypass the
complete gate. `tour` and `signed-probe` are diagnostic commands, not acceptance.
Use `--timeout SECONDS` to bound a scenario's host wait. Progress still has a
60-second guest-time deadline; increasing a host timeout never relaxes it.

The adapter lives in this repository. It imports
`~/booksync-review/wt/emu-loop/tools/emu-loop` without modifying that checkout,
and uses `~/booksync-review/wt/device-loop/tools/device-loop` only as a log parser.
It never calls the parser's physical-device entry point. No serial library,
esptool, physical device, or `/dev/cu.*` access is used. The emulator revision
and the two local watchdog/Wi-Fi patches must match the external runner's reviewed
pin. Patch descriptions are under `~/booksync-review/toolchains/*.txt`.

Prerequisites are the already built eink-qemu CLI and QEMU binaries, Python 3.11+
with Pillow, Tesseract, mtools, and the matching PlatformIO bin/ELF/partitions.bin.
The ELF resolves the refresh counter address for each candidate; addresses are
not reused across builds. The existing Orbify `tools/e2e` server must be running for synthetic account
scenarios. The adapter starts an isolated `bofault` proxy on a dynamically
assigned port for each synthetic scenario and stops only that proxy afterward.
It checks server health first. Failed-sign-in requests receive a scoped 401
rule at this owned proxy. Numeric response counts prove the fixture ran. The
adapter does not reset, reseed, reconfigure or stop another worker's server/proxy.

## State and privacy

Each invocation creates a unique private directory under
`~/booksync-review/emu-runs/emu012-*`. Each scenario gets an independent flash/SD
pair. On macOS, copies use APFS copy-on-write clones, never hard links. There is
no `--state` override that can accidentally point this adapter at the original.
The signed-in source is `~/booksync-review/emu/snapshots/x4pro/signed-in`.
Before/after full-image hashes are compared in memory; the result records only
whether both originals stayed unchanged. The canonical live state is never used.

Signed-in upgrade and refresh runs cannot capture screenshots. Only fresh or
explicitly synthetic states can capture. Console ingress drops unknown text and
retains fixed source messages or bounded numeric fields. It never persists raw
console prose, server addresses, account names, login URLs or passwords. The
upstream runner's private diagnostics retain only numeric/fixed-vocabulary
projections. OCR reads only synthetic screenshots. The adapter preserves
unmodified source screenshots alongside its OCR results.

Artifacts go under `~/booksync-review/captures/emu012/<timestamp-pid>/<device>/`:
`summary.json`, per-scenario `result.json`, sanitized `firmware.log`, numeric
heap walks, action timelines, and permitted screenshots. Existing `reports/`
files are not read as mutable test state or overwritten. `reports/device-look/`
is the visual reference for the current Home, Library, Settings and Device
settings spacing; fixture content and clocks need not match pixel for pixel.
An agent must inspect the screenshots for overlap, clipping, raw paths and
placeholder content. OCR checks are necessary but do not replace visual review.

## Scenarios and assertions

* **Screens:** provision a synthetic e2e account, dismiss onboarding, verify
  Home, Settings and Device settings transitions, then try Library, Book detail
  and the real refresh progress screen. Missing screens and persistent loading
  placeholders fail. Navigation lives in `tools/emu012-data/{x4pro,x3}.json`;
  text expectations live in `expectations.json`. X3's portrait menu Down maps
  to physical Right and its Settings shortcut maps to physical Down.
* **Upgrade:** boot build 1025 from a signed-in copy, then replace only the app
  and OTA selection, boot 0.12 and require retained login/Wi-Fi import plus
  positive retained-network evidence. Imported bytes alone are not a pass.
* **Full refresh:** a different signed-in copy receives the known synthetic open
  emulator AP credential **before** 0.12 import. The original 0.11 snapshot has
  a last-connected open AP but no saved credential for it, as documented by the
  runner. This provisioning is recorded separately and is not proof of Wi-Fi
  upgrade retention. The user's account is used only for the read-only catalog
  refresh; no failed sign-ins or test faults target that account. Import does not
  replay legacy queues (see F29). Require Wi-Fi and WireGuard evidence, terminal
  Complete with 100%, advancement within 60 guest seconds, internal heap minimum
  >=32,768 B and largest block >=16,384 B. Panics, heap corruption, restarts and
  unexpected errors fail, including an intentional warm restart in this strict
  no-restart scenario. Only the modeled missing IMU uses the runner's existing
  narrow exception.
* **Settings stress:** independent synthetic cards attempt seven no-Wi-Fi,
  seven connected and six failed-sign-in Settings/Device settings open/close
  cycles. Each screen is verified and each cycle has a heap walk. The failed
  account uses a deliberately wrong synthetic password against Orbify's local
  e2e proxy; Tailscale remains off. Connected and rejected-auth preconditions
  must have positive evidence. Twenty delivered input sequences alone do not
  pass. Incomplete navigation or unproven preconditions fail.

The refresh adapter reads seven bounded atomic scalar fields from the exact
`RefreshProgress` symbol in the tested ELF through QEMU's monitor. It checks
phase/percent/running ranges and the seqlock parity, and retains numeric samples.
This is an emulator observation, not a firmware hook. Zero errors and 100%
without the Complete phase cannot pass. The upstream parser aggregates firmware
`[MEM]` watermarks and independent INTERNAL heap walks, excluding PSRAM.

## Upgrade path and device coverage

The inspected snapshot partition table and this branch's X4 Pro table are byte
identical. `partitions.csv` has two 0x640000-byte OTA slots, NVS at 0x9000 and
OTA selection at 0xe000. The runner refuses a table change instead of composing
a fresh state and calling it an upgrade. Its app replacement models USB app-only
sideload, including erasing OTA selection; it does **not** exercise the in-app
OTA downloader or claim OTA transport validation.

`docs/booksync/F29.md` describes the real 0.11-to-0.12 retention path: offline
activation after SD mount, before workers; credentials and Wi-Fi get owned
proofs, while all six Tailnet key blobs stay in NVS. Reading history and other
legacy queues are not imported. No partition migration is documented or needed
for this supplied image pair.

Only an X4 Pro signed-in baseline was supplied. X3 builds/tours/stress can run,
but its upgrade and user-server refresh deliberately fail as unavailable until
a matching X3 baseline exists. A Pro flash/NVS identity is not transplanted into
an X3. X4 Classic builds ESP32-S3 (image chip ID 9), while eink-qemu's `x4`
machine expects ESP32-C3 (ID 5): the emulator's image validator rejects it.
An X4 Pro run does not count as X4 Classic coverage. A compatible board model
is required before Classic can enter this gate.

Emulation does not replace a maintainer's hardware qualification. After these
gates pass, a human should test the actual app-only upgrade on the matching
reader, verify retained Wi-Fi/private pairing without re-entry, inspect these
screens and refresh to completion while observing internal heap and stack
watermarks. No EPUB cache reset is needed for these test-only changes. Agents
must continue to avoid physical devices and serial ports.

## Runner generalizations needed

1. Pluggable, idempotent log vocabularies: 0.12 has spaced activity names, new
   import/settlement messages and no release INFO activity-open markers.
2. Profile-specific onboarding, key maps, menus and screen expectations. Read
   screenshots after verified transitions, rather than fixed sleeps. Preserve
   the real Book detail target rather than substituting 0.11's action menu.
3. Injectable stress scripts and cycle/precondition assertions; the existing
   stress path is hardcoded to 0.11's Auth screen and five intentional resets.
4. A versioned progress observation interface. 0.12 exposes no ordinary percent
   logs; this adapter uses the matching ELF's numeric seqlock observation.
5. Generic boot success evidence from verified screens, without weakening
   panic/reset/error/heap gates or accepting a delivered step as success.
6. Explicit partition/OTA mode receipts and a baseline registry per device.
   Missing baselines or incompatible machine/image pairs must remain failures.

See [the recorded findings](emu-testing-findings.md) for this candidate. No
firmware fix or test-only firmware hook was introduced in this round.
