# C5: restart reports and getting started

This slice implements the twelve `blocked C5` states from the 0.12 X4 parity
audit. Service prerequisite: PR #116, `feat/012-c5-recovery-service`. The dependent
UI uses the existing Library facade, presentation kit, activity ownership,
FilePublish durability barriers, account service picker and B2 upgrade notice.
PRs #112–#114 were inspected before implementation; their Home-menu, reminder
layout and Wi-Fi lease changes remain owned by those branches. No duplicate
network/auth service or direct vendor interface is introduced.

## Contract and ownership

The HAL playbook's legacy `HalFile`/destructor-close advice conflicts with
AGENTS. This slice follows AGENTS and the live `FilePublish` contract: `FsFile`
validators and explicit publication/close barriers.

`interface/Recovery.h` exposes bounded scene values and owner/revision-bound
commands through Library. `services/Recovery` admits only user-openable entry
scenes; success/progress/failure scenes come from actual operations. Commands
coalesce, reject stale revisions and cannot revive a closed view. The serialized
main loop runs the tiny local store outside paint and outside readers or USB
storage ownership. A synchronous progress paint precedes the export operation.

Boot capture uses a fresh hardware nonce, a bounded reset category and allowlisted compiled firmware/source/profile identity. Software identity is captured with each restart, not taken from a later exporting firmware. Calling
boot twice cannot recapture the same restart, even after deletion. Reports never
automatically open over a book. The existing native crash text/core-dump file is
not an input to this service or its export. The last five allowlisted summaries
are retained. Export writes `/BookSync/recovery/reports.txt` only on consent;
there is no upload path. The owned export filename is excluded from the saved-book catalog; other files in that folder remain eligible. Deleting the newest report exposes the preceding one;
repeating removal can delete all five. Report mutations invalidate stale exports; welcome/news checkpoints preserve unchanged exports. Restart reconciles an interrupted cleanup before publishing readiness.

See `docs/file-formats.md` for v2 storage details. A corrupt current ledger or
torn first publication is preserved and fails closed. A complete current record
may be visible after an uncertain final barrier; no UI claims a successful
write until the transaction and cleanup confirm. An older backup never revives
a deleted report. Full/absent/read-only card failures retain source reports.

## Temporary recovery and setup

Basic mode changes two volatile read policies: default Home layout and built-in
reader fonts, including disabling publisher/SD font selection. It never mutates
or serializes the saved settings object, security, sign-ins, reading records or
unsent work. Layout edits are refused while the temporary default is displayed.
Normal next boot retries the original saved choices. The verifier rejects reader
descendants and storage-exclusive owners. This is not a forgot-code or unlock
command; C4 owns separate verified security recovery.

First-run setup is optional and Home-only. Existing reader installations receive
once-only upgrade news after the retained B2 notice, rather than new-install
setup. Back skips optional setup/news for the current boot, with a durable
checkpoint when the card permits it. A failed checkpoint is logged and can be
retried on a later boot; it never creates a repeated overlay in this boot.
Explicit Getting started and Upgrade news entries remain available in Settings.
The connection action reuses the existing Library service picker; Review upgrade
reuses the existing B2 presentation and sync intent.

## Review and verification

Captures are outside the repository under the requested `captures/sl-C5/` root.
The index presents all twelve approved mockups, an actual baseline Settings
frame (the C5 routes did not exist), and each live after state. The coordinator
approved Pro and Classic captures and settled the export-failed Storage action:
it opens the device Storage screen, also available at Settings → Storage.
The inspected C4 branch has card services but no Storage screen, so this slice
supplies the approved minimal read-only view. Scenario logs and measured text
geometry accompany the original PGM/PNG framebuffers.
Simulator reset evidence and card failure are synthetic; the Library, recovery
service, store, input routing, rendering and Back behavior are production code.
No fixture Library supplies a scene or fabricates a successful operation.

Focused tests cover retention, dedup, deletion, corrupt/full storage, every
publication cut, stale/duplicate/closed commands, export failure/retry and the
basic verifier. The service/store uses bounded static control/codec data and no
new task, payload heap allocation or framebuffer. Recovery has one fallible
ActivityManager-owned allocation, bounded at 512 bytes, and the optional Storage
child is separately bounded at 256 bytes, because their lifetimes span loop calls. Compiler/linked size gates do not measure hardware heap or
whole-call-chain stack watermarks.

