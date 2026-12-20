# BookSync 0.12 emulator gate

Run the emulator gate on every candidate before handing a build to a human.
The qualified r6 binaries, exact hashes and complete per-profile results are in
[emu-testing-r6.md](emu-testing-r6.md); the measured speed port is in
[emu-refresh-speed.md](emu-refresh-speed.md).
A failed or incomplete required scenario blocks handoff. Retain the evidence,
find the cause, add its regression, rebuild and repeat the gate. A diagnostic
replay used to distinguish a transient failure also retains the earlier result.
Never qualify a candidate by discarding a failed run.

The real-account gate runs each model on its own signed-in snapshot,
`emu/snapshots/<device>/signed-in`. A model never runs on another model's copy:
from 12-09 the X3 ran on the Pro's NVS, shared its tailnet node key, and every
refresh ended in `tcp-connect-failed`. Without an X3 snapshot the signed X3
scenarios fail with `matching-signed-in-baseline-unavailable`. A copy is not
connectivity proof: upgrade and refresh must still pass the retained-network,
heap and terminal-settlement checks.
The owned 10,020-book synthetic X3 baseline remains an explicitly labeled
auxiliary test, not proof of real-account connectivity.

Each monitored scenario starts a fresh guest; its timing gate counts guest boot
through the first successful main-loop settlement, including pre-selection
recovery. Selection-to-terminal timing is retained separately.

Refresh timing targets are 900 guest seconds on real Pro and 1,800 on
X3; Pro also has an absolute 1,800-second ceiling. Both retain the same heap,
progress, terminal-settlement and restart checks. Measurement definitions,
per-phase ledgers and the native ProjectionStore port plan are in
[emu-refresh-speed.md](emu-refresh-speed.md). A failed real-account run blocks the
real-account handoff; synthetic results are reported separately and do not
claim that the user's real X3 account has been paired.

```sh
pio run -e x4-pro -j 6
tools/emu012 all .pio/build/x4-pro/firmware.bin
pio run -e default -j 6
tools/emu012 all .pio/build/default/firmware.bin --device x3
python3 tools/test/test_emu012.py
python3 tools/test/test_emu012_host.py
```

The command runs upgrade, full refresh, the tour, then synthetic stress. Signed
scenarios wait for the shared identity lease. A separately guarded synthetic
loaded tour can proceed while that identity is occupied. The command returns
zero only when every required scenario passes. `--only`
selects one diagnostic scenario and always returns nonzero: it cannot bypass the
complete gate. `tour` and `signed-probe` are diagnostic commands, not acceptance.
Use `--timeout SECONDS` to bound a scenario's host wait. Progress still has a
60-second guest-time deadline; increasing a host timeout never relaxes it.
The default host ceiling is four hours per scenario: the 10,020-book refresh
performs three catalog passes and a local-copy walk under sampled emulation.
Heap floors, guest progress deadlines and terminal-success checks are unchanged.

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
The adapter and timing tools delete only their newly created run directory on
success, failure, exceptions and Ctrl-C. Pass `--keep-state` to retain it for
debugging or for a later command that needs that copy as an input. Existing
fixtures, synthetic/signed inputs and snapshots are never cleanup targets.
Diagnostics remain under `captures/emu012/<stamp>/`; flash, SD images and frozen
timing-tool binaries stay in the disposable directory and are not archived.
The signed-in source is `~/booksync-review/emu/snapshots/<device>/signed-in`.
Before/after full-image hashes are compared in memory; the result records only
whether both originals stayed unchanged. The canonical live state is never used. Signed-in copied-state jobs also take
an advisory lock under `emu-runs/`: separate state directories still retain the
same Tailscale identity and must not change each other's endpoint concurrently.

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
The verified Home screenshot is `screens/tour-home.png`. The upstream initial
`screens/home.png` may show the upgrade notice before navigation dismisses it;
do not label that initial capture as Home in a review or handoff.

## Scenarios and assertions

