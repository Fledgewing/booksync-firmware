# Library producers for F36b

This increment starts P1 on #117 `fix/012-library-series-parity` at
`7a3e27155`. It does not include #121: the F20 engine already exists in this
base, and P2 has not started. P2 and P3 must not be represented as completed.
A separate detached composition with #134 `d511e99f2` measures the reserve
before either producer or the Details integration proceeds. No PR is merged.

## Ownership and reuse

- `services/Acquisition.{h,cpp}` owns the main-loop intent, nonreused public job
  handle, owner/epoch validation, cancellation flag and bounded try-lock worker
  mailbox. Neither drawing nor a cached read performs transport or file work.
- `services/Library.cpp` supplies the existing file-choice/download/connect/
  resume/cancel facade operations. Choices are saved manifest ordinals, not
  paths or server IDs. Work is queued outside paint. Native Open can resolve a
  completed local receipt offline through the neutral adapter.
- `system/LibrarySync.cpp` dispatches through the existing single network worker
  and admission lease. It joins before adopting worker results. This is the
  same owner used by sync, not another transfer task or journal.
- `ServerAdapter::acquire` and `resolveCopy` are private neutral Library ports.
  The plugin validates the selected login and persisted scope, resolves the
  exact saved file/version/proof and supplies transport only inside
  `server/bookorbit/`. No service or UI names a backend or calls its protocol.
- `LiveCopies` reuses its existing `CopyJobs`/`DownloadJobs`, space gate,
  full SHA-256 and companion-proof verification, cancellation and file
  publication. First acquisition extends `MatchBindings`' existing receipt,
  source authority and prepared native binding. It rejects conflicting prior
  associations and never claims a remote lifecycle acknowledgement.

All new allocations are cold, checked `makeUniqueNoThrow` workspaces exceeding
small task-stack budgets. The Library choice workspace is bounded at 12 KiB,
retained once per Home lifetime. The plugin reuses CopyPass's row/codec scratch;
its optional verifier/projection/binding workspaces are released before join.
No second framebuffer or paint-time allocation is introduced. Static RAM and
firmware size do not establish physical heap or stack watermarks.

## Tests

`test/host/acquisition` compiles the actual service and plugin producers.
Coverage includes explicit consent, connection failure, exact saved selection,
foreign owner/scope, stable public handles before admission, auth failure,
space failure, wrong edition/digest, verified first linking, offline restart,
link retry without another body request, explicit cancellation/restart, a
cancel/completion race, and unknown transfer totals followed by an observed
verified final size. `native_evidence/MatchBindingsTest.cpp` covers first
receipts and conflicting associations. `device_index/IndexTest.cpp` exercises
real facade choice/dispatch/status/resume/cancel and retired-owner rejection.
The isolated contract guard also compiles every existing acquisition facade
operation with the copied public tree and checks unavailable offline defaults.

Shared Library host targets inherit the same existing native seams as Index,
using the fixes already present on #134. No checker, rejection fixture,
allowlist exemption, reserve floor or existing assertion is changed.

## Complete service command

Run from this firmware checkout with pinned submodules, CMake/CTest,
PlatformIO, Python and the existing host dependencies installed. Choose a
separate output directory; build profiles sequentially. The reserve check
stops immediately on a failing X3 image and must not be bypassed.

```sh
set -euo pipefail
out="$HOME/booksync-review/library-producers-evidence"
mkdir -p "$out"
cmake -S test -B build/host 2>&1 | tee "$out/host-configure.log"
cmake --build build/host -j 4 2>&1 | tee "$out/host-build.log"
ctest --test-dir build/host --output-on-failure -j 4 2>&1 | tee "$out/host-ctest.log"
python3 tools/test/test-ui-boundary.py 2>&1 | tee "$out/ui-boundary.log"
python3 tools/test/test-server-boundary.py 2>&1 | tee "$out/server-boundary.log"
python3 tools/test/test-library-contract.py 2>&1 | tee "$out/library-contract.log"
for profile in default x4-pro x4-classic; do
  pio run -e "$profile" -j 4 2>&1 | tee "$out/$profile.log"
  python3 tools/ci/size_report.py --environment "$profile" \
    --bin ".pio/build/$profile/firmware.bin" --log "$out/$profile.log" \
    --out "$out/$profile"
done
```

For F36b's full gallery, use the documented `tools/ci/f36b.py` command on its
rebased head. Its strict measured audit and outside-F36b image identity checks
remain required; producer unit tests do not establish gallery acceptance.

## Hardware follow-up

No device work is performed. After reserve and integration gates pass, the
maintainer should test Library → remote book → explicit consent → selected
EPUB → verified ready → native Open on X3, Classic buttons and Pro touch.
Exercise Wi-Fi/auth failure, insufficient space, digest/edition mismatch,
card write failure while linking, retry without downloading the body again,
Cancel/commit races, Back without late navigation, restart/offline Open and
account A → B → A. Verify existing progress/bookmark/annotation sidecars remain
unchanged. No EPUB cache reset is needed for acquisition itself.

