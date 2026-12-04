# Pending screen consumers

Rebase #117, #120, #121, #125 and #128 onto #130. Preserve their state/controller,
widget ink-fit and cover implementations when resolving overlapping changes.
The Update header API retains #128's disabled Back label during installation.

Main does not yet contain the SavedChanges, ReaderTools or Update controllers.
After rebasing, apply the corresponding reviewable patch to use the shared Flow:

```
git apply docs/booksync/typography-migrations/pr121.patch
git apply docs/booksync/typography-migrations/pr120.patch
git apply docs/booksync/typography-migrations/pr128.patch
git apply docs/booksync/typography-migrations/pr125.patch
```

The patches target #121 `303fa0ff`, #120 `5a9120dd`, #128 `7f49cab8` and
#125 `3be3dbf0`; apply only the patch for that PR. They remove duplicated
spacing arithmetic and use the shared widget header role, without changing
actions or service interfaces. Verification applies them only
in local scratch merges; feature PR branches are never pushed.

#125’s patch maps its compact header adapter to the shared 15px WidgetLabel
role and updates the existing real-pixel title reference accordingly. Keep its
complete-ink fitting and optional Word definition/origin fields when resolving
the Word term/header call sites. Those use the new shared regular 24px serif
and bold 15px roles; neither should return to retained reader/UI faces.

The updated C4 migration preserves its 136px button-keyboard reserve and
explicitly requests the non-interactive paused USB badge. Update installation
keeps its existing plain disabled Back status. These are separate appearances
of the shared header, not changes to either controller’s input gate.

Keep the shared 21px WidgetTitle for unscaled bold book titles; #125 previously
remapped that call to the 18px body face. Reading and Resume select the shared
11px tracked eyebrow and 12px action roles before its generic compact adapter.

When #117 rebases, combine its cached-cover gray replay with #130's numbered
placeholder replay: reset both bounded tile counts in paintFrame, enter the
overlay pass when either is nonzero, and replay both tile lists in each plane.
Preserve #117's bookTitle fallback and catalogHeader helpers alongside the new
paintPlaceholder helper. Keep its serif fallback-cover branch. The local
review merge demonstrates this resolution; do not discard either gray path.
Catalog capture fixtures now read the actual SDL panel after presentIfNeeded,
rather than the restored BW working buffer, and check three flat gray fills
with solid black digits. Keep that fixture update in every consumer.

## Subset and outline follow-up

The current #117, #119, #120, #121, #125 and #128 heads already stack on
`edfb5e600`; the older Flow patches above are historical and should not be
applied twice. Rebase these consumers onto the font/stroke follow-up. Regenerate
BookSync font headers from the shared copy-derived subset when resolving font
asset conflicts; preserve #125's native caption approximation sign.

After stacking #125 `aa2d423ce`, apply `pr125-focus.patch`: its newer WidgetFocus
adapter is absent from main. This keeps its read-only/focus policy and selects
the shared Card and WidgetAction outline tokens. WidgetAction needs a 2px gap
plus 2px stroke; Card needs a 3px gap plus 2px stroke. Their outer radii grow
with their bounds. The patch includes the consumer's focused geometry checks.
Local scratch validation applies it; the #125 branch is never pushed.

#121's interim RoundedSpecimen/TextSpecimen appearances remain compatible:
when resolving its shared-helper conflict, recognize them as rounded/text
controls and route both through drawFocus with the shared ActionKind. Keep its
optional specimenFocus argument so existing C2 calls still compile; it no longer
needs a separate stroke/gap calculation. Preserve its SDL gray capture and
controller-owned initial focus. The scratch merge demonstrates that resolution.


For #125's compact Home header, apply `pr125-status-weight.patch` when rebasing.
Its CSS `.status-time` is 600, while its consumer used the generic caption Bold
700 directly. Measure, align and paint that time with the shared WidgetAction
12px semibold role. Keep the battery caption regular. This consumer adapter is
absent from main; the patch is applied only to the local #125 validation stack.

## Native small text and clock

After stacking #125 `ecbd1530d`, apply `pr125-native-small-text.patch`. It replaces
its local 12px-caption downsampling with the shared native pixel resolver and
keeps its complete-ink baseline fitting. Year main captions
are 10px, expanded detail 12px, expanded legend 11px, and chart labels use
native 8px, matching f40w CSS.
The clock uses the shared 34px semibold digits/colon-only subset, including
CSS -0.04em tracking. Unknown clock states retain the general text face.
Apply only in the consumer after rebasing; verification uses a scratch branch.

Expanded Year detail measures the native caption and keeps the CSS right edge;
the consumer regression checks that edge as well as the separate age band.
