# Library producers for Book details

PR #136 (`feat/012-library-producers`) is stacked on #117's `fix/012-library-series-parity` (`7a3e27155`). The existing F20 journal is already in that base; #121's saved-settings branch is not required. PR #134 is rebased onto this producer branch. PR #135 (`df55345dfa98763141b2742d81d252a84f7a298e`) is merged only into a separate local measurement checkout, never into either PR branch.

## Ownership and reuse

- P1: `services/Acquisition` owns first-download admission, nonreused public handles and cached publications behind Library. The plugin's `LiveCopies` resolves a saved catalog selection through the neutral `ServerAdapter`, then reuses `CopyJobs` / `DownloadJobs`, the existing verifier and durable match linking. Exact selections, account epochs and recovered job handles are checked; link retry retains verified bytes and avoids a second body download. Independent Book authority is shared with status-first books. Completed copies resolve offline before native Open.
- P2: `services/BookStatus` owns arbitrary-book F20 admission, held/released Undo and stale foreground checks. The neutral `BookStatusSource` supplies opaque binding evidence. The plugin uses the actual closed native position and established XML locator, guarded `LifecycleFinish` / `PhaseHttp` status delivery, and `BookReadingStats::saveCompletion` for native completion. Position precedes status; journal admission precedes native application. Remote-only books explicitly record absence of native position, without fabricating an edition or progress. Native version receipts reject stale Undo before cancellation. Want to read is writable; the platform's existing Rereading-write refusal remains intact.
- P3: `services/BookRemoval` owns confirmation tokens and the payload-only transaction behind Library. Preview and confirmation verify exact closed bytes, open or pending readers, active storage admission, `.tmp`/`.bak` siblings, and the copy coordinator's retained path reservation, including paused jobs and failed recovery. The plugin supplies only a retained local-copy claim through the neutral interface. The existing full-file SHA-256 verifier, F07 journal and F06 directory barriers protect removal, restart recovery, Undo and release. Native sidecars keep their exact paths. Undo restores into an empty destination; release reclaims only the exact held payload. The existing directory-barrier path bound is enforced before moving bytes.

Backend identifiers and protocol calls remain inside the plugin. No second transfer task, sync owner, transport or journal format replaces the existing mechanisms. The optional foreground workspaces use fallible allocation because catalog, codec and receipt frames exceed embedded task stacks. They retire before native reader parsing.

## Verification

Canonical commands (unfiltered CTest and all three guards):

```sh
cmake -S test -B build/host
cmake --build build/host -j 4
ctest --test-dir build/host --output-on-failure -j 4
python3 tools/test/test-ui-boundary.py
python3 tools/test/test-server-boundary.py
python3 tools/test/test-library-contract.py
```

Producer tests cover consent and connection failure, authentication, space, verification, link failure/retry/recovery, cancellation, actual position-before-status, native completion and sidecars, held/released Undo, stale account/foreground/native versions, removal blocking/errors, newer destination refusal, payload release and every removal transaction power-cut checkpoint. Facade tests prove queued admission and cached getters without paint I/O. Positive offline-boot checks require configured capabilities while retaining the no-implicit-work checks. Rejection fixtures and `boundary.py` are unchanged; new production inputs have exact inventory includes and rationale.

The integrated three-profile command and strict measured gallery audit are documented in #134's `docs/booksync/f36b-detail.md`. The firmware measurement checkout is a clean direct merge of that source head and the explicit #135 commit. The runner records both heads and keeps the 131,072-byte reserve floor. A second clean identical-head checkout measures all three profiles without the trim. Actual results and heads are recorded in the draft PRs and the external evidence directory.

Intermediate X3 measurements with Details and #135: completed P1 leaves 179,456 bytes; P2 leaves 161,376 (18,080 bytes added); the P3 pre-wiring composition leaves 155,120 (6,256 bytes added). These stage measurements precede final capability, retained-copy protection and Details wiring. Final combined costs are reported separately.

## Hardware follow-up

Not performed. On X3/Classic buttons and Pro touch, exercise Details consent, first download, cancellation and verification/link retry; mark a noncurrent book read and Undo before leaving; save newer native statistics before Undo and verify stale rejection; block removal of the exact open book or a reserved replacement path; remove a closed copy and retain progress/bookmarks, then exercise API Undo and payload reclamation on leaving Details. No native cache reset is required. No device access, release, tag or PR merge is used.
