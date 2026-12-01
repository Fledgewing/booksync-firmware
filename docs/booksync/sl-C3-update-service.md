# C3 update service prerequisite (B3 / F30–F32)

Status: service prerequisite implemented; **0 of 18 presentation rows closed**.
There is no registered live activity or renderer yet. The admitted transfer and flash ports are separately tested. The Library
methods default to unavailable. This is not an update release and does not enable
installation on a device. Do not promote synthetic service state into production
presentation evidence.

## Reuse and contract

`origin/main` already includes `feat/f32-update-admission` (`adf5c1829`), F30 feed
verification, F31 version ordering and F32 receipt recovery. PRs #112/#113/#114
were read before this work; their Home, reminder, Settings and Wi-Fi changes are
not copied or replaced. The pinned SDK remains
`f7fa9b6871192ea27d8aa37a03beaa749462c3ab`.

`interface/Updates.h` is the neutral bounded view/command vocabulary for the
18 approved B3 states. `Library::updateView()` and `updateCommand()` expose no
feed records, URLs, signing input or hardware references. No UI is implemented.

`system/UpdateFlow.*` is a single serial owner. `submit()` only queues a command
bound to the current revision; `tick()` executes outside paint. The future
runtime must serialize snapshots with the render lock and actually present the
Install/Return-progress frame before passing that exact rendered revision to the next tick. A missing or stale
render proof prevents flash/return/restart execution. Revision changes
invalidate old confirmations; duplicate pending submissions coalesce by refusal.
The service allocates no heap, task, payload buffer or framebuffer. One bounded
member `Feed::Release` is reused; a 1,280-byte class ceiling prevents silent
workspace growth. The exact native class size is recorded by the simulator;
hardware stack frames are separate compiler evidence.

The private transfer port must acquire the existing F11/F14 worker admission,
verify complete transport and detached feed trust/withdrawal before reporting
`VerifiedFeed`, and synchronously drain its producer on cancellation. Its poll
receives candidate storage only during feed selection; downloading cannot replace
the pinned release. A failed or cancelled feed cannot become a download offer by
pressing Back. Progress is monotonic, length-bounded and overflow-safe, including
native `SIZE_MAX`; 100% never authorizes installation. Producer lifetime must
outlive the service; service destruction drains an outstanding transfer.

F32 `inspect()` is read-only preflight: lock the actual staged bytes; recheck
board, partition map, size, complete-image proof, SHA-256, root and signature;
release the lock; repeat current admission before allowing confirmation. It
writes no receipt. `install()` repeats validation under a fresh lock and repeats
ReadingGate/F11/F29 admission before the existing durable receipt and writer.
A missing root is distinguished from an invalid signature without weakening
F32's mandatory verification or F30's existing rollout behavior.

Only `recover()` can publish Interrupted or Success, using the verified image
that actually booted. Short downloads show a download failure; a failed/uncertain
writer cannot claim that the previous working image booted. Its receipt remains
for next-boot reconciliation and its owner cannot start another transfer. No
same-boot success is fabricated. Return offers use F32's current digest-bound
compatibility proof, rechecked at execution. Restart remains separately queued
and performs another fresh F32 admission check.

## Signed-image and flash-port continuation

The release signature authenticates the complete artifact hash. BUD1 embeds the
board identity, exact partition table hash, conservative code identity, and an
optional exact previous-image authorization inside that signed artifact. No new
trust root, unsigned feed field or filename grants installation permission.
Local builds remain nonpublishable; dirty production inputs/SDKs produce a zero
code identity and cannot authorize return. The descriptor generator publishes
nothing and handles no private keys. See `docs/file-formats.md` for byte layouts.

`UpdateNative` implements the F32 port over `HalUpdateIo`: actual running and
inactive slots, actual partition-table reads, frozen staged-file inspections,
root-verified signatures, inactive-only writes, full readback before selection,
and a separate admitted restart. Its workspaces are members (no allocation or
large local image buffers); HAL flash calls use <=128-byte internal stack bounce
buffers so S3 caller storage may safely be in PSRAM. One staged reader is closed
for receipt/proof publication and re-opened/revalidated before the first erase;
that same final reader then supplies every flashed byte. Tests enforce a single
open reader globally.

Return requires the current image's root-verified proof, a matching nonzero code
identity, matching board/layout, and an explicit signed authorization of the
exact inactive image hash. Code changes, dirty inputs, missing/changed proofs and
ordinary legacy artifacts cannot grant return. This deliberately conservative
rule cannot infer durable-data compatibility from version order or prior boot.
No replay/serial guard is reduced. Per-slot public signature evidence is saved
before erasing that inactive slot; the running slot's evidence remains intact.

