# F36b Book details integration

Book details is stacked on `feat/012-library-producers` (#136), whose base remains #117 (`fix/012-library-series-parity`). F20 was already present in #117; #121 is not needed to obtain its journal. PR #135 is used only in an explicit local firmware measurement merge and is absent from both PR branches.

The page uses Library's first-acquisition worker and typed connection, authentication, capacity, verification, linking and cancellation results. The same public job handle is retained across resume. Completed copies resolve through the durable match receipt before native Open.

Status actions translate to `Library::bookStatus`, with exact foreground/operation correlation. F20 admits the actual native position before status; local admission precedes native completion, and the single worker remains held while Undo is offered. Leaving Details releases the hold. Undo is offered only when the prior status can be restored through the platform writer. Stale Undo is rejected before journal cancellation. Saved native statistics and all other sidecars remain intact.

Removal actions translate to `Library::bookRemoval`. Preview and confirmation revalidate an opaque token against exact closed bytes, open readers, the active worker and `.tmp`/`.bak` replacement siblings. The payload-only transaction retains native sidecars. The service provides Undo for the held copy; the approved F36b Removed screen remains unchanged. Leaving that screen schedules release of the held payload. Both operations have restart recovery and never overwrite a newer destination.

The rebase preserves typed Missing/Failed native-open results and first-acquisition resolution. Foreground status, catalog-choice and detail codec buffers retire before native EPUB parsing.

## Verification

Retain a baseline with the previous three simulator programs before rebuilding. `tools/ci/capture_regression.py --out /absolute/path/to/baseline` runs 32 retained presentation drivers per profile, saves raw PGM hashes and keeps existing reports. The baseline programs for this run match the prior #134 gallery manifests at `d511e99f2`.

Complete command, including unfiltered CTest, all three canonical guards, three simulator builds, strict measured text/geometry/ink audits, retained raw-frame comparison, and three physical builds with the original reserve floor:

```sh
uv run --with pillow --with fonttools --with playwright --with pyyaml python tools/ci/f36b.py \
  --jobs 4 \
  --mockup /Users/temporalis/booksync-review/captures/all/f36b/source-mockup.html \
  --pio-core /Users/temporalis/booksync-review/fix117-native-core \
  --firmware-root /absolute/path/to/local-trim-measurement \
  --firmware-core /Users/temporalis/booksync-review/library-producers-trim-core \
  --firmware-overlay df55345dfa98763141b2742d81d252a84f7a298e \
  --outside-baseline /Users/temporalis/booksync-review/library-producers-evidence/outside-detail/before \
  --out /absolute/path/to/final-evidence
```

The source and firmware checkouts must be clean. The firmware checkout must be the direct two-parent local merge of this exact source head (first parent) and the explicit #135 trim commit (second parent). The command records both heads. Neither PR branch contains that merge. An additional clean identical-head checkout measures all three profiles without the trim; its actual reserve failures are reported separately, without lowering the floor.

No boundary rejection fixture, exemption or measured audit threshold changes. The approved Removed screen has no additional Undo control; the reusable Library removal API supports Undo during its held-payload lifetime.

Maintainer hardware follow-up (not performed): on X3/Classic buttons and Pro touch, Details → consent → download; cancel and retry verification/link failures; mark a noncurrent book read and Undo; change native stats before Undo and confirm the stale result; attempt removal with the exact book open and during replacement; remove a closed copy, retain its bookmarks/progress and verify payload reclamation on leaving Details. Native caches need no reset. No devices, releases, tags or PR merges are used.
