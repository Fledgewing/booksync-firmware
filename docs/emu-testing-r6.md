# 0.12 r6 emulator fix round

## Missing first-publication authorities

`FilePublish::validateCurrent` attempted to open an absent current file and logged
an I/O error. The upgrade's first probes are `/.booksync/import/state-0` and
`state-10`; the first sync probes its new `/.booksync/scope-<lookup>.authority`.
Absence now returns false before opening. Existing corrupt/unreadable currents
still fail validation, and no backup is substituted.

Regression: `FilePublish.MissingCurrentIsNotOpenedAndNeverBorrowsBackup`; all
14 FilePublish tests pass. The rebuilt Pro copied signed-state boot probe passes
with no publication-open errors (117,796 B internal minimum / 77,812 B largest).
Evidence: `20261205-014723-21162/x4pro/probe/` under the existing capture root.
This boot check is not yet proof of retained connectivity or complete refresh.

Human hardware check after the complete emulator gate: app-only upgrade a
synthetic paired reader; expect import restored and no publication-open errors.
No cache reset is required.