## Parity and validation receipt

The shared external gap table closes all twelve C5 implementation rows. The
coordinator approved Pro and Classic captures and specified the Storage
navigation. The failed report remains live underneath a read-only Storage
child; Back restores the same owner/revision/report and Try again focus.
Settings opens the same screen. There are no remaining C5 destination decisions.
X3 and the added Storage captures are supplied for review.

| States | Result |
| --- | --- |
| `crash-summary`, `crash-empty`, `diagnostics` | Live Library views and Back verified. |
| `export-confirm`, `export-progress`, `export-done` | Actual local publication and modal Back verified. |
| `export-failed` | Actual failure → shared Storage → exact failed report → successful Try again; Settings Storage and Back verified. |
| `recovery-start`, `recovery-active` | Verified volatile policy, cancellation and normal next start. |
| `report-clear` | Real deletion, preserved pending/book data, Back and restart verified. |
| `first-run`, `upgrade-news` | Home gating, checkpoint, setup/review destinations and Back verified. |

- Nineteen focused recovery/store host tests pass, including every publication
  and deletion-cleanup cut, five-report retention, source identity from multiple
  software builds, failed checkpoints, duplicate/stale/closed commands and the
  basic verifier. The pinned SDK's production storage/stream host test also
  passes its checked empty/error/cache-retry geometry cases.
- The initial Pro, Classic and X3 receipt has sixteen live scenarios plus five
  normal-reboot checks per profile. The affected `failed` scenario and new live
  `storage` scenario are rerun on all three profiles for the coordinator follow-up.
  The new scenario verifies the ledger is byte-identical during/after Storage
  and Back restores identical failed-report framebuffer pixels on each profile,
  repairs the synthetic card failure and retries successfully, then checks the
  shared Settings entry and Back. The additional affected export scenario
  refreshes the real catalog,
  proves its generation advances and counts the preserved TXT without counting
  the owned recovery export. No fixture Library supplies a state or success.
- UI/server boundaries pass, including 22 rejection tests, isolated UI
  compile/link and two offline stub boots. Text geometry passes for all profiles.
- The external index contains 36 original mockup/baseline/live triples and all
  scenario PGMs/PNGs/logs. Baseline Settings accurately lacks the C5 entries;
  absent before-state screens are not fabricated. Source screenshots retain
  original device/gallery dimensions and usable-area differences.

The unchanged required free app-slot reserve is **131,072 bytes**; C3 retains
**2,496 additional bytes**. The latest
physical builds and `tools/ci/measure.py` include partition, map, retired-writer
and emitted C5 stack-frame checks. These measurements cover this slice; combined
parallel-slice images still need their own unchanged reserve gate.

| Image | Bytes | Free slot bytes | Linked static RAM |
| --- | ---: | ---: | ---: |
| C3 / X3–X4 | 6,420,032 | 133,568 | 92,860 |
| X4 Pro | 6,225,232 | 328,368 | 154,104 |

| Maximum emitted C5 frame | C3 | X4 Pro | Gate |
| --- | ---: | ---: | ---: |
| Service | 128 | 144 | 256 |
| Runtime | 192 | 96 | 256 |
| Store | 256 | 256 | 512 |
| Screen | 256 | 352 | 1,024 |
| Read-only Storage screen | 256 | 256 | 1,024 |

C3 frame evidence comes from final LTO output; Pro's ordinary emitted frames
are collected when those sources are not in LTO. These are per-function frames,
not whole-call-chain stack high-water marks. No hardware heap, largest-block or
PSRAM measurements are claimed. Hardware images embed committed source
`7ed270f1`; subsequent receipt/documentation changes do not alter firmware code.
Local test builds intentionally use the repository's 0.0.0 test identity; each
report also records the compiled source prefix and C3/S3 profile.

Capture index:
`/private/tmp/claude-501/-Users-temporalis/c9178628-fdf5-46d3-a4c3-904de2daad4d/scratchpad/fx/X4-012-UI/captures/sl-C5/index.html`

