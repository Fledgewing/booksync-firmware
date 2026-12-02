# #125 complete widget host validation

The validation at914f91dd was incomplete: it ran the touched Dust host check
and the simulator/pixel runners, but not the complete Glyph, Clock/Moon,
Year-ago and Next-stop host binaries. That was too narrow for changes to shared
widget geometry. The eleven old assertions remained unexecuted. All eleven
reproduce on914f91dd alone; this is not a combined-build-only defect.

From the firmware repository, the PR's widget test command is now:

```sh
cmake -S test -B build/host
cmake --build build/host --target booksync-widget-host-suite -j 6
```

The aggregate discovers all executable targets in widget directories, the
viewport directory, and directories compiling widget renderers or WidgetHost.
This includes the concrete Library, C3/Full profile, renderer and projection
checks. It also includes every target in the Index/native-cover, layout-editor
and FilePublish directories touched by this PR:31 executables at this revision.
The same command runs the caption-symbol regression, the production packed-glyph
round-trip tests (all42 faces, scalable fonts off/on), and the isolated public
UI include/link/boot contract. It invokes every binary with all tests,
including disabled cases, without inheriting environment filters or sharding.
It continues after a failing binary and fails for any failed, skipped, missing
or zero-test report. Runner negative controls exercise these failure paths.
It writes individual logs/GoogleTest JSON plus`widget-host-results/summary.json`.
The CI host command also runs this aggregate before its existing unfiltered
CTest run; no existing guard or test is removed or suppressed.

## Geometry reconciliation

Pinned Orbify c8c514c5f40w-widgets.html, rendered with the same1x override as
pristine#129, measures both Glyph metadata columns at card x82 in224x108
specimens. The test now requires x82 for code, name and source, requires all
three lines, and preserves the bounds and invisible-target checks.

The compact error strips specify full error copy and Retry, but no50px
minimum. Retain the audited60x40 shared paint/hit cell, with bottom/right
insets. The previous horizontal exclusion assumed text BESIDE Retry. The
approved state layout instead puts the full-width explanation ABOVE Retry.
The replacement assertions independently require:

- Exact60x40 target and its anchored position, preserving a definite minimum.
- A positive explanation band fitting one12px line, eight pixels above Retry.
- The Retry label contained inside its paint cell with six-pixel padding.
- The external Classic focus contour inside the reserved chrome slot and card,
  at least four pixels clear of the explanation.

The existing Next-stop case name mentioning “Beside” is retained so external
failure references remain valid; its documented contract is now vertical.
All11 reported cases update assertions to this geometry.

The complete build also exposes two test-target dependency gaps: Battery and
Achievements Library targets copied Index's source list but not its include,
capability, or directory-scoped source properties. They now declare their
native bitmap/capability closure and apply SIMULATOR only to Library.cpp,
retaining FilePublish's real host fault-injection branch.

The first full aggregate also exposed13 additional failed cases. The other cases had
older assumptions about inline actions, header ages, the Resume radius or the
Recommended origin. The Buddy metadata/footer case exposed an oversized
metadata cell; reduce its20px allocation to14px while retaining the native
10px text baseline. The Word lookup case includes both an obsolete50px button
assertion and a real input defect: without definition/origin context, the
visible attribution row is16px above the old hit target. Derive both layout
and host hit testing from the actual Word value so that the complete visible
row is clickable with or without context, on Pro and Classic. The inline hit
band stays26px high; it is not a separate painted button. New perimeter and
out-of-target hit tests protect this behavior.

Regenerate the gallery and verify every source/capture pixel against the
reviewed914f91dd gallery. These two fixes change geometry/input bounds, not
text positions or visible controls. Bind unchanged visual reviews only after
exact pixel comparisons; do not relabel old captures as new-head captures.
Record new-head firmware builds and reserve evidence separately.
No devices are used. Future hardware checking, if requested, uses the unchanged
Home error-state Retry, Glyph metadata and Classic focus paths, plus Word's
attribution/lookup touch row with and without context; no cache reset is needed.

