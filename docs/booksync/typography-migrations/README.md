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

The patches target #121 `303fa0ff`, #120 `0cc169e8`, #128 `7f49cab8` and
#125 `1cb542a5`; apply only the patch for that PR. They remove duplicated
spacing arithmetic and use the shared widget header role, without changing
actions or service interfaces. Verification applies them only
in local scratch merges; feature PR branches are never pushed.

#125’s patch maps its compact header adapter to the shared 15px WidgetLabel
role and updates the existing real-pixel title reference accordingly. Keep its
complete-ink fitting and optional Word definition/origin fields when resolving
the Word term/header call sites. Those use the new shared regular 24px serif
and bold 15px roles; neither should return to retained reader/UI faces.
