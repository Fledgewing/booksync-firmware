# #125 native small-text integration

Stack #125 on #130 b09a6e2f8f94dcfca86260a100d81e126968fbf0.
Previous published #125 head: ecbd1530db6f1d14bb56611e55ef681e0f78c414.

The shared font assets and presentation API are inherited unchanged from #130.
Resolve old caption-header conflicts using #130, including its approximation
sign, native hinted small faces, and digits/colon-only 34px semibold clock.
No duplicate upstream patch-id was present in the 63 #125 consumer commits;
retain their unique widget behavior and tests. The older focus and status-role
migrations are already present and are not applied twice.

Apply #130's pr125-native-small-text.patch to the newer consumer adapter.
Overlapping hunks already present after conflict resolution are retained once.
The resulting Bootstrap renderer is the previous published consumer plus that
exact migration: small captions use the shared native pixel resolver; clock
values select the native Clock role and CSS tracking; unknown clock values use
the existing text path. Year main captions are 10px, expanded detail 12px and
right-aligned, expanded legend 11px, and month labels 8px. Lists books uses the
native 10px semibold role. Keep the separate saved-age row, complete 12px state
sentences, reversed hero text and Classic contours.

Focused references use the native Clock role; calendar checks retain the age
separation and right edge. Home header checks now compare its native 11px
semibold eyebrow. The UI inventory adds only the eleven exact inherited font
headers and all_faces include edges; guard logic and rejection checks are
unchanged.

The prior every-row audit is archived before new captures. Review all 202
owned rows against the pinned Orbify source under every acceptance rule,
including body line count, clipping, size and actual face weight. Cross-PR
footer-library contexts remain deferred to a stacked build and are not counted
as matches. Save before/after crops for every changed verdict with the new
head and per-profile size reports in the gallery validation directory.

Future hardware verification (not performed): on Pro/Classic inspect Home,
Library overview clock, Year main/expanded/stale, tiny labels and all widget
state copy; check complete captions and unchanged controls/focus. Repeat X3
button navigation. No cache reset is required.

The complete review also corrects legacy chart annotations to explicit native
8px/400 (histogram share caption9px), and an eight-pixel expanded-Year legend
footer offset that the earlier audit missed. Native Week/Monthly label references
and the legend ink band are checked against the specimen.

Daily/Pages/Goal/Forecast saved ages had a fixed74px field and measured kerned
text before drawing independent glyph advances. Use native10px regular with the
same positioned run for measurement and drawing. Keep short headings inline;
long headings use the clear band between title and value. Footer ages retain
12px right padding. Complete-ink references and white gaps to Goal title/value
are checked on Pro/Classic. Preserve Pages provenance ink at the pinned y87.

Compact saved ages use one positioned native10px regular run, or native8px
inside short footer bands, rather than a resampled11px approximation. Keep
complete Battery/Year-ago age text and Buddy's entire “On this reader” metadata.
Dust reserves11px for the native8px face's nine rows of ink and keeps its
metadata above that band; the minimum104px layout retains its bottom inset.
Light's off footer uses the same native10px run. Quick-control titles select
existing native13px bold and statuses native10px regular; their ink rows match
the specimen while main/stale controls retain identical geometry. Independent
complete-ink references cover these cases on both profiles.

Final capture checks retain their exact ink contracts with native references:
Continue's specimen10px Finish caption uses a complete positioned native run;
Lists books is compared to the native10px semibold WidgetCount face instead of
resampling the12px action face. Recommended provenance starts at the same ink
column as its title despite the new face's one-pixel bearing. Composed Pages
provenance keeps its actual new hinted ink row737 (previous face736); this
one-pixel metric change is exempt, while the exact-row regression remains.
No boundary, include-closure, frame or server guard was changed.

Recommended provenance explicitly selects the specimen's10px/400 face, with
an independent full-sentence ink reference for both ready and stale states.
