# C2 review on the updated #130 stack

PR #121 is stacked on unmerged #130 at
`66b2b15dcc889a4f73797e6f53083b0a6a2a9642`. This review supersedes the
previous font-only verdict. The coordinator's `~/booksync-review/acceptance.md`,
including its December 1 additions, governs this review: font faces/glyphs,
proportional X3 reflow, thin-rule/native-gray rendering and offsets up to four
pixels are exempt. Mockup approval stamps and specimen annotations are not
screen content. Cross-PR screens require their stacked owners; these nine rows
are C2-owned.

**9 matches / 0 differs / 0 blocked**, across all 27 native profile views.
Every row was visually compared on Pro, X3 and Classic. No remaining differing
row or maintainer decision was identified. This is simulator acceptance under
those rules, not physical-panel acceptance.

## Header and shared-code integration

The rebase preserves #130's subset font assets and shared ActionKind stroke,
focus gap and radius calculations. C2's interim Specimen enum/call signatures
remain compatible but delegate to the shared calculations. C2's actual-panel
capture and gray replay remain intact; no new framebuffer or runtime allocation.

`SavedChangesScreen.cpp` uses the same shared header in every scene. All nine
states now have regression checks for the complete Back label's measured ink
width and actual presented-panel ink, in addition to live Back navigation. An
arrow alone cannot satisfy the label-width check.

The independent written queue-full finding is not reproduced by its PNGs:
direct inspection of its Pro and X3 after images shows the complete `‹ Back`
capsule. Fresh C2 captures confirm the complete control on all three profiles.
The evidence discrepancy and original image hashes are recorded in
`validation/back-control-review.md`; no other PR's evidence was edited and no
speculative layout change was made.

The stack also inventories #130's new font-subset inputs and shared style
header. Product UI receives only the exact pure constexpr outline header in its
isolated compile environment. Private component/service headers remain rejected;
the focused regression checks prove that distinction.

## Row audit

Every row has the complete visible header Back control and correct footer.
Primary/initial focus is preserved on all three profiles. Body line counts match
on Pro/Classic; X3's wider real viewport reflows proportionally without lost copy.

| Row | Verdict | Checked content and controls |
| --- | --- | --- |
| queue-status | matches | 18 waiting, 2 needing review; Sync now / Review; native gray rules |
| queue-near | matches | Nearly-full warning; Connect / Back |
| queue-full | matches | One-line Pro/Classic title, two-line body; View recovery / Use saved books; full header Back |
| queue-reconcile | matches | Live admitted-worker Checking state; single Back action |
| queue-recovered | matches | Journal-confirmed recovery, 2 waiting; Done |
| downgrade | matches | Two-line Pro/Classic warning; Stay here / View recovery |
| reset-confirm | matches | Three-line Pro/Classic preservation copy; Keep settings / Reset settings; safe first focus |
| reset-failed | matches | Actual staging failure, previous settings unchanged; Try again / Cancel |
| reset-done | matches | Confirmed defaults and kept-data copy; Done |

The atomic settings-only reset contract remains unchanged: only BookSync Home
layout/widgets/options and reminders reset. Native preferences, PIN, reading
files, original upgrade records, unsent changes, sign-ins, Wi-Fi and pairing are
preserved. No UI code calls an external backend directly.

## Evidence and focused validation

Gallery: `~/booksync-review/captures/all/pr121/index.html`.
Unmodified #129 tool: `ab56eca3f75e9fea8970969e069369e2350bcf36`, in its own
worktree. Mockups: Orbify `c8c514c5feb7a77d5e68748cb1677024d670465d`,
`docs/design/booksync-firmware/mockups.html`. Exact #130 before images are
explicitly labeled Home baselines because that base lacks the C2 routes.

Gallery source: `da661f65959403da6e86764eb51b7965fea758ce`. Firmware builds use
`63ca4000c`; subsequent commits change only boundary inventory/tests and this
report, with no production source/configuration difference. The final report
commit does not regenerate or misattribute the captured binaries. Raw PGM,
lossless PNG, program/scenario hashes, runner receipts, nine comparison sheets,
63 verified mapped image references and nine hash-bound reviews remain outside
the repository. The previous gallery is archived at `pr121-before-66b2/`.

Focused validation:

- 30 host cases: shared action geometry, SavedChanges/controller and atomic
  SettingsGeneration reset failure/recovery.
- UI/server boundaries; 23 rejection fixtures, isolated UI compile/link and two
  offline boots. No general private-header access was granted.
- Three simulator builds and shared-kit runners: six component renders, eight
  frames and 57 measured text runs each; no overflow or overlap.
- Three live nine-state C2 runners: journal/service/owner, full Back label and
  navigation, gray/focus pixel checks, real reset failure, unchanged settings,
  Cancel/retry and protected-data preservation.
- Seven focused tests for the unmodified gallery tool.

| Firmware | Image bytes | Free app-slot bytes | Above reserve bytes | Static RAM bytes | Reserve/map/frame gates |
| --- | ---: | ---: | ---: | ---: | --- |
| `default` | 6,394,512 | 159,088 | 28,016 | 93,580 | PASS |
| `x4-pro` | 6,291,104 | 262,496 | 131,424 | 155,072 | PASS |
| `x4-classic` | 6,005,056 | 548,544 | 417,472 | 151,360 | PASS |

The reserve floor remains 131,072 bytes; no budgets were relaxed. Static RAM and
compiler frames are not runtime heap or stack measurements. Exact build inputs,
binary hashes, map/retired-writer and frame reports are in `validation/firmware/`.

Maintainer hardware follow-up only: Pro/Classic/X3 Settings → Saved changes;
check full Back label and navigation, gray contrast, focus, sync cancellation and
full-queue saved-book reading. Reset BookSync settings: Keep/Cancel preserve
values; a real storage failure leaves settings unchanged; retry/reboot retains
confirmed defaults and protected data. No cache reset is needed. No devices,
flashing, releases, upstream PR/issues/comments, Orbify pin changes or merges
were used.
