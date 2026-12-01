# C2 validation on lossless glyph-metric packing

PR #121 is stacked on unmerged #130 at
`b735ff767de190522463a8bc78a19ca955803a45`. This review supersedes the
previous typography-stack report and enforces the new December 1 rule:
**font weight is a difference; only face/glyph shape is exempt**.
The coordinator's remaining exemptions and annotation/cross-PR rules in
`~/booksync-review/acceptance.md` also apply.

**9 matches / 0 differs / 0 blocked**, across 27 native profile views.
Every row/profile pair retains its prior hash-bound visual verdict through
byte identity; the original six data-row views were inspected at full size. No remaining differing row or maintainer decision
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

## Capture identity

All **27 PNG captures and 27 raw PGM frames are byte-identical** to the previous
PR head `deba419174359764d0ee9b06d043104e0bc56dbd`. Every mockup image hash
also remains identical. `validation/capture-identity.json` records per-row,
per-profile before/after paths and SHA256s. There are no changed rows requiring
an explanation or strict re-audit; the previous hash-bound visual verdicts
remain valid: nine matches, zero differs, zero blocked.

The previous captures are preserved in `pr121-before-b735/`. New glyph-metric
packing changes storage representation, not these rendered pixels. No C2
production override or behavior fix was needed.

## Complete host suite and correction

The documented command is now:

```sh
python3 tools/test/test-c2-host.py --build-dir ~/booksync-review/rb121-host --out ~/booksync-review/logs/pr121-full-host
```

It discovers and builds every BookSync host executable plus shared action
buttons using CMake metadata, then runs every registered host case/guard and
checks executable coverage. It also runs the unregistered HTTP fixture's five
local modes, all standalone boundary/geometry cases, the complete CI
harness/parser tests and the compact glyph decoder's all-registered-face tests.
CTest 3.29+ is required for an exact case-list file. No case-name subset is used.

Final result: **117 executables exercised, 2,339 CTest entries passed, 53
additional Python cases passed, five local HTTP scenarios passed, zero skips**.
The initial and final CTest inventories contain the same 2,339 cases. Logs,
JUnit, target/case inventories, summary and executable-coverage proof are in
`validation/host-suite/`; the first failing run is retained in
`validation/host-suite-before-fix/`.

The full run exposed one stale assertion:
`ContinueRenderer.NativeMainRetainsContextAndReadableFilledResume` expected a
24px Resume radius. Approved Orbify `f40w-widgets.html` specifies 23px, matching
the shared renderer. The assertion now uses 23px while preserving the white
108x50 fill, black readable caption and two context labels. The five existing
size variants also now require the actual Resume border before checking
progress separation, preventing the old 24px conditional from passing vacuously.
No production code was changed and no test was removed or skipped.

The coverage check additionally found `BookSyncHostPhaseE2E` has no CTest entry.
The command now invokes its existing five-mode local socket fixture through
explicit binary/output arguments. This is test-runner coverage wiring, not an
application change or an external account/server test.

## Evidence and builds

Gallery: `~/booksync-review/captures/all/pr121/index.html`.
Firmware/native program source: `95a9160b1788c4904ac92c56ce6292d1f3388605`.
Capture receipt/index head: `ef2c1373d54ff8ac5daeb6d23952d62257bac05a`.
Full-suite runner head: `2f8fc0db92253a48401d47be5422466f45079c5b`.
All later changes are tests/documentation only; production source/configuration
remains identical to the frozen firmware/native build. Unmodified #129 tool:
`ab56eca3f75e9fea8970969e069369e2350bcf36`, in its own worktree. Mockups:
Orbify `c8c514c5feb7a77d5e68748cb1677024d670465d`,
`docs/design/booksync-firmware/mockups.html`. Exact #130 before images are
explicitly labeled Home baselines because that base lacks C2 routes.
The previous gallery is archived at `pr121-before-b735/`.

Raw PGM, lossless PNG, exact program/scenario hashes, runner receipts, nine
comparison sheets, computed CSS weights and nine hash-bound reviews are outside
the repo. All 63 mapped image references verify. Every live C2 runner exercises
journal/service/owner behavior, Back/Cancel/retry, full-queue saved reading,
actual atomic reset failure and protected-data preservation.

All three simulator builds, shared-kit pixel/geometry runners and live nine-state
C2 runners pass. Complete host results are above; the old focused 30-case run is
superseded as the documented verification command.

| Firmware | Image bytes | Free app-slot bytes | Above reserve bytes | Static RAM bytes | Reserve/map/frame gates |
| --- | ---: | ---: | ---: | ---: | --- |
| `default` | 6,385,568 | 168,032 | 36,960 | 94,412 | PASS |
| `x4-pro` | 6,319,584 | 234,016 | 102,944 | 157,768 | PASS |
| `x4-classic` | 6,033,488 | 520,112 | 389,040 | 154,056 | PASS |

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
