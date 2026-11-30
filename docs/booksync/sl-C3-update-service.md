# C3 update service prerequisite (B3 / F30–F32)

Status: service prerequisite implemented; **0 of 18 presentation rows closed**.
There is no registered live transfer/flash port, activity or renderer. The Library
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

Run only the touched target and affected scenarios:

```
cmake -S test -B <host-build>
cmake --build <host-build> --target BookSyncUpdateInstallTest -j 8
<host-build>/host/update_install/BookSyncUpdateInstallTest
python3 tools/test/test-ui-boundary.py
python3 tools/ci/test_size.py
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
