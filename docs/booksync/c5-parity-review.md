# C5 strict visual review after #130 (12-01)

**12 matches / 0 differs / 0 blocked**, twelve rows reviewed on Pro, X3 and Classic. This receipt supersedes the earlier audit using font-only exemptions. The current coordinator acceptance includes the 12-01 annotation and stacked-build rules.

Evidence: `/Users/temporalis/booksync-review/captures/all/pr122/index.html`. Image-bound judgments are in `reviews.json`; full row-specific notes and acceptance snapshot are under `validation/`. Three review sheets contain all 36 device pairs. No unreviewed row or uncertain difference is counted as a match.

## Sources and implementation

- Tested firmware/native code: `59cbe9dacfdd3030a404eb2fc7c3e05a65223f39`.
- Unmerged #130 stack: `66b2b15dcc889a4f73797e6f53083b0a6a2a9642`.
- PR #129 tool: `ab56eca3f75e9fea8970969e069369e2350bcf36`, actual path `tools/parity/`.
- Orbify mockup source: `docs/design/booksync-firmware/mockups.html` at `c8c514c5feb7a77d5e68748cb1677024d670465d`; blob `4ddbc28a75f91084af18c7addcf9b5ad9f589285` equals the current checked-out file.
- Before: actual #130 Home baseline, because that base does not contain C5 routes. No before-state screen is fabricated.

Recovery now calls the shared action painter, retaining #130’s shared Classic stroke/focus geometry and shared header code. The shared presentation/style/button implementations are unchanged from #130. The recovery-service prerequisites remain included because #130 does not contain #116. Later commits change only boundary inventory, host-test tooling and documentation; application/library sources and assets are unchanged.

The inherited font-subset inputs and value-only style header are classified in the boundary inventory. The isolated UI contract admits only that shared style header; private components remain rejected, with an explicit regression check and isolated compile/link. No shared UI implementation is overridden to fix the checker.

## Every row

| Row | Result | Body lines: source = native, Pro/Classic |
| --- | --- | --- |
| crash-summary | matches | 2 |
| crash-empty | matches | 2 |
| diagnostics | matches | 2 |
| export-confirm | matches | 3 |
| export-progress | matches | 1 |
| export-done | matches | 2 |
| export-failed | matches | 2 |
| recovery-start | matches | 3 |
| report-clear | matches | 2 |
| first-run | matches | 2 |
| upgrade-news | matches | 2 |
| recovery-active | matches | 2 |

All titles remain one line. Content, sample values, order, controls, initial focus and legibility match; no clipping, omitted controls or lost copy was found. Original-pixel checks additionally cover Classic first-run focus, X3 summary and Pro basic-start wrapping.

Applied the coordinator exemptions: shared font faces/glyph shapes, proportional X3 528×792 reflow, thin-rule/panel tone treatment and offsets no greater than 4px. Back y=9 versus source y=7 is within the offset allowance. Thin row-rule native gray versus CSS gray is accepted. Pro/Classic body line counts are explicitly checked, not excused as font differences. Native images are not scaled, cropped to hide differences, or given a capture-only palette.

Annotations and APPROVED stamps are outside device content. Shared controls are judged in the actual #130-stacked build. These twelve recovery rows need no additional feature branch beyond the included service and #130 stack.

## Remaining differing rows

| Row | Cause |
| --- | --- |
| None | No non-exempt visible difference found. |

See [the implementation receipt](c5-recovery.md) for focused tests, three firmware builds, reserve/frame gates, Storage behavior and the hardware follow-up. No devices, merges, releases or other PR-branch edits were performed.