* **Screens:** use a fresh local-only card with a generated EPUB for Home,
  Settings, Device settings, Library and Book detail. This avoids making layout
  depend on importing the entire shared e2e catalog. A second fresh synthetic
  signed-in card supplies the actual refresh-progress screen; both runs must
  pass the same heap/error gates. Navigation verifies the Library dashboard and
  On card destination before opening Book detail, rather than accepting a Home
  page whose title happens to say Library. Missing screens and persistent loading
  placeholders fail. Navigation lives in `tools/emu012-data/{x4pro,x3}.json`;
  text expectations live in `expectations.json`. X3's portrait menu Down maps
  to physical Right and its Settings shortcut maps to physical Down.
* **Upgrade:** boot build 1166 (the last 0.11.4 build, Orbify test/011-all)
  from a signed-in copy, then replace only the app and OTA selection, boot 0.12
  and require retained login/Wi-Fi import, a Wi-Fi join on every model, positive
  retained-network evidence and a complete post-upgrade refresh. Provision the
  known emulator AP on the copy before booting 1166, plus one synthetic saved
  network exactly as 1166's own Wi-Fi store wrote it for the emulator's default
  MAC (`test/fixtures/upgrade-011/generate.py`): a validated CPV1 octet password
  (Orbify 0091). 1166 loads its Wi-Fi store only on demand, so the old boot does
  not rewrite it; the run fails as `011-saved-networks-not-seeded` unless it is
  still on the card afterwards. The retained unreadable profile (0092) is
  covered by the host tests only: 0.12 truthfully logs it as unreadable, which
  this gate fails as a credential read error. Imported bytes alone are not a
  pass. #147's scenario started from 1142 state with only the open AP, so no
  saved password ever reached the import.
* **Upgrade then sync (`upgrade-sync`):** synthetic loopback account only,
  never the user's server. Seed a signed-in 0.11 build 1166 card, replace its
  saved Wi-Fi with an AP the emulator never offers, boot 1166, upgrade to 0.12
  and let the retained sign-in start a sync. The sync must end with the
  specific visible issue (`[BSS] Sync failed: saved Wi-Fi could not be joined`,
  shown as "Couldn't connect to Wi-Fi"); a silent settlement fails as
  `sync-failure-not-visible`. A real X4 Pro after the 0.11 -> 0.12 upgrade
  settled three syncs with result=2, no request and no message. This does not
  exercise a real tailnet relay: the relay-queue handshake drop is covered by
  `test/host/tailnet/derp_handshake_queue_test.py`.
* **Full refresh:** a different signed-in copy receives the known synthetic open
  emulator AP credential **before** 0.12 import. The original 0.11 snapshot has
  a last-connected open AP but no saved credential for it, as documented by the
  runner. This test-only provisioning occurs before the old upgrade boot and is
  recorded separately; no real AP credential is changed. The user's account is used only for the read-only catalog
  refresh; no failed sign-ins or test faults target that account. Import does not
  replay legacy queues (see F29). Require Wi-Fi and WireGuard evidence, terminal
  Complete with 100%, advancement within 60 guest seconds, internal heap minimum
  >=32,768 B and largest block >=16,384 B. Panics, heap corruption, restarts and
  unexpected errors fail. The adapter separately counts resets after the
  scenario-start boundary; a restart during the monitored job fails. Setup/boot
  resets remain visible in the runner diagnostics. Only the modeled missing IMU uses the runner's existing
  narrow exception.
* **Full refresh twice (`full-refresh-repeat`):** clone the state the passing
  full-refresh scenario published, boot it again and wait for any boot-time job
  to settle. Then request a Full refresh from Settings > Sync, as a reader does,
  and monitor it to the same terminal, stall, reset and heap gates as the first
  pass. Signed states cannot capture screens, so the route is blind; Home's
  Settings menu logs `Home settings open` and its Sync row `Home settings sync
  row` when each takes the input, and a step that did not land is retried from
  Home (at most three times; `full-refresh-request-not-observed`). A row that
  took the input but started no job fails as `full-refresh-request-not-admitted`.
  A new worker admission after the input proves the request; a `Delta
  committed` line after it fails the case (`repeat-was-not-full-refresh`). The
  time limit counts from the requested job's start. 0.11 build 1142 passed every
  single-refresh check and then paused for memory on a real X4 Pro's second Full
  refresh, when the previous catalog's indexes and the new ones were both
  resident. `--only full-refresh-repeat` runs both passes. The case runs on the
  real signed copy (each model its own) and on the
  synthetic X3 baseline (`--x3-baseline e2e`), where the repeat's loopback
  server listens on the port the first pass saved and no tailnet is required.