The native port and descriptor are linked for physical size/stack evidence but
are not registered as a live service yet. Feed download/admission, production
owner lifetime, Library registration, navigation and screens remain pending.
This continuation removes the prior metadata-format implementation blocker;
it does not claim any presentation parity or publish an update release.

The Storage, View details and What changed screen actions still require their
real Library navigation/result contracts. They are not claimed as implemented
or replaced with dead controls.

## Verification

Run the complete host area, without GTest or CTest case filters:

```
python3 tools/test/test-update-host.py --jobs 6
```

This configures `build/host`, discovers every executable in the update,
signature, version, HTTP/runtime, admission and file-publication directories,
and includes all C4/C5, dictionary and language-cache host targets changed by
this PR's stack. It runs every registered case in each directory, the complete
changed Python suites, the full compact-font decoder/subset/sharing suites,
and the unchanged UI/server and Library closure guards.
The command explicitly runs all three required guard entry points:
`python3 tools/test/test-ui-boundary.py`,
`python3 tools/test/test-server-boundary.py`, and
`python3 tools/test/test-library-contract.py`. Each must return zero errors;
the standalone Library contract runs even though the UI guard also invokes it.
`build/host/update-host-summary.json` records all targets, case names, commands
and failures. A nonzero result must be fixed; no case is deleted or skipped.

Then verify the native scenarios and physical build/reserve evidence:

```
pio run -e <profile>
python3 test/simulator/update_install.py <simulator-profile>
python3 test/simulator/update.py <simulator-profile>
python3 test/simulator/update_flow.py <simulator-profile> <external-evidence-dir>
python3 tools/ci/measure.py <physical-profile>
```

The simulator uses production service/policy/receipt publication with synthetic
transfer and flash ports, not a live feed or physical OTA. It is not UI/capture
parity or hardware heap evidence. The full service graph is retained and required
by the physical map/size gate even before production registration. The existing
131,072-byte application-slot reserve is unchanged.

Maintainer-only hardware verification after the concrete port is implemented:
on X4 Pro, Classic and X3, reject staged wrong-board/map, incomplete and untrusted
images without writes; keep an EPUB open and verify install/return/restart defer;
return Home, drain ownership and require a new confirmation. Interrupt receipt,
write and boot-selection checkpoints and verify recovery against the actual
boot digest. Revoke compatibility after a return offer and confirm refusal.
Measure internal free heap, largest block and task watermark (also PSRAM on S3).
No EPUB cache reset is needed. This slice does not access devices.


## Admitted source continuation

`UpdateFetch` authenticates the complete bounded feed plus its existing detached
signature before publishing a selection. It streams firmware to the temporary
image, requires exact length/hash/root/signature, and atomically publishes only
validated bytes. It retains a bounded selection for later visits; CRC is not
trust, and `UpdateFlow::restore()` requires a fresh F32 inspection before showing
confirmation. Corrupt current selections never resurrect an older backup.

`UpdateNetwork` reuses the sole F11 worker and foreground UPDATE admission from
PR #114. C3 retains its existing framebuffer and small radio tier; no second
framebuffer, task or credential store is introduced. Source workspaces are reused
session members (fetch <=10 KiB; worker/source wrapper <=12 KiB), too large for
the 6 KiB internal worker stack. Runtime must allocate the session fallibly once
on entry and free it only after synchronous cancellation/join. Worker callback
frames use the existing 512-byte network budget; pure fetch/codec frames use 256.
Admission can continue draining failed radio shutdown after callbacks are joined;
Back never spins forever waiting for a radio stop that cannot yet succeed.

The existing saved-network join logic is extracted from LibrarySync into
`SavedWifi`, preserving its credential store, preferred network and fallback
order. It never logs credentials. No API/account credentials are added to update
requests. `HalHttp` adds opt-in bounded redirects and a borrowed progress callback;
all existing callers keep zero redirects. HTTPS downgrade is always refused.
Public update trust roots come from the pinned ESP-IDF Mozilla bundle (ISRG X1
and Sectigo E46); there is no insecure fallback or leaf-certificate pin. The SDK
requires one bounded URL string per request; there is no per-chunk string churn.

Waiting/check/progress values now require actual render acknowledgement before
the service advances, so a fast response cannot skip a state before it paints.
The native owner still must mint session-scoped UI revisions and acknowledge
only its own successful foreground draw. UI/runtime registration remains pending.


## Foreground owner continuation

