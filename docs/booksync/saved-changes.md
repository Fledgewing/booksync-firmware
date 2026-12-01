# Saved changes (C2 / F43)

`SavedChanges` is the serialized policy service behind Library's cached
`savedChanges()` and revision-bound `savedChangesAction()` methods. It has one
command slot. UI acceptance never means delivery. `work()` must run with reading,
network workers and paint excluded. `settled(confirmedChanges)` is called only after the existing
sync worker has joined; the next inspection reads durable journal generations.
Its bounded retirement count comes exclusively from SyncOwner Finished checkpoints
after durable outgoing retirement, excluding inspection/preparation records.
There is no second transport, queue writer or remote replay policy.

Counts describe outgoing F07 records, not page turns or logical annotation totals.
`waiting` counts records without an uncertain attempt, including complete phase
bits that have not yet been retired by the owner. `review` counts durable uncertain
attempts. The two counts are disjoint and sum to the validated outgoing records. Outgoing `queue-*.journal` generations for all retained scopes
are inspected without exposing identities. Current/backup overlap is counted once;
unknown versions, unreadable files and directory limits publish unavailable rather
than partial or zero success. Inspection journals are edition preparation, not
saved user changes. Immutable reader-history archives are retained local evidence
and can overlap promoted records; they are never counted again as outgoing work.
The live native producer contributes capacity pressure only.

Near means at least 80% of entry or byte capacity; full means no entry slot or no
room for the smallest valid record plus its pre-reserved checkpoint (1051 bytes).
Existing enqueue remains the authority for each concrete record's byte admission.
No record is evicted. Saved-book opening remains independent of outgoing admission.
Recovered requires pressure to clear and a lower validated outgoing count, with
the reduction covered by that joined worker's confirmed retirements; it survives refresh until Done acknowledges the message. Owner
retirement already requires phase acknowledgements plus adapter reconciliation.
The proof is consumed by one inspection, including failure. Smaller queues after
external file removal, card replacement or ordinary refresh do not establish delivery.
Failure and unknown outcomes retain their journal bytes.

The settings-only reset allowlist is settled: Home layout/widgets (including
widget-owned options) and reminders. These are the BookSync-owned settings stores
currently present. Native CrossPoint device/reading preferences, PIN/security,
reading files, original upgrade records, unsent changes, sign-ins, Wi-Fi and pairing
remain outside the selector and untouched. Service/account selection is retained
with sign-in state. New BookSync option stores must explicitly join this generation
rather than silently expanding reset into native or user-data paths.

`SettingsGeneration` publishes one 16-byte selector with the existing FilePublish
barriers. Generation zero reads the legacy filenames. Each reset selects a fresh,
previously absent pair of generation paths; both stores then read their existing
missing-file defaults. Old files and backups are retained. No settings are deleted
or overwritten to reset them. Subsequent edits write only the active generation.
A pre-publication failure leaves the old generation active. Once selector
publication is attempted, an uncertain result (including storage loss or a
temporarily missing selector) remains Pending until the same target is positively
confirmed, with recovery attempts at most once per second; it never reports Failed while
a new selector might be active. On restart, one validated selector chooses both
stores together. Unknown/corrupt primary selector bytes are never overwritten by
reset. The selector and paths use a bounded boot workspace (at most 416 bytes),
without a payload buffer, task, framebuffer or new heap allocation. Cached Home
and reminder values are refreshed only after the whole reset is confirmed.

Complete host validation (run from the firmware repository; CTest 3.29+):

```sh
python3 tools/test/test-c2-host.py --build-dir ~/booksync-review/rb121-host --out ~/booksync-review/logs/pr121-full-host
```

This builds every BookSync host executable plus shared action buttons and runs
all their CTest cases, registered host guards, five local HTTP fixture scenarios,
unregistered boundary/geometry cases, the complete CI harness/parser suite and
the compact-glyph decoder suite. The HTTP fixture uses synthetic local inputs.
It explicitly runs `python3 tools/test/test-ui-boundary.py`,
`python3 tools/test/test-server-boundary.py`, and
`python3 tools/test/test-library-contract.py`. It applies no case-name filters,
rejects disabled/skipped tests, and writes the
full target/case inventory, logs, JUnit and summary JSON. This supersedes the
previous SavedChanges-only or three-target command.

The SavedChanges tests exercise production journal generations, restart, uncertain attempts, stale
commands, byte/entry capacity, rejection preservation and acknowledged retirement.
The simulator uses the boot-composed service, Library sync scheduler and admitted
worker on every scene; only its private remote adapter is synthetic (the #112
fixture pattern). The real SyncOwner reconciles two durable uncertain attempts.
Back cancels/drains a held worker without changing its records. A second admitted
run confirms records before capacity recovery. The full-queue path opens the real
on-card Library and a saved text book, and checks its reading gate.
The screen borrows non-reading admission with the same lifecycle pattern as #112,
refuses admission over a retained reader, and paints Checking synchronously before
the next loop can lend C3's sole framebuffer. Missing sync setup routes to the
existing Library service picker.