* **Library after the boot sync (`library-after-sync`):** clone the state the
  passing full-refresh scenario published (a reader with the full saved
  catalog), boot it, wait for the boot sync and any directory preparation to
  settle, return Home and open the Library hub (X3: the Up button). The route
  is retried from Home at most three times; proof of entry is a new
  `[BSLIST] Scene` line (`library-not-entered`).
  * X4 Pro: the hub's Discover and Recently added shelves read the saved
    catalog. Proof is `[BSC] Library shelves discover=N/S recent=N/S`
    (`library-shelves-not-settled` after ten guest minutes), then a heap walk.
    Both shelves must be Ready (`S`=1) and non-empty
    (`library-shelves-not-ready`). A `Cannot allocate` line for the shelf or
    scan workspace fails the case (`library-shelf-allocation-failed`).
  * X3 (no PSRAM): the hub has no shelves, only its Catalog, Authors, Series
    and On card rows. Proof is `[BSC] Library hub rows=4 shelves=0`
    (`library-hub-not-shown`), then a heap walk. On the synthetic baseline the
    case also saves `library-hub*.png` and requires OCR to find all four row
    names (`library-hub-rows-missing`). Any `Cannot allocate` line fails it
    (`library-allocation-failed`).

  The shared floors apply to both. Base 8108d6bbb failed this on the X3 with
  10,020 books: the hub took one ~19 KiB block for a full window, result page
  and request beside its scan workspace, could not get it, and the heap fell
  to 9,812 free / 11,252 largest. After a boot sync the X3 keeps only about
  12 KiB above its floor (the SDK's network control stays allocated for the
  rest of the boot), so the X3 hub dropped its shelves. `--only
  library-after-sync` runs the first full refresh too. Like the repeat it runs
  on the signed copies and on the synthetic X3 baseline's saved port.
* **Library with no completed sync (`library-no-sync`, X3 only):** the same
  cloned catalog, but its saved Wi-Fi is replaced with one that cannot be
  joined, so the boot sync ends with its visible Wi-Fi failure. That one
  `[ERR]` line is expected; any other one fails. Then the same X3 hub checks as
  `library-after-sync`.
* **PSRAM floor (X4 Pro):** every X4 Pro drive also records `psramMin`, the
  lowest sum of SPIRAM `infoMinFree` across complete heap walks, and fails below
  1536 KiB (`psram-floor`), the floor Orbify's emu-loop uses: 1 MiB catalog floor
  plus about 512 KiB that the real radio and DERP buffers take and the emulator
  does not. A drive with no PSRAM walk also fails. The X3 has no PSRAM floor;
  its PSRAM figures are reported only.
* **Settings stress:** independent synthetic cards attempt seven no-Wi-Fi,
  seven connected and six failed-sign-in Settings/Device settings open/close
  cycles. Each screen is verified and each cycle has a heap walk. The failed
  account uses a deliberately wrong synthetic password against Orbify's local
  e2e proxy; Tailscale remains off. Connected and rejected-auth preconditions
  must have positive evidence. The owned proxy must record actual guest
  requests and completed 200 responses for connected stress, and guest requests
  plus 401 responses and terminal SignInRequired for rejected stress. Only that
  precisely proved expected catalog rejection is qualified; other errors fail. Twenty delivered input sequences alone do not
  pass. Incomplete navigation or unproven preconditions fail.