The simulator's Word action scenario also taps the actual visible attribution
row rather than the obsolete fixed y155 point for no-context words. Error
Retry taps retain their original position; action and long-word checks remain.

## Lossless metric-packing stack

Rebase on #130 b735ff767de190522463a8bc78a19ca955803a45. Keep the upstream
9-byte built-in metric storage/decoder and canonical16-byte SD font ABI.
No widget drawing change is intended. Run the complete command above, rebuild
X3/Pro/Classic, regenerate with pristine#129, and compare every captured image
file against752549bca0b5fcc68bc30823992f116b0cb2914c by SHA-256, including
unmapped frames and native reference images. Re-audit any changed row strictly;
byte-identical captures retain their previous visual verdicts with new hashes.

The b735 stack validation passes863 tests across31 executables, seven Python
checks (caption1, packed-glyph2, runner4), and the isolated include/link/boot
contract. Every directly changed host test directory is present in the generated
inventory. No assertion or firmware code fix was needed for this rebase.

## Public geometry boundary stack

The complete command above also runs `python3 tools/test/test-ui-boundary.py`,
`python3 tools/test/test-server-boundary.py` and
`python3 tools/test/test-library-contract.py`. All three must pass with zero
errors before the aggregate can pass. The stack on #130
30303c1cbe03bb4ede38e9ceba923142ebbcd366 keeps its public
`booksync/interface/Style.h` geometry import and reviewed font classifications.
No checker, rejection fixture or exemption is changed. Compare every regenerated
capture byte-for-byte with 6581f3b65c04f4e909297c8245ffc636a1b16e5b.

## Audit3 correction and measured review

The earlier audit relied on overall visual similarity and inherited match verdicts
once a rebase preserved image bytes. It did not record each element's CSS size or
measure strokes perpendicular to the artwork. That missed the 25px retained
numerals where the specimens use the larger bold numeral role, and a
thick-line API that offsets only vertically, leaving the owl's vertical sides
one pixel wide. Byte identity proved no regression; it did not prove the old
verdicts were correct. Those match claims were wrong.

For changed rows, review native-resolution mockup/old/new crops, record card and
individual element ink boxes, subtract card origins, and require every offset
over four pixels to be resolved. Record numeral CSS size, actual face size and
scale, weight class and bounded-word density (50% mockup threshold; reject boxes
that include adjacent contours). Inventory every non-text element, including
icons, strokes, rules, fills, shadows, controls and focus. Measure strokes across
both horizontal and vertical sections; inspect the complete icon. Stale strips
that say to keep the widget inherit the main specimen's artwork. Inspect all
additional rows changed by a shared cause, including full runner frames outside
the mapped gallery. Every unrelated capture must retain its prior byte hash;
write exact changed-image inventories and explanations, not new blanket matches.

The documented aggregate also runs `test/scripts/test_booksync_widget_artwork.py`:
it executes the actual native numeral adapter to check CSS-pixel scaling, bold
measurement and caption advances, and checks perpendicular side/eye/mouth strokes
in the actual generated 46px owl bitmap. The numeric adapter reuses #130’s existing 18px bold body face at the CSS size.
The existing icon rasterizer consumes
the exact F40w SVG path/stroke; no shared renderer or font is forked or changed.
These black elements are fully representable on the 1-bit panel. No grey element
or modal shadow occurs in the twenty #125 audit3 findings.

The audit called Streak's target 30px; the pinned c8c514c5 DOM computes
`.bigline b` at 31px/700 for all three widgets. Use the source-of-truth 31px
role for Streak too, and retain that computed-style evidence in the review.

The first measured capture found the enlarged Forecast value still6px below
its standalone specimen. The correction raises its native baseline5px (both
standalone states and overview composition), and Goal2px while retaining the
clear gap below its stale age. The Goal/Forecast simulator runner now measures
actual value ink against the pinned mockup's card-relative tops, requires the
larger value ink height, and keeps all existing unit/age/no-overlap checks.
