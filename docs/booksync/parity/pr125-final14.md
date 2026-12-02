# PR #125: provenance of the fourteen remaining differences

Base reviewed: 65b631c3313e454cdfad5b0f83691e3217def611, stacked on
#130 e77f6b391ef2704ff6dd65a63570fd94505c23a0. Compared with the preceding
#125 head 1c4f042407a0089c774014656364370b2ef6af26. All fourteen causes
predate that rebase; the previous audit missed them. In particular,
`compactTextFace` already mapped legacy scale 224 to 18px Body before e77.
It did not lose a small-unit role during the rebase. The unit callers and
Body's 18px source size are also present before e77. Weight remains a blocker.

IDs below have the `f40w/` prefix. Source: approved Orbify c8c514c5 F40w HTML
linked from mockups.html. Annotations are not screen content.

| Row | Origin | Fix in #125 |
| --- | --- | --- |
| overview-home/main | Pre-existing unit adapter/positions | Inherits explicit 14px Value unit mapping for Streak and Sync. |
| overview-stats/main | Pre-existing composed widget geometry | Inherits the corrected standalone painters below. |
| when-you-read/main | Pre-existing local geometry | Move continuous baseline and bars down 5px; right-align the 9px share caption and lower it 6px. Keep ready/stale geometry equal. |
| reading-streak/main | Pre-existing legacy scale mapped to Body18 | Map days directly to shared Value14 regular and align its baseline; measure the adjacent number with its actual Bold style. |
| today/main | Pre-existing legacy scale mapped to Body18 | Map min directly to shared Value14 regular and align its baseline. |
| pages-read/main | Pre-existing local footer y | Move provenance up 5px; retain divider/count/caption geometry. |
| finish-forecast/main | Pre-existing wrong measurement style and unit mapping | Measure Bold as painted; use Value14 regular for left. |
| sync-controls/main | Pre-existing legacy scale mapped to Body18 | Use Value14 regular for ago; preserve circular refresh and Last sync check. |
| highlight/main | Pre-existing hand-drawn icon approximation | Generate exact approved open-hook SVG through the existing icon tool. |
| yearago/main | Pre-existing hand-drawn icon approximation | Generate exact approved calendar SVG including both day dashes. |
| buddy/main | Pre-existing retained large bitmap shrunk to a small cell | Use existing compact 16px Label700 scaled to specimen14, avoiding the retained large bitmap. |
| buddy/stale | Same pre-existing bitmap path | Same compact bold face; preserve message, time and age. |
| light/main | Pre-existing Body18 fallback | Existing Body700 scaled to actual specimen20, preserving its top position. Earlier audit incorrectly called this22; computed pinned HTML is20. |
| light/off | Pre-existing separate caption omitted separator/value | Translate and paint literal Light off · 0%; retain controls/value. |

No shared #130 implementation or font assets are changed. Proposed shared follow-up:
add an explicit WidgetUnit role aliasing existing Value (14px/400), so legacy
numeric-unit callers cannot fall through the heuristic compact adapter. A
WidgetMessage role at14px/700 would similarly avoid per-consumer scaling of
Label16 for Buddy. A future pixel-size role API could represent Light20/700;
#125 uses the existing Body18 face, without another font table or allocation.
These are API/role improvements, not an e77 regression or a reason to edit #130.

Focused verification covers actual shared-role ink, approved icon masks,
ready/stale positions, the continuous chart baseline and literal Light copy.
Hardware verification (not performed): on Pro/Classic open Home/Stats and each
listed widget; verify unit size, captions, provenance, open quote hooks, calendar
dashes, readable Buddy message and Light off copy. On Classic check No frontlight.
Repeat X3 Home button navigation; rich widgets remain excluded. No cache reset.

The full re-audit also found two pre-existing causes outside the original14:
Moon's 12px % lit suffix was regular instead of700, and its phase label used
legacy10.5px instead of12px. Both now use existing Caption12/Bold directly.
Battery's header filled the inner rectangle instead of outlining it; it now
uses the exact approved i-battery SVG in compact, expanded and composed cards.
These #125 call-site/artwork fixes do not change #130.

Computed CSS inheritance checks additionally caught pre-existing regular units
inside Year-ago's bold metrics (specimen10px/700), a regular Lists books caption
(specimen10px/600), and a regular Achievements denominator (specimen17px/700).
Map these directly to existing Caption Bold, WidgetAction Semibold and Body Bold
faces at the specimen sizes, rather than inferring weight from a legacy scale.

The same explicit size audit replaces Dust's13px book-title fallthrough to
Header15 and expanded Lists'15px regular count fallthrough to Caption12. Existing
Label16 scaled to13 and Value14 scaled to15 supply the specimen sizes with no new assets.

The explicit Lists caption face also removes the old4px right reserve, which
shifted books beyond the accepted alignment tolerance. The new caption retains
its full ink and the specimen's right edge.
