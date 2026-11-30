# F20 finish recovery parity

Base: `06e66e2fd`. Before implementation all nine variants are missing. No recovery UI exists; the renderer entry is missing. The existing worker-only service is `src/booksync/services/Finish.cpp`; its service is reused unchanged.

## Prior work audit

Checked local `feat/*` and `checkpoint/*` branches and all 120 available PRs with `gh pr list -R Fledgewing/booksync-firmware --state all --limit 120`. `feat/f20-finish-journal`, merged [#47](https://github.com/Fledgewing/booksync-firmware/pull/47), supplies durable intent/Undo only. No unmerged F20 presentation found. Shared presentation kit from merged #77/#81 is reused.

## Gap table

| Mockup state / device | Before firmware drawing | Verdict before | X4 Pro / X3 notes |
|---|---|---|---|
| result-unknown / X4 Pro | missing | missing | Pro: outlined touch actions; X3: numbered square text actions, Back initially focused. |
| result-unknown / X4 Classic | missing | missing | Pro: outlined touch actions; X3: numbered square text actions, Back initially focused. |
| result-unknown / X3 | missing | missing | Pro: outlined touch actions; X3: numbered square text actions, Back initially focused. |
| undo-pending / X4 Pro | missing | missing | Pro: outlined touch actions; X3: numbered square text actions, Back initially focused. |
| undo-pending / X4 Classic | missing | missing | Pro: outlined touch actions; X3: numbered square text actions, Back initially focused. |
| undo-pending / X3 | missing | missing | Pro: outlined touch actions; X3: numbered square text actions, Back initially focused. |
| previous-unknown / X4 Pro | missing | missing | Pro: outlined touch actions; X3: numbered square text actions, Back initially focused. |
| previous-unknown / X4 Classic | missing | missing | Pro: outlined touch actions; X3: numbered square text actions, Back initially focused. |
| previous-unknown / X3 | missing | missing | Pro: outlined touch actions; X3: numbered square text actions, Back initially focused. |

## Exposure and approval

The supplied gallery labels these states NEEDS APPROVAL. Keep physical navigation dormant pending maintainer capture approval and F46 reader integration. The existing SIMULATOR gate permits review without device activation. No finish capability exists in the current Library interface; do not claim one does. Back must retain the parent reading position, and paint must not perform network or storage work.

Captures: outside this repo at `/private/tmp/claude-501/-Users-temporalis/c9178628-fdf5-46d3-a4c3-904de2daad4d/scratchpad/fx/X4-012-UI/captures/par-F20`. Before images will explicitly identify the missing state; a real recovery-screen before capture is impossible because no such screen existed.
