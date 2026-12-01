# C5 audit after public-style integration rebase

**7 matches / 5 differs / 0 blocked**, twelve rows reviewed on Pro, X3 and Classic under the current acceptance.md. Font weight is evaluated using the calibrated density rule at 14px and above; below 14px, the source/native role table decides class.

Capture/build source: `1aa49e05ad2ba84184f85aaff6bc5de436dff6db`. Stacked on unmerged #130 `30303c1cbe03bb4ede38e9ceba923142ebbcd366`. The immediately preceding owner gallery is preserved at `/Users/temporalis/booksync-review/captures/all/pr122-before-30303c1c-22454c76/`. All mapped owner PNGs and controlled Storage frames are byte-identical; six intermediate real-HAL Storage frames differ only in host free-capacity digits and were strictly re-audited (`validation/live-capacity-review/review.md`). No row verdict changes. See [full verification](c5-style-verification.md) and `validation/capture-identity.json`.

Fresh gallery: `/Users/temporalis/booksync-review/captures/all/pr122/index.html`. `reviews.json` binds every judgment to all displayed image hashes. The #129 generator is unchanged at ab56eca3 (`tools/parity/`); Orbify source is pinned at c8c514c5, with the current mockup file still equal to blob 4ddbc28a75f91084af18c7addcf9b5ad9f589285. Before-navigation frames come from a newly built exact #130 baseline.

## Every row

| Row | Prior → current verdict | Current cause |
| --- | --- | --- |
| crash-summary | matches → matches | Copy, values, focus, body lines, clipping and measured roles pass. |
| crash-empty | matches → matches | Copy, values, focus, body lines, clipping and measured roles pass. |
| diagnostics | differs → differs | pro 'Save' 0.787x |
| export-confirm | matches → matches | Copy, values, focus, body lines, clipping and measured roles pass. |
| export-progress | matches → matches | Copy, values, focus, body lines, clipping and measured roles pass. |
| export-done | differs → differs | pro 'Done' 0.747x |
| export-failed | differs → differs | pro 'Try' 0.693x; x3 'Try' 0.778x; classic 'Try' 0.791x |
| recovery-start | matches → matches | Copy, values, focus, body lines, clipping and measured roles pass. |
| report-clear | matches → matches | Copy, values, focus, body lines, clipping and measured roles pass. |
| first-run | differs → differs | pro 'Use' 0.744x |
| upgrade-news | matches → matches | Copy, values, focus, body lines, clipping and measured roles pass. |
| recovery-active | differs → differs | pro 'Home' 0.760x |

The new hinted caption, Back and trailing-value faces introduce no clipped text, missing controls, changed focus or changed Pro/Classic body line count. The five differences first recorded in the b09 audit come from the calibrated action-word density test, not from a new hinted-role regression. Each failing native word crop is byte-identical before and after that b09 rebase; the shared action face remains 16px/700 and is unchanged in #130. A verified 700 source face alone is not used to waive a measured ratio below 0.8.

## Historical b09 verdict-change crops (unchanged)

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

The b09 audit visually inspected all 36 device/state pairs on three sheets, with original-pixel views and measured word crops. This public-style audit verifies all 36 PNGs byte-identical and independently remeasures all 387 roles with unchanged ratios. Sub-14px captions use the matching source/native regular/bold role class. No new C5 implementation regression was found. App components, font assets/IDs and focus code remain identical to #130. Four superseded C5 inventory/exemption commits were dropped in favour of the public-style interface and complete upstream classification. This update explicitly runs all three guards in the complete host command and records each requested result separately.

The C5 strict-frame and Index registrations remain intact. The complete 137-case host suite, frame/font checks and native live scenarios pass; current three-profile firmware and reserve evidence is under `validation/style-build/`. Final firmware values are recorded in the implementation receipt.

Combined captures were not regenerated: this is the owner-PR audit, with #130 stacked. A future combined build must be pixel-identical to these owner captures except explained intentional cross-PR changes, per acceptance.md. No other feature branch was edited, no merge or release was made, and no device was touched.
