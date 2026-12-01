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
```

These patches target feature heads 303fa0ff, 0cc169e8 and 7f49cab8 respectively;
apply only the patch for that PR. They remove duplicated spacing arithmetic,
without changing actions or service interfaces. Verification applies them only
in local scratch merges; feature PR branches are never pushed.
