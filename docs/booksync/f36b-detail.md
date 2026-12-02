# F36b book detail and actions

Stacked on #117 `fix/012-library-series-parity` (`7a3e27155`). Approved source:
Orbify main, `docs/design/booksync-firmware/F36b-DETAIL.md`, `f36b-detail.html`,
`mockups.html#F36b` and `SCREENS.md#f36b`; PR #247 is merged. No feature flag is
named. Library's existing Details intent is the entry, not a new destination.

## Engineering resolutions

The coordinator's answers are implementation instructions, not permission gates.
The following decisions are settled; no maintainer answer is requested.

1. **Metadata (Q1): reuse saved data, omit absent fields.** The worker reads the
   existing `ProjectionStore`/`CatalogRow` and index through Library. It publishes
   title, saved author, primary series and sequence, reading state/progress,
   verified local availability and trusted saved-catalog age. Description and
   rating have no field in the saved row (`services/CatalogSource.h:31`); a detail
   URL is not a description. Secondary series/collection memberships are not a
   per-book saved projection. Those fields show the approved not-saved state or
   are omitted; they do not block a whole page. No wire object or plugin identity
   reaches UI. #125's projections carry the same bounded book data, not richer
   per-book metadata.
2. **Page 2 (Q2): use existing paging input.** The two bounded pages use Previous/
   Next logical page buttons (Left/Right) and left/right touch swipes, retaining
   Up/Down for action focus. Previous page on metadata uses the same bounded
   request. The approved inventory links the metadata page; the coordinator
   explicitly resolves its reachability through the kit's paging pattern.
   No additional action is inserted into the five-row More menu.
3. **Transfers (Q3): use Library's existing public flow/job ports.** Details calls
   `readDownloadChoices`, `download`, `bookDownloadStatus`, `connectForDownload`,
   `resumeDownload` and `cancelDownload`, the same ports as `ui/Catalog.cpp`.
   Choices retain the facade's opaque byte ordinal; no wider token is truncated.
   The controller observes the same job ID/sequence, rejects foreign/stale jobs,
   handles known/unknown totals and all typed failures, and never auto-opens.
   Back retires its foreground interest; Cancel/commit can keep a verified copy.
   No transport, task, journal or second DownloadJobs is created by Details.
4. **Status/Undo (Q4): existing F20 engine found; arbitrary-book command absent.**
   `services/Finish.h:34` provides journal admission/Undo requiring an exact
   captured position and scope. This engine is already in the base. #125 has no
   status/Undo/removal Library command. #121 adds saved-queue/settings operations,
   not arbitrary-book status admission. The extra `fix/f20-finish-recovery-parity`
   branch offers a presentation-only `FinishRecoveryRequest` (lifetime/event),
   with default-unavailable Library methods and no concrete override. It cannot
   create a status intent for an arbitrary book. `server/bookorbit/LiveAdapter.h:100`
   explicitly keeps finish delivery off because the native intent/apply port is
   absent; `LiveSync.cpp:201` constructs the sole SyncOwner without a Finish port.
   F36b therefore leaves only the status-dependent rows blocked, without a new
   writer or fabricated position/durable admission.
5. **Removal (Q5): no reusable command/token path found.** No searched Library
   facade has arbitrary-book removal or preview/confirmation tokens. Layout
   Remove deletes widget slots; copy replacement/staging cleanup is not book
   removal. #125's Continue/Book list commands open/browse saved projections;
   they do not expose deletion. The four removal rows remain blocked. No path
   delete or removal Undo is invented.
6. **Native Open (Q6): typed result on the owned route.** Library now publishes a
   cached owner/book/nonreused-sequence result for path resolution. The existing
   `ReaderActivity` optionally reports Opened, Missing or Failed from its actual
   lookup/parser. Existing callers retain their alerts/navigation. Details holds
   its caller until parse success or failure pop; the 11 KiB publisher/catalog scratch is released before parsing, and a failure restores its menu
   orientation and shows the approved recovery surface. Retired/account-changed
   replies are ignored. Host tests cover the real Library publisher and stale
   reports; native scenarios actually open a missing path and an invalid EPUB.

## Search evidence and remaining service gaps

Fetched all remote branches and inspected #117 `7a3e27155`, #125 `3ee7ac3e2`,
#121 `043298057`, all `origin/feat/012-*` / `origin/fix/012-*`, and the older
feature/service branches, including F20/F23/F24/F36/F40/F46. The 137 searched
remote heads and exact matching declarations are preserved in the gallery's
`reuse/branches.json`. Excluded only origin/HEAD and this PR's own new API.
No additional branch supplies a capability used by this change; it remains
stacked on #117. No other PR branch is modified or implicitly claimed integrated.