`UpdateRuntime` binds only bounded Library update values/commands while its
foreground session exists. Commands and draw acknowledgements carry a unique
visit cookie plus the flow revision. Hidden, stale, unpainted and retired
confirmations cannot authorize work. No acknowledgement comes from the public
UI interface. The native activity must call `acknowledgeUpdateFrame()` only after
its own real foreground display submission; the 18 presentation rows remain open
until that wiring and screenshots are verified.

A <=20 KiB fallible session allocation owns the source, native port, policy and
flow; it is allocated once per visit because these reusable workspaces cannot
fit the ESP task stack. Destruction clears Library binding and joins the source
before any borrowed callback owner is freed. Actual writer entry marks the
current boot as having attempted an update: closing/reopening cannot manufacture
an Interrupted/Success result or admit another install after an uncertain write.
Only a new boot can reconcile the receipt. A successful simulated restart is
issued once per session; authorized return retains its own progress copy rather
than displaying the ordinary new-install restart message.

The additional owner checks use the real F32 policy and simulated raw slots,
including actual image/proof reads and admitted source worker. They prove stale
owner/frame refusal, write-before-paint refusal, one-shot restart, uncertain-write
retirement, exact next-boot result and verified return without rewriting flash.
They do not qualify a physical device, TLS heap margin or on-device watchdog.

## Owned B3 presentation

`ui/updates/Panel` uses only Library update values and revision-bound commands.
`system/UpdateScreen` owns the foreground activity, paints with the shared
BookSync presentation kit and acknowledges only the completed real frame.
Install, restart and return progress have no actions and refuse Back/Home/sleep.
The update menu is reached from the owned Settings hub; retained OTA/SD update
entries on these profiles route here too, so filenames cannot bypass trust.

Storage and What changed explicitly retire the full update session and worker
before pushing the child. ActivityManager retains pushed parents without
calling onExit; startActivityForResult restores/revalidates the session in its
normal callback. Session retirement and restoration hold RenderLock so a paint
cannot acknowledge a freed owner. Input sampled for a prior screen cannot
activate or dismiss the new screen during a synchronous write/result transition.

Storage retains only a small offer across the child.
Only a fallible <=1 KiB authenticated offer survives that visit; returning
rechecks its signature and current free space. Result/news returns reconcile
actual running bytes again. Details stays local to the same bounded activity.
Back to book queues a Library intent; Home validates its saved path and consumes
that intent once before opening the existing reader.

The combined translated vocabulary requires a 2,176-key LanguageCache ceiling.
Its validation bitsets each grow by 16 bytes, with no cache layout change.
The cold language schema uses five byte-encoded flash bytes per key (16-bit
suffix offset, 12-bit ID, 7-bit prefix and format flag), instead of an aligned
pointer record. Identical English values share their existing offset-table
bytes. These changes retain every key/text and avoid new heap storage or
unaligned reads; cache wire layouts and source/keyset hashes are unchanged.
The editor/template generator advertises the same 2,176-key parser ceiling.
The screen keeps its <=192-byte formatting buffers in its single <=1 KiB
fallible Activity allocation. It allocates no framebuffer or payload buffer.

Install and previous-version selection render the Library percentage and a bar.
These synchronous operations publish 0% before work and 100% after success; they
do not reuse download progress or manufacture intermediate write percentages.
Simulator evidence also includes explicitly labeled render-only 76% install and
60% previous-version samples. These use the production screen renderer while
leaving the live Library snapshot and service paint acknowledgement unchanged.
The capture runner checks each bar interior pixel against its stated fill.
All three uncancellable states replace Back/footer hints with Please wait and
controls paused. No additional allocation or framebuffer is introduced.

`test/simulator/update_ui.py` drives Settings, real Library commands, the sole
admitted network worker, Root-signed synthetic feed/artifacts, byte inspection,
slot writes/readback and the production renderer. Only hardware and transport
are replaced through SIMULATOR-only private ports. Install/return restart exits
the process; the next process inspects persistent slots/receipts. An uncertain
write never produces interrupted/success in the same boot. These scenarios are
not ESP32 heap, task-watermark or physical-panel evidence.

Hardware verification (maintainer only; this task never accesses devices): on an
X4 Pro, Classic and X3 use Settings > Updates with the existing saved Wi-Fi
credentials. Check Preview, cancel during download, retry a failed transfer,
open Storage and return, choose Later and Back to book, then use an independently
signed board/layout-correct test artifact for install and next-boot recovery.
Confirm serial logs contain no credentials, receipts reflect actual running
hashes, and failed board/layout/signature checks leave the active slot unchanged.
Measure internal heap/largest block and worker stack watermark; on Pro/Classic
also check PSRAM without treating it as DMA/internal capacity. No EPUB cache
reset is needed. Do not publish a release or sign an artifact as part of UI QA.


## Application and SDK stack boundaries