Service [#116](https://github.com/Fledgewing/booksync-firmware/pull/116) and
UI [#122](https://github.com/Fledgewing/booksync-firmware/pull/122) remain draft.
No device was accessed, no Orbify pin changed, and no upstream PR/issue/comment
or merge was made. No diagnostic upload path exists.

Maintainer hardware check only, after capture approval: on X4 Pro open Home →
Settings → Previous restart and Recovery options. Export, inspect the local
redacted file on a computer, remove a report, and test card failure/retry. Start
basic mode, verify default Home/built-in fonts and that the settings lock remains
in force; save another preference, restart normally, and confirm original Home
and font selections remain saved. Check optional setup/Back and once-only news
with a book open versus Home. Repeat with X3 buttons, expecting the bounded
summary and no full core dump, and Classic button focus. Inspect internal heap,
largest allocatable block and task stack high-water marks. No EPUB cache reset
is required. No device has been accessed by this slice.

## Settled Storage destination — coordinator follow-up

The UI talks only to `Library::submit(OpenStorage)` and its `storageStatus()`
value. A pure tested service projects mounted/missing/unknown card facts and
free bytes; it distinguishes unavailable geometry from a full card. The runtime
reads `HalStorage::ready/startupError/totalBytes` and the checked `usedBytes(out)`
once per foreground visit. The thin checked overload forwards the pinned SDK's
existing checked count under the HAL lock, so an I/O failure never looks like an
empty card. Native HAL uses its existing UINT64_MAX failure sentinel instead.
The snapshot is guarded against reader, USB and network ownership. It does
not mount, format, eject, enumerate or write to the card. Card status describes
the HAL's mounted/startup evidence, not a new hot-plug detector.

The Library retains at most a 24-byte snapshot and one callback pointer. One
fallible ActivityManager-owned Storage activity is bounded at 256 bytes, because
it must survive across loops; it reuses the existing renderer/framebuffer and
allocates no task, payload or file handle. Paint uses only its cached snapshot.

Hardware follow-up (no devices accessed here): on Pro and Classic/X3, cause a
local export failure, open Storage, inspect card/free space, press Back and
confirm the original failure and Try again remain. Restore the card condition,
retry successfully, and confirm Settings → Storage returns to Settings on Back.
No EPUB cache reset is needed.


### Coordinator Storage polish

Storage reuses the house letter-spaced READY / NEEDS ATTENTION eyebrow.
Missing or unknown card evidence and unavailable free space need attention;
with valid sizes, 10% free or less is nearly full. This is a presentation status,
not a new persistent setting or storage action. The <=24-byte snapshot is unchanged.

Sizes use decimal GB (1 GB = 1,000,000,000 bytes) and one fractional digit,
calculated with integer division in a bounded 64-byte buffer. The full-width
capacity line shows, for example, `34.9 GB free of 59.6 GB`, without squeezing
it into the usual half-width row value. A known volume total is retained when
the free-space query fails: `— GB free of 59.6 GB`; missing cards do not borrow
stale capacity. No total is invented when the HAL does not supply one.

Four additional live Settings → Storage → Back scenarios per profile capture
ready, nearly full, missing and unknown-free/known-total states. They use explicit
simulator hardware facts through the production Library/projector/screen, not a
fixture Library. The original report-failure Storage/Back/retry flow is rerun.
The capture index includes these states and their Back images on all profiles.
No devices accessed. Hardware follow-up: open Storage with a healthy card,
then a nearly-full or unavailable card; check the status/decimal capacity and
Back. No EPUB cache reset.


Polish validation: all nineteen host tests and all five affected live cases on
each of Pro, Classic and X3 pass, including measured text fit and Back/report
preservation. Firmware receipts were collected from the isolated checkout
`/private/tmp/c5-polish-device-build` at `7ed270f1`; copied binaries, hashes, maps,
compiler frames and logs are under the external validation root. Both firmware
gates pass with the unchanged reserve. Storage's maximum emitted frame is
256 bytes on both C3 and Pro; the snapshot remains <=24 bytes.