The concrete Library has **zero download/resume/cancel/connect overrides across
those 137 branches**. #117's flow is a UI controller over default-unavailable
facade methods (`interface/Library.h:85`). `ServerAdapter::downloadSource()`
defaults to null (`services/ServerAdapter.h:73`); LiveAdapter does not override it.
The running F24 `LiveCopies` owns the existing DownloadJobs, but its selection
loop handles only an already bound local edition (`LiveCopies.cpp:153` onward).
Its linker `MatchBindings::replaced` requires an existing retained exact
book/file/edition association (`MatchBindings.cpp:121-147`). F23 requires proven
nonzero book/edition identities before admission (`DownloadJobs.cpp:183`).
There is no first-acquisition resolver/linker in any searched branch to expose
as a thin facade call. Reusing F24 without that capability would invent identity
and first-file linking. The download-dependent rows remain blocked on that
specific missing producer, while their presentation now uses the shared ports.
This is a code-evidenced service gap, not an unanswered UX question.

Remaining row groups on each profile:

- Download-dependent: remote/offline-remote primary acquisition, full menu,
  consent, files, progress/unknown/cancel, transfer errors, ready and missing-file
  download recovery. Missing-file detection itself is implemented.
- F20: status, status-error, Undo-stale and the status portion of the full menu.
- Removal: remove, remove-blocked, remove-error and removed/full-menu removal.

The paired ledger separately records visual parity and concrete capability.
`detail-back` renders the actual restored Library, not the illustrative return
summary; it is counted as a visual difference despite passing page/book focus.

## Verification

Complete documented command, including unfiltered CTest, all three canonical
boundary guards, all three native scenarios and measured element audits, and
all three physical builds/reserve gates:

```sh
uv run --with pillow --with fonttools --with playwright --with pyyaml python tools/ci/f36b.py \
  --jobs 4 --mockup /absolute/path/to/exported/f36b-detail.html \
  --pio-core /absolute/path/to/native-core \
  --firmware-root /absolute/path/to/clean-identical-head-checkout \
  --firmware-core /absolute/path/to/firmware-core \
  --out /absolute/path/to/evidence
```

Initialize the pinned SDK/microlink submodules and install CMake/CTest,
PlatformIO and Playwright's Chromium first. The optional physical checkout must
be clean at the identical head; it reuses warm build outputs while separating
physical/native generated fonts. Omit the two firmware options for sequential
builds in one checkout. No device access is performed. Exact commands, working
directories and exit codes are retained in `results.json`.

`detail_spec.py` extracts source CSS boxes, complete word ink/density and curved
edge profiles independently from browser specimens. `detail_elements.py` measures
unaltered native PGM pixels inside simulator traces: copy/order, line counts,
ink origins (4px limit), complete-word density (0.8 floor), hinted small-text
weight roles, control counts/fills/curves, focus stroke/gap and header/footer
rules/cover bounds. X3 permits only the specified proportional reflow. Negative
host tests reject missing controls/word evidence, 6px offsets, moved rules and
insufficient weight. No boundary checker, rejection fixture, exemption, skip,
reserve threshold or existing assertion is weakened.

The first measured run found low book-line baselines, weak action words and
rounded edge chords outside tolerance. Corrections are scoped to Details: move
the two book-line roles up 2px, use the existing kit stroke reinforcement for
Retry/file-choice/cancel/keep labels, and calibrate the integer action radius to
23px. A reference-crop regression additionally prevents prior-line descenders
from contaminating another element’s ink box. Other screen callers keep their default roles, weights and radii.

## Resources and hardware follow-up

Details owns one bounded controller and worker projection. Public cached reads
return values at most 256 bytes with a revision bracket. The worker reuses its
catalog scratch; text/choice buffers live in the foreground allocation, not a
render stack frame. The native route uses one fallible Activity allocation.
No second framebuffer, paint-time I/O, per-poll allocation or new job owner is
introduced. S3 retains one 3,072-byte cover cache; X3 has none. Simulator geometry
and word traces are compiled out of physical firmware.

The original head cost **19,040 X3 app bytes** against the exact #117 binary
(6,410,816 versus 6,391,776). Its largest direct symbols were render 2,422 B,
activity loop 1,050 B, coherent projection poll 878 B and scaled book-line text
590 B. English data/key/offset growth was 5,452 B; making existing Series
navigation reachable linked 964 B. Link/LTO/alignment changes account for the
remaining net delta; symbol deltas are not an additive substitute for actual
binary measurements. Final-head actual binary/map/static-RAM deltas and sorted
symbol receipts accompany the gallery. No features are cut to make reserve.
If X3 falls below the required floor, the command stops and reports the number.
Physical heap/PSRAM/largest-block/task-watermark evidence remains unavailable.

Maintainer hardware follow-up (not performed): on Pro touch and Classic/X3
buttons, Library → Details offline, page metadata in both directions, open a
verified local book at its saved position, exercise missing/invalid-file
recovery, and Back to the same list page/book focus. After the missing service
producers land, exercise download/status/removal paths and late replies. No
EPUB cache reset is needed. No device, serial, adb, release, tag or merge is used.