Session construction borrows configuration by const reference and keeps
construction/recovery in separate non-inlined functions. Each owner still copies
its small configuration into its existing heap workspace; no borrowed temporary
outlives construction and no extra allocation was added. The live application
frame gates stay at 256 bytes for Runtime/Flow/Fetch/Stage and 512 for the network
callback/control boundary and presentation. Final LTO records are checked too.

The SDK HTTP reader already uses a fixed 2,048-byte stack chunk. Physical builds
now instantiate the unchanged HTTP body once in the HAL translation unit rather
than a tightly gated application file. That SDK cost is visible in a separate
2,304-byte compiler/final-frame gate and `http-sdk-stack-usage.txt`; the existing
network worker remains 6,144 bytes. The transport tests compile the shipping
out-of-line body against the faultable SDK. Native profiles use the exact same
body inline while replacing the board HAL. This does not establish the combined
runtime task high-water mark or eliminate the SDK buffer; hardware verification
must still measure the worker's actual peak.


## Validated C3 slice (2026-11-30)

All 18 B3 states have mockup/before/after captures on Pro, Classic and X3.
Each profile passes 14 live update scenarios, plus the affected owned Settings,
Storage/news and Home-menu regressions. The original missing-route baseline is
retained explicitly; no nonexistent old update screen was fabricated. The
scenario assigns hardware/transport/test facts, never a UI screen enum.

The physical artifact checkpoint is `test/sl-c3-evidence` (`0b78d7654`). Commit
trailer normalization did not change its source tree. Native programs were built
at `dcc445404`; only CI frame-evidence registration changed afterward. Reports,
program/artifact hashes, source pins and the capture index are outside this repo
under the task's `fx/X4-012-UI/captures/sl-C3/` directory.

| Physical profile | Image bytes | Free app-slot bytes | Static application RAM |
| --- | ---: | ---: | ---: |
| default (C3 X3/X4) | 6,421,344 | 132,256 | 93,988 |
| x4-pro | 6,234,512 | 319,088 | 155,240 |
| x4-classic | 6,087,536 | 466,064 | 151,512 |

The required reserve remains 131,072 bytes. Final live update UI/source/runtime frames
max out at 224 bytes on C3 and 256 on Pro/Classic, under their respective gates. Image/slot port frames stay within 256 bytes.
The separate SDK HTTP frame is 2,112 bytes on each target. These are compiler
frame/static-RAM measurements, not hardware heap or combined task watermarks.

### Strict compile-time frame preservation

The C3 LTO selector leaves UpdateFlow, UpdateFetch, UpdateProof,
UpdateDescriptor, UpdateImage, SavedWifi, UpdateStage, UpdateNative and
UpdateRuntime outside LTO. This makes their existing 256-byte compiler errors
effective at object compilation, rather than relying only on final-link frame
measurements. No frame threshold or contract test is relaxed.

The unchanged harness reproduces the integration failure on this PR alone:
`python3 tools/ci/test_harness.py HarnessTests.test_c3_lto_preserves_each_strict_application_frame_gate`.
After preserving the update files, it still rejects the stacked C5 prerequisites.
PR #122 must add `RecoveryRuntime.cpp`, `RecoveryScreen.cpp`, `StorageScreen.cpp`,
`services/Recovery.cpp` and `services/StorageStatus.cpp` to the same `preserved`
tuple in `src/booksync/server/bookorbit/SyncBuild.py`. Keep all existing middleware
registrations, compiler error thresholds and the harness unchanged. That change
belongs to #122; this PR does not change its recovery/storage build policy.

Hardware follow-up (not performed here): on X3, check a signed update, download
and install it, then verify the next-boot result. The screen flow should be
unchanged; compiler stack reports and firmware reserve checks provide the
build-time evidence for this change. No cache reset is needed.
All three artifacts contain exactly one CRC-valid descriptor with the correct
board/layout and a nonzero code identity. These local test artifacts carry no
return authorization and were not signed with a production key or published.

100 affected service/runtime/presenter cases pass, including the shipping
out-of-line HTTP body. Language/cache, generator, built-in matrix, template,
packaging and UI/server boundary checks pass. For the live flow, build the chosen
native profile and run `python3 test/simulator/update_ui.py <profile> <outside-output-dir>`.

Two explicit product decisions remain outside the 18 approved states: more
specific copy for an uncertain write before a real restart, and any broader
signed compatibility attestation that permits returning across different source
code. Until then, uncertain writes use the generic unavailable screen and block
another install until reboot; different/unknown code compatibility uses Previous
version unavailable. Neither condition fabricates a successful or interrupted
boot result, resets guards, or infers trust from filenames.
