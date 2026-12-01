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

## Complete host suite

From the repository root, with CMake, a C++ compiler and Python/fontTools installed:

```sh
python3 tools/test/test-c5-host.py
```

This explicitly runs `test-ui-boundary.py`, `test-server-boundary.py` and
`test-library-contract.py` (including the standalone contract run), and every
test in the complete Recovery, Index and shared-button
executables, plus the whole boundary/isolated-contract, CI harness/size and font
subset/sharing/packed-glyph suites. It uses no GTest or unittest case filters.
Use `--font-python /path/to/venv/bin/python` for a separate fontTools environment;
`--build-dir` and `--out` select host build and evidence directories.
The 30303c1c stack passes **137 cases** (81 C++ and 56 Python), plus the server
boundary and isolated UI compile/link/offline-boot checks. No assertions or
production code needed changes. Per-suite commands/counts and all output are in
`results.json` and the adjacent logs; any failed suite fails the command.

## Current review and validation (public-style #130 stack)

The [public-style integration receipt](c5-style-verification.md) records each
requested check separately, the complete host suite, capture identity and
current reserves. The earlier [packing receipt](c5-packed-verification.md) is historical.

The [strict C5 compiler-frame fix](c5-strict-frames.md) and the Index target
source registration remain intact. Fresh captures and the stricter calibrated
weight audit supersede the earlier all-match verdict; the five density misses
and before/after crops are documented in the complete row review.

The current strict audit applies `/Users/temporalis/booksync-review/acceptance.md`,
including its 12-01 font-weight rule. Weight is explicitly judged on every row.
**Visual counts: 7 matches, 5 differs, 0 blocked**.
All twelve states are reachable through the production Library, service, store
and input routing. See [the complete row review](c5-parity-review.md).

Fresh gallery: `/Users/temporalis/booksync-review/captures/all/pr122/index.html`.
It includes the approved mockup, an actual #130 Home baseline (the C5 routes do
not exist there), and live Pro/X3/Classic captures. Reset/card-failure evidence
is synthetic; no fixture Library supplies scenes or successful operations.

The parity-capture code and all three native binaries are
`1aa49e05ad2ba84184f85aaff6bc5de436dff6db`, stacked on unmerged #130
`30303c1cbe03bb4ede38e9ceba923142ebbcd366`. Later
documentation-only commits leave application/library sources and assets
unchanged. Recovery service prerequisites from #116 are included because #130
does not contain them. SDK and Orbify pins are unchanged.

Complete validation passes: all 137 host cases listed above (including Index 52,
19 recovery/store and 10 shared-button cases);
UI/server boundaries (including 22 rejection tests, isolated UI compile/link
and two offline stub boots); all font-subset, shared-table and packed-glyph checks; shared component
geometry and actual row/action weight pixels on all three profiles;
and 8 live recovery scenario modes plus 4 normal-reboot checks per profile.
Nine additional modes per profile cover four Storage capacities and five modal
Back/cancellation paths. The Storage mode includes failure → Storage → Back →
unchanged failed report → Try again; the supplemental cases cover
ready/nearly-full/missing/unknown capacity. Gallery receipts
bind every runner to the final executable hash. The simulator captures the SDL
presented panel, including the actual gray planes, rather than the restored
black/white working buffer.

All three physical-target builds (default, x4-pro, x4-classic) and unchanged
partition/map/retired-writer/emitted C5 frame gates pass. No device was accessed.

| Profile | Binary bytes | Bytes free | Linked static RAM |
| --- | ---: | ---: | ---: |
| X3/C3 | 6,389,072 | 164,528 | 93,900 |
| X4 Pro | 6,323,952 | 229,648 | 157,248 |
| X4 Classic | 6,037,696 | 515,904 | 153,552 |

The unchanged X3 floor is 131,072 B; the current image is **33,456 B above** it.

Emitted service/runtime/store/recovery-screen/Storage-screen frames pass their
unchanged 256/256/512/1,024/1,024-byte gates. These are per-function compiler
frames, not whole-call-chain stack or runtime heap measurements. Binaries,
hashes, maps, exact frame evidence and logs are under the gallery's
`validation/` directory.

Recovery owns one fallible ActivityManager allocation bounded at 512 bytes;
Storage owns a separate allocation bounded at 256 bytes because both survive
across loop calls. No new task, payload heap or framebuffer is introduced.
Light row separators reuse the existing renderer gray planes, with the normal
black/white fallback when gray is unavailable.

Hardware follow-up only: Settings → Previous restart → Recovery options;
export locally, inspect the allowlisted report, test failure/Storage/Back/retry,
remove a report, and verify temporary basic settings revert on normal restart.
Check optional setup/Back and once-only news, plus Classic/X3 focus. Inspect
internal heap/largest block/task watermarks. No EPUB cache reset is needed.
No device, merge, diagnostic upload or upstream post was performed.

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
The gallery's `supplemental/index.html` includes these states and their Back
images on all profiles.
No devices accessed. Hardware follow-up: open Storage with a healthy card,
then a nearly-full or unavailable card; check the status/decimal capacity and
Back. No EPUB cache reset.
