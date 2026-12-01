# C5 strict visual and font-weight review

**12 matches / 0 differs / 0 blocked** across twelve rows on Pro, X3 and Classic. This review applies the updated 12-01 acceptance: font **weight is a difference**; only face/glyph shape is exempt. Annotations are outside screen content, and shared screens are judged in the actual stack.

Evidence: `/Users/temporalis/booksync-review/captures/all/pr122/index.html`. Every image-bound verdict is in `reviews.json`; `validation/visual-review.md` gives row-specific notes. Three review sheets show all 36 pairs. No uncertain or unreviewed row is counted as a match.

## Source and shared code

- Tested firmware/native source: `d6429a89bb9085750022d4a83a62f3eb5bff5009`.
- Unmerged #130 stack: `e77f6b391ef2704ff6dd65a63570fd94505c23a0`.
- PR #129 tool: `ab56eca3f75e9fea8970969e069369e2350bcf36`, actual path `tools/parity/`.
- Mockup: Orbify `docs/design/booksync-firmware/mockups.html`, pinned at `c8c514c5feb7a77d5e68748cb1677024d670465d`; blob `4ddbc28a75f91084af18c7addcf9b5ad9f589285` equals the current source.
- Before: freshly built exact #130 Home baseline; that base has no C5 route. No before-state screen is fabricated.

Shared components, font assets and font IDs are identical to #130. Recovery uses the shared row/action painters; no local weight override exists. Summary, diagnostics and upgrade-news inherit Bold 700 row titles, including X3 prefixes, while trailing values remain Regular 400. The font inventory classifies the inherited renamed/new assets without changing typography. The #116 service prerequisite remains included because #130 does not contain it. Later documentation-only commits leave application/library sources and assets unchanged.

## Weight evidence

- `validation/mockup-weights.json`: computed CSS roles and body line counts for every one of the 36 device frames.
- `validation/native-role-assets.json`: actual font-source OS/2 weights for eighteen C5 role assets; 700 bold and 400 regular.
- Fresh shared-kit runs on all three profiles verify role selection, registered glyphs and painted row/action pixels (B ink: row 85, action 73). Geometry and focus checks also pass.
- Actual C5 frames were reviewed for every heading, eyebrow, label, value and action. Boldness is not waived as a face difference. These twelve screens contain no widget-specific 600 or Word-term roles.

## Every row

| Row | Result | Body lines: source = native, Pro/Classic | Weight check on all profiles |
| --- | --- | --- | --- |
| crash-summary | matches | 2 | Rows 700, values 400; heading/eyebrow/actions 700; body/footer 400. |
| crash-empty | matches | 2 | heading/eyebrow/actions 700; body/footer 400. |
| diagnostics | matches | 2 | Rows 700, values 400; heading/eyebrow/actions 700; body/footer 400. |
| export-confirm | matches | 3 | heading/eyebrow/actions 700; body/footer 400. |
| export-progress | matches | 1 | heading/eyebrow/actions 700; body/footer 400. |
| export-done | matches | 2 | heading/eyebrow/actions 700; body/footer 400. |
| export-failed | matches | 2 | heading/eyebrow/actions 700; body/footer 400. |
| recovery-start | matches | 3 | heading/eyebrow/actions 700; body/footer 400. |
| report-clear | matches | 2 | heading/eyebrow/actions 700; body/footer 400. |
| first-run | matches | 2 | heading/eyebrow/actions 700; body/footer 400. |
| upgrade-news | matches | 2 | Rows 700, values 400; heading/eyebrow/actions 700; body/footer 400. |
| recovery-active | matches | 2 | heading/eyebrow/actions 700; body/footer 400. |

All titles remain one line. Content, sample values, order, controls, initial focus and legibility match. No clipping, omitted controls or lost copy was found. Full-size checks additionally cover X3 summary, Classic diagnostics and Pro upgrade-news.

Applied only the coordinator allowances: face/glyph shape, proportional X3 528×792 reflow, thin-rule/panel tone treatment and offsets up to 4px. Native images retain their actual dimensions and palette. Pro/Classic body line counts and all font weights are explicitly judged.

## Remaining differing rows

| Row | Cause |
| --- | --- |
| None | No non-exempt difference found. |

See [the implementation receipt](c5-recovery.md) for focused tests, all three firmware builds, reserve/frame gates, Storage behavior and the hardware follow-up. No devices, merges, releases or other PR-branch edits were performed.
