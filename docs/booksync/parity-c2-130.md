# C2 acceptance on the native small-text stack

PR #121 is stacked on unmerged #130 at
`b09a6e2f8f94dcfca86260a100d81e126968fbf0`. This review supersedes the
previous typography-stack report and enforces the new December 1 rule:
**font weight is a difference; only face/glyph shape is exempt**.
The coordinator's remaining exemptions and annotation/cross-PR rules in
`~/booksync-review/acceptance.md` also apply.

**9 matches / 0 differs / 0 blocked**, across 27 native profile views.
Every row/profile pair was visually inspected; the six data-row originals were
also inspected at full size. No remaining differing row or maintainer decision
was identified. This is simulator acceptance under the stated rules.

## Shared role weights

C2 uses the shared header, section, paragraph, row and action components. It has
no local font-weight override. The rebase retains #130's shared typography
unchanged; its C2 compatibility arguments affect focus appearance only.
The stack inventories #130's native micro/clock assets without editing the shared generated faces. Caption/Section render natively at 12px, Value at 14px and Back at 14px; no C2 scaling or weight override was added.

Computed CSS was read for every C2 device-frame specimen, excluding surrounding
annotations. `validation/mockup-weights.json` records the copy and numeric
weights in all 27 contexts, with the exact Orbify source commit and file hash.

| C2 content role | Mockup weight | Native shared role |
| --- | ---: | --- |
| Header Back and BookSync brand | 700 | Back / Brand, bold |
| Section caption and screen title | 700 | Section / Title, bold |
| Waiting to send / Needs review, including X3 numbering | 700 | Label, shared Bold 700 row face |
| Numeric waiting/review counts | 400 | Value, regular |
| All action labels | 700 | Button, bold |
| Header subtitle, body and footer | 400 | Caption / Body, regular |

The three native shared-kit runners additionally check native small-glyph distinction (four C3 cases and 18 per S3 profile), clock/native pixel roles, resolved font glyph ink
and actual row/action component pixels: row-title and button-label Bold, values
and body Regular. Each passes six component renders, ten frames and 59 measured
text runs without overflow or overlap. The C2 live runners retain complete Back
label/navigation checks and actual gray/focus pixel checks.

## Every-row audit

All rows have complete Back controls, correct footer text, action order and
initial focus. Pro/Classic body line counts match. X3 reflows proportionally
within its real viewport without clipping or lost content.

| Row | Verdict | Content and weight checks |
| --- | --- | --- |
| queue-status | matches | 18 waiting / 2 review; row titles 700, counts 400; Sync now / Review 700 |
| queue-near | matches | Warning title 700, body 400; Connect / Back 700 |
| queue-full | matches | One-line Pro/Classic title 700, two-line body 400; View recovery / Use saved books 700 |
| queue-reconcile | matches | Live Checking heading 700, body 400; Back 700 |
| queue-recovered | matches | Journal-confirmed recovery, 2 retained; row title 700, count 400; Done 700 |
| downgrade | matches | Two-line Pro/Classic title 700, body 400; Stay here / View recovery 700 |
| reset-confirm | matches | Title 700, three-line Pro/Classic preservation copy 400; Keep settings / Reset settings 700; safe focus |
| reset-failed | matches | Actual staging failure, previous settings unchanged; title 700, body 400; Try again / Cancel 700 |
| reset-done | matches | Confirmed defaults; title 700, kept-data body 400; Done 700 |

The atomic settings-only reset contract is preserved: only BookSync Home
layout/widgets/options and reminders reset. Native preferences, PIN, reading
files, original upgrade records, unsent changes, sign-ins, Wi-Fi and pairing stay
preserved. UI commands continue through BookSync Library.

## Verdict changes and before/after crops

No visual verdict changed: all nine remain matches. There are no new wraps,
clipped controls, wrong weight classes or lost metadata. The current calibrated
weight rules apply: under roughly 14px, judge the CSS/native face class rather
than darkness. All larger bold/regular role choices remain correct.

The archived gallery wrapper contained nine default blocked placeholders, while
its preserved `reviews.json` and `strict-audit.json` recorded nine matches.
Every archived review's image hashes still match its actual images. The verdict
comparison therefore uses those original hash-bound visual reviews; the stale
wrapper status is retained separately in `validation/verdict-changes.json`.

Before/after crops for every row and profile, including main content and the
footer, are indexed at `validation/comparison-crops/index.html`. For example:

- `validation/comparison-crops/queue-status-pro-before-main.png`
- `validation/comparison-crops/queue-status-pro-after-main.png`
- `validation/comparison-crops/queue-status-classic-before-footer.png`
- `validation/comparison-crops/queue-status-classic-after-footer.png`

Every crop retains source path, source hash and exact bounds in the comparison
JSON. The old/new pixel differences are the intentional shared #130 hinted-face
update. These are captures of the owning C2 PR on each specified base, not a
substitute sibling-PR composition. No patch-equivalent C2 commit was present in
#130, so the rebase had no duplicate commit to drop.

## Evidence and focused checks

Gallery: `~/booksync-review/captures/all/pr121/index.html`.
Capture and firmware source: `5cf5ee2293b22cde8bccefc0d85e5892aff07d9e`.
The final report commit changes documentation only. Unmodified #129 tool:
`ab56eca3f75e9fea8970969e069369e2350bcf36`, in its own worktree. Mockups:
Orbify `c8c514c5feb7a77d5e68748cb1677024d670465d`,
`docs/design/booksync-firmware/mockups.html`. Exact #130 before images are
explicitly labeled Home baselines because that base lacks C2 routes.
The previous gallery is archived at `pr121-before-b09a/`.

Raw PGM, lossless PNG, exact program/scenario hashes, runner receipts, nine
comparison sheets, computed CSS weights and nine hash-bound reviews are outside
the repo. All 63 mapped image references verify. Every live C2 runner exercises
journal/service/owner behavior, Back/Cancel/retry, full-queue saved reading,
actual atomic reset failure and protected-data preservation.

Focused validation: 30 shared-action/controller/reset host cases; UI/server
boundaries with 23 rejection fixtures, isolated UI compile/link and two offline
boots; three simulator builds; the three shared-kit weight/pixel runners and
three live nine-state C2 runners. No full suite or unrelated scenario was run.

| Firmware | Image bytes | Free app-slot bytes | Above reserve bytes | Static RAM bytes | Reserve/map/frame gates |
| --- | ---: | ---: | ---: | ---: | --- |
| `default` | 6,396,384 | 157,216 | 26,144 | 93,580 | PASS |
| `x4-pro` | 6,364,928 | 188,672 | 57,600 | 155,408 | PASS |
| `x4-classic` | 6,078,800 | 474,800 | 343,728 | 151,696 | PASS |

The unchanged reserve floor is 131,072 bytes. All three builds include #130;
partition, reserve, map/retired-writer and frame gates pass without relaxed
budgets. Compiler/static-RAM results are not runtime heap or stack measurements.
Full inputs, binary hashes and reports are retained in `validation/firmware/`.

Maintainer hardware follow-up only: Pro/Classic/X3 Settings → Saved changes;
check bold row titles/action labels, regular counts/body/footer, full Back label
and navigation, gray contrast/focus, sync cancellation and saved-book reading.
Reset BookSync settings: Keep/Cancel preserve values; storage failure retains
settings; retry/reboot retain confirmed defaults and protected data. No cache
reset is needed. No devices, flashing, releases, upstream PR/issues/comments,
Orbify pin changes or merges were used.
