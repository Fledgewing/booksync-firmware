# C5 strict visual review after #130

This review supersedes the earlier C5 visual closure. Font face/weight/metrics
and resulting line-height rounding are excluded as instructed; other visible
differences are counted. Result: **0 matches / 12 differs / 0 blocked** across
the twelve rows, each reviewed on Pro, X3 and Classic. Functional reachability
and Back pass for every row. This is not a visual-parity completion claim.

Evidence: `/Users/temporalis/booksync-review/captures/all/pr122/index.html`.
`reviews.json` binds the visual judgments to every displayed image hash;
`receipts.json` and `native-builds.json` bind the live runs to their executables.
The sheets show every mapped specimen and capture. Images retain native size;
there is no rescaling or capture-only palette substitution.

## Sources and corrections

- Tested code: `9f075617a91a9252d76c7386c3f7b27536d779e8`.
- Unmerged base #130: `edfb5e60069af71790bc743aa3d71559270253e4`.
- Tool #129: `ab56eca3f75e9fea8970969e069369e2350bcf36`, `tools/parity/`.
- Mockup: Orbify `docs/design/booksync-firmware/mockups.html` at
  `c8c514c5feb7a77d5e68748cb1677024d670465d`. Its blob
  `4ddbc28a75f91084af18c7addcf9b5ad9f589285` equals the current checked-out source.
- Baseline: real #130 Home, because that base has no C5 destination.

Corrected the duplicated recovery layout to the shared Flow contract, Classic's
incorrect X3-limited summary labels, focus geometry and thin secondary strokes,
the shared header rule's off-by-one position, and the overly dark row rules.
Native captures now record the presented gray panel, following #130's capture
contract. The inherited #130 font/build inputs are classified in module-layers
so the existing boundary inventory passes without disabling its checks.

## Remaining visible differences

**A — all twelve rows:** The native X3 canvas is 528×792; the approved X3 CSS
specimen is 480×800 (its browser clip exports a 480×801 PNG). This changes width,
wrapping and footer placement. All native profiles preserve the existing 9px
bezel-safe top inset, placing Back at y=9 instead of the mockup's y=7. Native
one-bit control contours also differ from browser-antialiased contours. These
are non-font differences, including on Pro/Classic where applicable.

**B — three rows:** Row separators use the existing four-level gray renderer;
level 2 presents RGB 200 while the source CSS specifies RGB 192. This residual
tone difference is counted on every profile, even after correcting black rules
to light gray. This is the actual panel output, not a screenshot conversion.

| Row | Strict result | Remaining cause |
| --- | --- | --- |
| crash-summary | differs | A + B |
| crash-empty | differs | A |
| diagnostics | differs | A + B |
| export-confirm | differs | A |
| export-progress | differs | A |
| export-done | differs | A |
| export-failed | differs | A |
| recovery-start | differs | A |
| report-clear | differs | A |
| first-run | differs | A |
| upgrade-news | differs | A + B |
| recovery-active | differs | A |

The remaining specification decision is how to express the approved specimen
for the real X3 canvas and safe inset, and whether the device palette/one-bit
contours are acceptable or require a shared renderer change. This slice retains
the existing hardware geometry, bezel contract and palette; it does not conceal
them by cropping, letterboxing or modifying only capture pixels. No row is
called a match on the assumption that those differences are acceptable.

See [the implementation receipt](c5-recovery.md) for tests, both firmware size
and frame gates, Storage behavior and the hardware follow-up. No devices were
used and nothing was merged.
