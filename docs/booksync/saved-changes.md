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
A pre-publication failure leaves the old generation active. An uncertain final
barrier remains Pending until positively reconciled; it never reports Failed while
a new selector might be active. On restart, one validated selector chooses both
stores together. Unknown/corrupt primary selector bytes are never overwritten by
reset. The selector and paths use a bounded boot workspace (at most 416 bytes),
without a payload buffer, task, framebuffer or new heap allocation. Cached Home
and reminder values are refreshed only after the whole reset is confirmed.

Validation: build and run `SavedChangesTest` from the native test CMake project.
It exercises production journal generations, restart, uncertain attempts, stale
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

Validated code revision: `9472e776d` (subsequent documentation-only changes do not
change these binaries). The 22 affected host cases (10 saved-change and 12 owner),
10 CI harness cases, UI/server boundaries and UI-only link/offline boots pass.
All six states pass production-runtime reachability, Back and per-state geometry
on `simulator-X3`, `x4-pro-simulator` and `x4-classic-simulator`. Final screenshots
were inspected on all three profiles. Maintainer visual approval remains pending.

| Firmware environment | Image bytes | Free app-slot bytes | Linked static RAM bytes | Reserve/map/frame gates |
| --- | ---: | ---: | ---: | --- |
| `default` | 6,415,584 | 138,016 | 92,948 | PASS |
| `x4-pro` | 6,220,112 | 333,488 | 154,208 | PASS |
| `x4-classic` | 5,933,856 | 619,744 | 150,496 | PASS |

The minimum free app-slot reserve remains 131,072 bytes. C3 has only 6,944 bytes
above that minimum; combined parallel-slice integration must rerun this gate.
No budgets were relaxed. The C3 journal-usage frame is 128 bytes; the largest
saved-change render frame is 368 bytes. These individual compiler frames do not
replace hardware task high-water checks.

Capture index, exact program/scenario hashes, per-state geometry, test logs and
compiler/link reports are outside the repository under the task's
`fx/X4-012-UI/captures/sl-C2/` directory. Its `index.html` compares all nine approved
states: six implemented after frames per profile, and three labeled reset-scope
decisions without fabricated after frames. Baseline menus show that these routes
were absent on main. No device, Orbify pin or upstream issue/PR/comment was touched.