Maintainer hardware verification (no device used during implementation): open
Settings -> Saved changes on X4 Pro, X4 Classic and X3. With offline captured work,
check counts, Connect/Sync, Back during reconciliation and return after sync. At
capacity, saved books must still open and existing journal bytes must remain.
Check internal heap/largest block and sync worker stack margin on C3. No EPUB
cache reset is required. For reset, first customize Home widgets/options and reminders. Cancel must keep
them. Reset must restore both defaults together. With selector staging blocked,
Try again/Cancel must keep both old settings, native preferences and preserved
data. Reboot after success and failure. Forgotten-code recovery remains separate.

Resource mechanism: one fallible ActivityManager-owned screen allocation is
bounded to 384 bytes; its lifetime spans input/render frames, so task-local
storage cannot own it. There is no new task, payload buffer or framebuffer.
The scanner uses a fixed 384-byte boot workspace and bounded streaming reads.
The paint frame contains fixed geometry, a 96-byte numbered label and the shared
96-byte action layout; these small automatic values avoid per-paint allocation.
Compile gates are 256 bytes for service/controller, 512 for runtime/scan, and
1,024 for the screen. The existing journal stays in LTO; its new usage() frame is
checked at final link. These are individual compiler frames, not total task
high-water measurements or hardware heap claims.

Validated code revision: `1ef570fd1`. All 236 affected host cases pass: 8 settings
selector tests, 12 SavedChanges/controller tests, 58 reminders, 26 layout, 44 layout
editor, 52 Library/index, and 36 reminder-gate tests. Selector tests inject every
I/O failure, power cuts before/after visibility, repeat reset and abandoned paths;
Failed always keeps the old generation across restart. Unknown selectors are
preserved. Card loss after an uncertain commit stays Pending, and recovery
retries the same target at most once per second until confirmed; a later restart
cannot turn a reported Failed result into a completed reset. Pending does not
repeatedly publish/redraw an unchanged result.
The 10 CI harness cases and UI/server boundary, UI-only link and offline boots pass.

All nine states pass production-runtime reachability, Keep/Cancel/Back/retry and
per-state geometry on `simulator-X3`, `x4-pro-simulator` and `x4-classic-simulator`.
Reset failure blocks the real selector staging path with a directory; the Library
command, boot service and actual FilePublish execute unchanged. Original setting
and file hashes, native preference values, sync credential owner/epoch and pending
records remain unchanged. Removing the fault and choosing Try again selects both
default stores together; a fresh selector instance confirms restart selection.
No reset model/port is mocked. The remote adapter remains synthetic for queue sync.
All nine new reset PNGs were visually inspected. The 18 queue/downgrade PNGs are
byte-identical to the coordinator-approved captures. No scope decision remains.

Historical pre-#130 measurements (current stacked measurements are in the linked review below):

| Firmware environment | Image bytes | Free app-slot bytes | Linked static RAM bytes | Reserve/map/frame gates |
| --- | ---: | ---: | ---: | --- |
| `default` | 6,419,616 | 133,984 | 93,372 | PASS |
| `x4-pro` | 6,223,456 | 330,144 | 154,624 | PASS |
| `x4-classic` | 5,937,312 | 616,288 | 150,912 | PASS |

The minimum free app-slot reserve remains 131,072 bytes. No budgets were relaxed.
C3 has 2,912 bytes above that floor; combined parallel-slice integration must
rerun reserve/map/frame gates. These are individual compiler/link measurements,
not hardware heap or task high-water claims.

Capture index, exact program/scenario hashes, per-state geometry, test logs and
compiler/link reports are outside the repository under the task's
`fx/X4-012-UI/captures/sl-C2/` directory. `index.html` compares all nine approved
states on all three profiles. Final firmware reports are in
`validation/reset-reports/`; earlier six-state reports/captures remain as history.
No device, Orbify pin or upstream issue/PR/comment was touched. No merge performed.


The glyph-metric packing validation on #130 `b735ff76` supersedes the earlier
focused test report. See [C2 validation on lossless glyph-metric packing](parity-c2-130.md):
117 executables exercised, 2,339 CTest entries, 53 additional Python cases and
five local HTTP scenarios pass, with zero skips. One stale 24px Resume-radius
assertion was corrected to the approved 23px geometry, and five size variants
now require the actual control before checking separation. Production code is
unchanged. All 27 PNGs and 27 raw PGM frames are byte-identical to the previous
head, retaining nine matches / zero differs / zero blocked. Current reports and
identity hashes are under `~/booksync-review/captures/all/pr121/`; the earlier
firmware table above is historical pre-#130 evidence.
