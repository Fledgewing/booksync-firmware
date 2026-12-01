# C5 audit after native small-font rebase

**7 matches / 5 differs / 0 blocked**, twelve rows reviewed on Pro, X3 and Classic under the current acceptance.md. Font weight is evaluated using the calibrated density rule at 14px and above; below 14px, the source/native role table decides class.

Capture/build source: `47e29c34d299c9ce0e109f38a18004ae8f5525ae`. Stacked on unmerged #130 `b09a6e2f8f94dcfca86260a100d81e126968fbf0`. The prior owner gallery is preserved at `/Users/temporalis/booksync-review/captures/all/pr122-before-b09-6be10474/`.

Fresh gallery: `/Users/temporalis/booksync-review/captures/all/pr122/index.html`. `reviews.json` binds every judgment to all displayed image hashes. The #129 generator is unchanged at ab56eca3 (`tools/parity/`); Orbify source is pinned at c8c514c5, with the current mockup file still equal to blob 4ddbc28a75f91084af18c7addcf9b5ad9f589285. Before-navigation frames come from a newly built exact #130 baseline.

## Every row

| Row | Prior → current verdict | Current cause |
| --- | --- | --- |
| crash-summary | matches → matches | Copy, values, focus, body lines, clipping and measured roles pass. |
| crash-empty | matches → matches | Copy, values, focus, body lines, clipping and measured roles pass. |
| diagnostics | matches → differs | pro 'Save' 0.787x |
| export-confirm | matches → matches | Copy, values, focus, body lines, clipping and measured roles pass. |
| export-progress | matches → matches | Copy, values, focus, body lines, clipping and measured roles pass. |
| export-done | matches → differs | pro 'Done' 0.747x |
| export-failed | matches → differs | pro 'Try' 0.693x; x3 'Try' 0.778x; classic 'Try' 0.791x |
| recovery-start | matches → matches | Copy, values, focus, body lines, clipping and measured roles pass. |
| report-clear | matches → matches | Copy, values, focus, body lines, clipping and measured roles pass. |
| first-run | matches → differs | pro 'Use' 0.744x |
| upgrade-news | matches → matches | Copy, values, focus, body lines, clipping and measured roles pass. |
| recovery-active | matches → differs | pro 'Home' 0.760x |

The new hinted caption, Back and trailing-value faces introduce no clipped text, missing controls, changed focus or changed Pro/Classic body line count. The five changed verdicts come from the calibrated action-word density test, not from a new hinted-role regression. Each failing native word crop is byte-identical before and after this rebase; the shared action face remains 16px/700 and is unchanged in #130. A verified 700 source face alone is not used to waive a measured ratio below 0.8.

## Verdict-change crops

| Row | Pro before crop | Pro after crop |
| --- | --- | --- |
| diagnostics | `/Users/temporalis/booksync-review/captures/all/pr122/validation/verdict-changes/diagnostics-pro-before.png` | `/Users/temporalis/booksync-review/captures/all/pr122/validation/verdict-changes/diagnostics-pro-after.png` |
| export-done | `/Users/temporalis/booksync-review/captures/all/pr122/validation/verdict-changes/export-done-pro-before.png` | `/Users/temporalis/booksync-review/captures/all/pr122/validation/verdict-changes/export-done-pro-after.png` |
| export-failed | `/Users/temporalis/booksync-review/captures/all/pr122/validation/verdict-changes/export-failed-pro-before.png` | `/Users/temporalis/booksync-review/captures/all/pr122/validation/verdict-changes/export-failed-pro-after.png` |
| first-run | `/Users/temporalis/booksync-review/captures/all/pr122/validation/verdict-changes/first-run-pro-before.png` | `/Users/temporalis/booksync-review/captures/all/pr122/validation/verdict-changes/first-run-pro-after.png` |
| recovery-active | `/Users/temporalis/booksync-review/captures/all/pr122/validation/verdict-changes/recovery-active-pro-before.png` | `/Users/temporalis/booksync-review/captures/all/pr122/validation/verdict-changes/recovery-active-pro-after.png` |

All affected profiles, word-only crops, ratios, source crops and exact equality checks are in `validation/verdict-changes.json` and `validation/weight-density/measurements.json`. Density uses tight foreground ink bounds, 50%-gray binarization and polarity normalization for white labels. Geometry-frame selection and crop coordinates are retained; representative first words are compared without rescaling.

## Shared-font follow-up for #130

The remaining density misses are in the existing main 16px action family, not C5 local styling. Keep the role at 16px/700 and improve its native rasterization to meet the calibrated 0.8 threshold for Save, Done, Try, Use and Home, including white-on-black Pro text. The generator entries/assets are `booksync_label_bold` and `booksync_label_compact_bold` in `lib/EpdFont/scripts/convert-builtin-fonts.sh` and the corresponding generated headers. Applying the native MONO hinting used by the new small roles is the concrete shared-font candidate to validate; regenerate through the official converter, retain size/weight/focus, then recheck word density, wrapping and reserves on all consumers. No local C5 emboldening, font-size override or shared-asset replacement is introduced here. #130 was not edited.

The optional calibration clarification was not required to continue the audit: pending clarification, the conservative <0.8 rule is applied. This is not a claim that a regular face was selected for the labels.

## Other checks and scope

All 36 device/state pairs were visually inspected on three sheets, with original-pixel views and word crops for the measured roles. Sub-14px captions use the matching source/native regular/bold role class. No new C5 implementation regression was found. App components, font assets/IDs and focus code remain identical to #130; the only new integration change classifies inherited font inputs. Git found no patch-equivalent #122 commits already present upstream to drop.

The C5 strict-frame and Index registrations remain intact. Focused host, frame, font and native live scenarios pass; current three-profile firmware and reserve evidence is under `validation/hinted-build/`. Final firmware values are recorded in the implementation receipt.

Combined captures were not regenerated: this is the owner-PR audit, with #130 stacked. A future combined build must be pixel-identical to these owner captures except explained intentional cross-PR changes, per acceptance.md. No other feature branch was edited, no merge or release was made, and no device was touched.