The refresh adapter reads seven bounded atomic scalar fields from the exact
`RefreshProgress` symbol in the tested ELF through QEMU's monitor. It checks
phase/percent/running ranges and reads the sequence again afterward. Both
sequence values must match and be even; torn samples are discarded. The verified
numeric samples are retained per scenario.
This is an emulator observation, not a firmware hook. Completion requires the
job-anchored main-loop `result=0 catalog=1` marker, emitted after Complete/100%
and resource/display adoption (`LibrarySync.cpp:237–251`). A worker-only Complete
cannot pass. The progress view can clear between samples, or a subsequent
15-minute scheduled job can start after a long emulated refresh; the monitor
retains actual samples and consumes the target job's first settlement result.
An earlier success, an unanchored marker, or a later success following target
failure cannot qualify the refresh. The upstream parser aggregates firmware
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

`--device x3 --x3-baseline e2e` creates an independent 1166 synthetic baseline
with 10,020 books and tests its app-only upgrade; this does not claim real X3
pairing or user-server coverage. X4 Classic builds ESP32-S3 (image chip ID 9),
while eink-qemu's `x4`
machine expects ESP32-C3 (ID 5): the emulator's image validator rejects it.
An X4 Pro run does not count as X4 Classic coverage. A compatible board model
is required before Classic can enter this gate.

Emulation does not replace a maintainer's hardware qualification. After these
gates pass, a human should test the actual app-only upgrade on the matching
reader, verify retained Wi-Fi/private pairing without re-entry, inspect these
screens and refresh to completion while observing internal heap and stack
watermarks. No EPUB cache reset is needed for these changes. Agents
must continue to avoid physical devices and serial ports.

## Runner generalizations needed

- Require every signed-state caller to use the shared runner identity lease.
  The .12 adapter now does so and also waits for existing 0.11 isolation controllers. It observes interruption receipts independently and rejects an affected
  run. It never resumes a process deliberately paused by another identity gate.

- Initial Pro USB wake must observe the modeled RTC sleep flag instead of
  waiting on a guest clock that can already be suspended. The local adapter
  issues one initial wake through the existing QMP watchdog, with a 30-guest-second initial window and the same
  1,500 guest-ms hold; later sleeps remain test failures or explicit actions.


1. Pluggable, idempotent log vocabularies: 0.12 has spaced activity names, new
   import/settlement messages and no release INFO activity-open markers.
2. Profile-specific onboarding, key maps, menus and screen expectations. Read
   screenshots after verified transitions, rather than fixed sleeps. Preserve
   the real Book detail target rather than substituting 0.11's action menu.
3. Injectable stress scripts and cycle/precondition assertions; the existing
   stress path is hardcoded to 0.11's Auth screen and five intentional resets.
4. A versioned progress observation interface. 0.12 exposes no ordinary percent
   logs; this adapter uses the matching ELF's numeric seqlock observation plus a
   job-anchored durable main-loop settlement marker. Transient UI state is not
   a reliable terminal-event interface.
5. Generic boot success evidence from verified screens, without weakening
   panic/reset/error/heap gates or accepting a delivered step as success.
6. Explicit partition/OTA mode receipts and a baseline registry per device.
   Missing baselines or incompatible machine/image pairs must remain failures.

7. Locks by retained network identity in addition to per-copy state locks;
   copied Tailscale nodes must not move each other's endpoints concurrently.
   Expose a public blocking wait option and a reentrant batch lease for related
   signed-state cases, released before purely synthetic work. The current Pro
   command has to queue again between its passing upgrade and independent
   refresh. The local shim preserves state-copy locks and restores the runner's
   module binding before guest execution; it is not a replacement for that API.
8. Positive guest traffic and expected-failure receipts from isolated proxies,
   and explicit cross-profile state-format compatibility checks.
9. Fingerprints of the actual executed dependency bundle, plus explicit child
   exit/interruption and state-integrity receipts for each case and whole gate.

See [the fix-round evidence](emu-testing-r6.md) for firmware causes, regressions
and the current candidate verdict. [The first-round findings](emu-testing-findings.md)
remain historical evidence.

