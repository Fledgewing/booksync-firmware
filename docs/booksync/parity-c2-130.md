# C2 review after stacking on #130

This review supersedes the earlier approximate nine-state parity claim. PR #121
is stacked on unmerged #130 at `edfb5e60069af71790bc743aa3d71559270253e4`.
Only font face/metrics alone are nonblocking. Every other visible discrepancy
remains a difference: **0 matches / 9 differs / 0 blocked** across nine rows and
27 mapped native profile views. All states are reachable in the live runner;
"differs" is a visual verdict, not a missing service or unavailable capture.

## Changes

- Apply #130's consumer migration to the existing shared Flow: correct the
  title/body/row/action rhythm and remove the extra empty-row action gap. The
  Pro/Classic queue-full title now occupies the specimen's single line.
- Opt C2 into the CSS focus surrounds without changing existing callers:
  Classic uses a five-pixel spread, three-pixel black ring and two-pixel white
  gap; X3 uses a two-pixel outline offset by three pixels.
- Replace black queue rules with native light gray through the existing
  base/LSB/MSB overlay contract. Repaint the cheap BW scene afterwards; no new
  framebuffer, task, payload buffer or heap allocation.
- Export the actual presented SDL panel, including gray, rather than the
  restored BW working buffer. Retain raw PGM, lossless PNG and runner receipts.
- Reconcile inherited #130 font/helper inventory entries. Rename the C2 private
  `layout()` helper to `savedFlow()` so it cannot collide with the UI guard's
  private-product identifier check. The guard is retained, not weakened.

Controllers, queue admission/retirement, atomic settings reset, native preferences,
credentials, pairing and upgrade data retain their prior behavior.

## Strict remaining differences

Every row retains these non-font differences:

- The real X3 canvas is **528x792**, versus **480x800** in its specimen. It has
  wider rows/actions and different wrapping, and its footer starts at y=742
  instead of y=750. Runtime dimensions remain authoritative; no rescaling or
  cropped mockup-shaped replacement is used to hide this difference.
- The bezel-safe Back rectangle starts at y=9 rather than the source's computed
  y=6.40625. Presented SDL output also omits a two-pixel edge, which the capture
  marks white. Safe bounds and the presented panel are retained.
- Non-text rounded edges are binary-rasterized instead of CSS fractional
  antialiasing. This is counted separately from exempt font differences.

The two data-row screens also retain a tone difference: native light gray is
**200/255**, whereas the source's `#c0c0c0` is **192/255**. Using the nearest native
flat level fixes the previous black rules; it does not make their colors equal.
These constraints are not newly approved deviations or strict matches.

| Row | Audited content/controls | Still differs |
| --- | --- | --- |
| queue-status | 18 waiting, 2 review; Sync now/Review | Canvas, bezel and non-text raster differences above; gray 200 vs 192 |
| queue-near | Nearly-full warning; Connect/Back | Canvas, bezel and non-text raster differences above |
| queue-full | Single-line Pro/Classic title; View recovery/Use saved books | Canvas, bezel and non-text raster differences above |
| queue-reconcile | Checking text; single Back; real admitted-worker state | Canvas, bezel and non-text raster differences above |
| queue-recovered | Confirmed recovery, 2 retained; Done | Canvas, bezel and non-text raster differences above; gray 200 vs 192 |
| downgrade | Two-line Pro/Classic warning; Stay here/View recovery | Canvas, bezel and non-text raster differences above |
| reset-confirm | Kept-data text; Keep settings/Reset settings | Canvas, bezel and non-text raster differences above |
| reset-failed | Real staging failure, unchanged settings; Try again/Cancel | Canvas, bezel and non-text raster differences above |
| reset-done | Confirmed defaults, protected data kept; Done | Canvas, bezel and non-text raster differences above |

## Evidence and focused verification

Tool: #129 at `ab56eca3f75e9fea8970969e069369e2350bcf36`, unchanged, in its own
worktree. Spec: Orbify `c8c514c5feb7a77d5e68748cb1677024d670465d`,
`docs/design/booksync-firmware/mockups.html`. Actual base captures come from
#130's exact head; its missing C2 routes are labeled as repeated Home baselines.

Gallery: `~/booksync-review/captures/all/pr121/index.html`. Its manifest, provenance,
raw captures, per-state geometry, scenario/program hashes, contact sheets,
`strict-audit.json` and hash-bound `reviews.json` retain the complete review.
Every row's seven mapped image hashes bind its written visual verdict.

Focused checks: 24 host cases (TouchActionButtons, SavedChanges/controller,
SettingsGeneration), UI/server boundaries including isolated UI link/offline
boots, three live nine-state C2 runners, and the three-profile shared-kit renders
(6 component renders, 8 frames and 57 measured text runs per profile). C2 runners
also inspect actual rule pixels and focused-control stroke/gap pixels. Full
suites, devices, uploads, merges and Orbify pin changes are excluded.

Maintainer hardware follow-up only: Pro/Classic/X3 Settings → Saved changes;
check gray rule contrast and button focus, Sync/Back and full-queue saved reading.
Settings → Reset BookSync settings: Keep/Cancel preserve values, real storage
failure retains previous settings, and retry/reboot preserve confirmed defaults.
No reader-cache reset is required. Physical gray waveforms are not proven by SDL.


Validated render/build source: `1db42eab0fda5519055e594333077e617706b770`.
The final audit commit changes documentation only. The source includes #130's
exact specified head; the SDK gitlink remains unchanged.

| X3 build with #130 included | Bytes |
| --- | ---: |
| Image | 6,416,336 |
| Free app slot | 137,264 |
| Required free reserve | 131,072 |
| Above reserve floor | 6,192 |
| Linked static RAM | 93,580 |

The default build's reserve, partition, map/retired-writer and frame gates pass.
No budget was relaxed. Static RAM and compiler frames are not measured runtime
heap/stack margins. Full reports, binary hashes and exact inputs are retained in
`validation/x3-firmware/` within the gallery. The unmodified gallery tool's seven
focused tests also pass.