## Reserve stop and actual results

The detached measurement composition is `25adb57c1741057ab07bd51cadad99639f6cf6c8`:
#134 `d511e99f2` plus producer source `71ed244f9`. Its conflicts were resolved
only in the measurement worktree, retaining both sides' implementations. This
is not a clean rebase and does not update #134.

| X3 image | App bytes | Free slot bytes | Static RAM |
| --- | ---: | ---: | ---: |
| #134 baseline | 6,415,376 | 138,224 | 93,852 |
| #134 + P1 core | 6,425,184 | **128,416** | 94,684 |

P1 costs **9,808 app bytes** in the F36b link context and **832 static RAM bytes**.
The combined image is **2,656 bytes below the 131,072-byte reserve floor**.
This is actual `.bin` length, not ELF section size or an additive symbol estimate.
The image SHA-256 is
`d0d6f8ffb04ffe03d32e5f1fd965ac8857fe0b7f44cb78244d0d765b466e7b16`.

Implementation stopped at this gate as requested. P2 and P3 have no code, tests
or measured cost yet. #121 was not merged. Pro/Classic builds, all F36b wiring,
new gallery captures, strict measured audit and outside-F36b byte-identity
verification were not performed. No feature was cut and #135 was not silently
integrated. #134 remains at `d511e99f2`; its historical **15 MATCH / 3 DIFFER /
72 BLOCKED** counts are unchanged, not new acceptance evidence.

P1 is a service core, not a claim that every F36b transfer row is unblocked.
Remaining integration includes Details' typed connection/auth error handling,
ready-file projection, recovered-job adoption across relaunch, and missing-copy
reacquisition using its retained canonical identity. Conflicting prior bindings
currently fail closed. Those cases must be finished and tested after reserve is
restored; the current download core does not establish their acceptance.

The producer host suite passed **5,011 CTest entries, zero failures, 11 existing
skips**, including 20 new cases. The three canonical guards pass; the UI guard's
22 unchanged rejection cases pass. The final test-only correction checks that
an unknown transfer total becomes the observed actual length after verified
EOF, without inventing a percentage while transferring. Production inputs are
identical to the measured source commit. The complete service command above
remains the reproducible target; full three-profile/gallery acceptance is
explicitly incomplete because of the reserve stop.

Local evidence is under `~/booksync-review/library-producers-evidence/`:
`result.json`, final host/guard logs, `f36b-default/size.json`, actual image,
ELF and map. The standalone early preflight under `preflight/` predates the
final source and must not be used as its size claim.

## Continued implementation with the approved trim measurement

PR #135 is included only in a detached measurement composition, never in this branch. The completed P1 composition leaves 179,456 bytes free on X3; adding P2 leaves 161,376 (18,080 bytes). The original 131,072-byte reserve remains enforced.

P2 lives in `services/BookStatus` behind `Library::bookStatus` / `bookStatusResult`. The neutral `BookStatusSource` resolves opaque proof in the plugin; the Library service admits the existing F20 journal before native application. Real native positions use the existing XML locator and precede status. Remote-only books explicitly record absence of native position (F20 v2), without fabricating an edition or progress. Held Undo gates the sole worker; release and stale foreground checks remain local. The plugin delegates guarded status delivery to `LifecycleFinish` / `PhaseHttp`, including Want to read. Unsupported Rereading remains refused. Native completion uses `BookReadingStats::saveCompletion`, preserving native sidecars and detecting later native saves.

Validation: full CTest 5,027 tests, zero failures, 11 existing skips; all three canonical guards pass. Additional plugin coverage exercises native completion, exact position ordering, sidecars, native ABA, and authentication failure with retained retryable intent.

Hardware follow-up (not performed): choose a noncurrent book in Details, save a reading status, Undo before leaving, then repeat after a native reader save. Verify original progress and bookmarks remain, and stale Undo cannot overwrite the newer save. No cache reset is required. P3 and F36b wiring remain pending.

P3 now lives in `services/BookRemoval`, exposed as `Library::bookRemoval` / `bookRemovalResult`. Preview publishes a fresh owner/book/foreground token; confirmation revalidates the exact closed file and its reserved replacement siblings. The plugin supplies only a retained local-copy claim through the neutral `ServerAdapter` interface. The existing full-file SHA-256 verifier and F06 parent barriers protect payload-only moves, while F07 records admission before mutation. Undo restores the exact held payload to an empty original path, and release reclaims it. Sidecars remain at their original paths. Recovery validates receipts and source bytes and issues a fresh foreground token. Tests include every removal transaction power-cut checkpoint, stale foreground/account tokens, changed/replacing/open files, read-only storage, sidecar retention and cached facade publication.

The P3 pre-integration X3 composition currently leaves 155,120 bytes with #135 (6,256 bytes beyond P2). Final measurements and F36b wiring follow.