The `all` command respects active `/tmp/booksync-r11-isolation-v2-*.json`
receipts after verifying their controller is live. Signed-state scenarios wait
before cloning/booting. A lease-bound independent observer records any later
interruption in `identity-isolation.jsonl` and scenario `identityInterruptions`;
that attempt is retained as `shared-identity-interference`. Its capture folder
and private copied state are archived as `inconclusive-<scenario>-<attempt>`;
the same invocation waits for release and retries only that scenario from a
fresh copy. Earlier independent valid scenarios stay accepted. All archived
attempts remain in `summary.json` under `inconclusiveAttempts`; they are never
presented as firmware passes. Any failure without a verified interruption stops
the gate and is never automatically retried. Zero still requires all selected
scenarios to have uninterrupted passing results, and `--only` remains diagnostic.
The observer never signals another process. Stale receipts do not
block, and observer shutdown is acknowledged. No guest clock, firmware retry or
heap threshold changes are involved. The adapter now uses the shared runner key lease. This observer remains only
for compatibility with older controllers and callers that bypass that API.

### Shape-matched synthetic acceptance

A completed isolated PR315 shape seed can be reused without uploading the basic
fixture again. Keep its server/proxy owner alive and pass its state directory:

```sh
tools/emu012 all .pio/build/default/firmware.bin --device x3 --x3-baseline e2e \
  --fixture-state ~/booksync-review/emu-runs/emu012-r6-speed-shape
```

The adapter requires a ready marker, numeric book count at least 10,020 and
valid local port numbers under `emu-runs/`. Each scenario still gets a fresh
flash/card copy and guest-request/401 proof. Provisioning invokes the external
runner's unchanged `seed-e2e` with zero uploads and the owned fixture's ports.
No server code or API changes are involved. Without this option the existing
basic synthetic provisioning remains available.

Completed refreshes must also meet the admission-to-main-loop guest-time gate:
900 seconds on Pro, 1,800 on X3. Missing or nonfinite timestamps fail. Timing
does not replace the unchanged 60-second progress, heap, restart or success
checks. Diagnostic baselines may finish beyond the timing budget but fail it.

Screen verification also samples cumulative internal heap after each confirmed
transition and retains a numeric `heapTimeline` (fixed step names, guest times,
minimum bytes and largest block only). Refresh monitoring stops an unfinished
job after 1,800 guest seconds even if it continues making progress; successful
Pro jobs still have the stricter 900-second qualification target.

The adapter also compares the WireGuard private key of live copied states in
memory before using the signed snapshot. A matching external process with a live QEMU descendant makes it
wait without signalling that process. Idle wrappers do not hold the identity. A match appearing during a signed scenario
invalidates that attempt and queues a fresh copy. Receipts contain only process
IDs and match booleans; keys, state contents and process arguments are not saved.

The adapter now acquires the upstream `identity_lock` around both boots of each
signed-in upgrade and around full refresh. A busy key lease waits and retries;
invalid NVS or a state already in use fails closed. The earlier global emu012
lock remains a fallback only when the shared runner lacks this API. This lets
properly provisioned distinct identities coexist without bypassing same-key
exclusion. The live-process guard still catches legacy runners which do not
participate. No other process is signalled or modified.

Runner source is read once, compiled from those bytes and hashed once at import.
A later edit in the shared checkout cannot make a result claim it executed those
later bytes. A regression changes the apparent file after import and verifies
that the drive receipt retains the executed source hash.

On C3, the existing network admission policy borrows the sole framebuffer. The
progress deadline observes the worker's seqlock counter while the last displayed
frame remains visible; rendering resumes after completion/cancel and transport
teardown. The current X3 budget and the 52,272-byte framebuffer cost are recorded
in [the r6 findings](emu-testing-r6.md). A passing gate must not be described as
proof of live C3 progress repaint.

### Supplemental loaded-catalog tour

`all` now runs upgrade/full-refresh before the tour/settings cases to expose
heap and timing failures earlier; exit 0 still requires all six scenarios.
For the foreground metadata-read regression, use a completed owned synthetic
Pro state containing the 10,020-book catalog:

```sh
tools/emu012 loaded-tour <x4-pro/firmware.bin> --synthetic-state <completed-state-root> --fixture-state <owned-shape-state>
```

The adapter copies that state under `emu-runs`, requires its `test-only` marker,
rejects every WireGuard identity and any non-emulator account origin, and starts
the e2e proxy on the original synthetic port to retain the saved scope. That
port must be free. It never reseeds the copied catalog or edits the supplied
state. The matching e2e fixture must still be healthy. Navigation opens Settings
and returns through the normal UI before browsing. A loading label cannot pass
as a populated list, and Book detail must actually be reached. This supplemental
command does not replace `all` or qualify a real signed-in baseline. It permits
only synthetic screenshots. Numeric counts and screenshots are retained in its
capture directory; private runtime exceptions remain suppressed.

The generic copy helper omits capture markers for signed-state safety. The loaded
tour restores `test-only` only after checking the source marker, absence of node
keys and the emulator-only origin, and only into a fresh target under `emu-runs`.
A missing marker therefore fails closed rather than permitting a screenshot.
The informational match absence event retains only `[MATCH] deferred reason=1`;
error-prefixed or extended messages cannot be converted into that marker.


### Shared-key waiting

The .12 adapter preserves the runner's identity/NVS derivation and key namespace.
During lease entry only, it temporarily substitutes the runner module's `fcntl`
binding so a busy shared-key file waits in `flock`, rather than retrying every two
seconds. Mutable state-copy locks remain nonblocking errors. The stdlib module
and runner checkout are unchanged, and the binding is restored before a guest
starts, including after interruption. Opaque older runners keep the safe retry
fallback. Upstream should expose `identity_lock(..., wait=True)` so this narrow
adapter hook can be removed. A wait does not promise OS-level FIFO scheduling.
No active guest is stopped or rekeyed. Three cross-process/cleanup regressions
plus the existing adapter/isolation suite pass (63 cases total).


### Accurate list latency regression

`tools/emu012_list_timing.py <firmware.bin> --synthetic-state <completed-state>
--fixture-state <owned-fixture>` supplements `all` with the 10,020-book catalog.
Use `--device x3` for the constrained profile. The tool freezes the matching bin,
ELF, map and partitions, clones only a validated synthetic state under emu-runs,
and preserves the accurate timing mode. No real account screenshot is allowed.
Pro navigates through Home's Library card. X3 uses Home's exposed On-card card
and normal physical buttons. The tool adds enough small TXT books to a fresh
validated synthetic SD copy to total 10,020 local books, retires only that copy's
local device index, selects the existing local-only service in that copy, and waits for a checksummed 10,020-book publication before
starting the list-open timer. Account/NVS and remote catalog files are preserved.
This avoids an unrelated remote import of the generated files. Cold indexing is setup work and is reported separately. The X3 profile's remote
Library card remains excluded by its existing capability policy.

For Pro All books, Authors and Series, and X3 On-card, it requires first page,
next page, and previous page, checking a fresh numeric `[BSLIST] Draw` record
and visible page counters. Primary Series truthfully uses its existing Saved view
footer; there, checked offsets plus changed screenshots prove paging. Pro uses an upward 250 ms swipe and downward 950 ms swipe; X3 uses the
footer buttons. Draw duration includes query settlement, paint and completed
display activation. Limits are 2,000 ms on Pro and 4,000 ms on X3; independent
delivered-release-to-completed-panel bounds catch delayed input dispatch. The
runner performs a CPU/log quiet wait before injecting each input; keep its
earlier harness-request clock separately and exclude that pre-injection pacing. Sample the
emulator completed-activation counter, capture the current QEMU panel with
`screendump <file> panel` (without the CLI settled-screen wait; X3 also has
a blank RGB primary console), and correlate it with a
fresh firmware draw and the populated pixels. Console receipt and
settled-panel capture can occur later; report those observations separately.
If a second activation completes during capture, use its later clock sample as
the conservative bound. Heap samples are taken
with each populated page active. Missing draws, errors or a threshold failure
fail qualification. `--baseline` is diagnostic only and can never qualify.

