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