Cold recovery prepares disposable browse directories once per catalog generation.
Report its `[BSGI] Prepared` duration separately from list-open latency: moving
work into recovery does not make that work disappear. `all` and the loaded test
accept only bounded numeric source-record/merge-pass progress while this work
runs. A progress stall still fails after 60 guest seconds; the existing overall
boot/refresh deadlines and memory floors remain enforced. Cached recovery checks
headers rather than rebuilding. Gates still require their original six scenarios.


### Other list-route timing (0.12)

`tools/emu012_routes_timing.py` complements the required `tools/emu012 all` gate.
Use matching firmware/ELF/map/partitions from CI. Pro qualification uses
`--signed-state` pointing to a completed, unvisited copied `full-refresh` result;
it waits for the shared signed identity and records numeric evidence only.
X3 uses `--device x3 --synthetic-state <owned-copy> --fixture-state <fixture>`.
All state origins and outputs must remain under the review emulator-runs folder.
`--baseline` records old behavior without qualifying it. Synthetic Pro fixture
navigation may use OCR; signed-account timing never captures account/book screens.
`--cold-preparation` is synthetic Pro only and checks visible progress plus a
Settings input accepted while preparation is active, with CLI input pacing disabled.

The production route inventory is narrower than the generic interfaces. Pro has
All, Authors, primary Series groups, author books, Reading, Recently added and
On card. Dashboard Recently added uses the same recent-book query. Next/Previous
are exercised only when checked membership exposes another page. X3 exposes its
native On-card list; excluded remote widgets are not enabled by the test.
Libraries, Collections and Lists currently have no bound production providers and
show unavailable/saved-view states. `showCatalogFilter` has no production implementation. Series navigation exists,
but `requestSeries` has no production provider; saved-list membership providers
and Home collection/book-list sources have no production binding. Consequently search,
SmartScope, collection members, series members and paged Finished/Continue views
cannot be qualified as working list routes. The separate Series screen is timed
and its unavailable membership is checked explicitly. Author member paging uses
an author with more than five books; a full five-row page alone does not prove
that Next is enabled. Empty or unavailable screens must be reported explicitly,
never counted as a successful data-page timing.

### Boot sync and upgrade recovery (X4 Pro)

The `all` upgrade cases do not reproduce recovery of an interrupted large 0.12
checkpoint after a failed first request. Supplement them with these commands;
[the investigation](booksync/x4-boot-sync-stuck.md) records the verified causes,
negative controls, fixture requirements and evidence limitations.

- `tools/emu012 upgrade-library <firmware.bin> --synthetic-state <owned-011-copy> --fixture-state <owned-backend>` verifies a complete 10,020-book legacy journal, replays build 1166, then checks the upgraded publication and retained sign-in.
- `tools/emu012 boot-sync <firmware.bin> --synthetic-state <completed-owned-012-copy> --fixture-state <owned-backend>` prepares 10,000-row pending prefixes over the published 10,020 books and checks first-request failure, in-flight cancellation, and a Library/Home round trip. The disposable fixture acknowledges onboarding through its persisted codecs. `--boot-case failure|cancel|home` selects a focused case.
- `tools/emu012 boot-tailnet <firmware.bin> --signed-state <completed-copied-10020-state>/x4pro` delays the emulator link after Wi-Fi joins, checks HTTP allocation against tunnel readiness, and verifies the source remains unchanged. It never captures signed-account screens.

Use matching ELF/map/partitions, retain the existing floors and budgets, and run
one emulator at a time. `--baseline` records a negative control without qualifying
a handoff. A positive control passing the baseline must be reported as such;
never reinterpret an onboarding screen or a missed input as a firmware regression.
Cancellation timing uses the same guest clock as its input mark, not firmware
millis from a different boot origin. No physical device, serial port, canonical
snapshot modification, or auth-key file read belongs in these scenarios.
