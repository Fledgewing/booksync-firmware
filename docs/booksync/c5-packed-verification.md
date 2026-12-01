# C5 verification after lossless glyph packing

PR #122 is stacked on unmerged #130 `b735ff767de190522463a8bc78a19ca955803a45`. Application, assets and all build/capture evidence use `38b537e84136c85d7fe761d13fa684555ca2bfe9`; the following receipt commit changes documentation only. No C5 runtime code, assertions, guards or shared typography were changed for this rebase.

## Complete host suite

```sh
python3 tools/test/test-c5-host.py
```

The command runs whole executables and suites without case filters. Prerequisites: CMake, C++ compiler, Python/fontTools. Use `--font-python /path/to/venv/bin/python` when fontTools is in a separate environment. `--build-dir` and `--out` redirect build/evidence directories.

**138 cases pass**: Recovery/store/Storage 19, Index 52, shared buttons 10, boundary rejection 23, CI harness 9, size 10, size-report 4, font subset 5, shared tables 4, compact glyphs 2. Server boundary, isolated UI header/object/link closure and two offline service boots also pass. No stale assertions or production bugs were found; no tests were deleted, skipped or weakened. Compact-font tests check all 42 faces through the production decoder against canonical metrics, bitmap bytes, coverage and all kerning pairs.

Exact run command, per-suite counts and logs: `validation/complete-host/`. This supersedes the earlier focused-test command in older receipts.

## Capture identity

Regenerated with unchanged PR #129 generator ab56eca3, exact #130 before build, and all three owner simulator profiles. **448 of 454 compared PNG/PGM files are byte-identical**, including all 36 mapped owner PNGs and every controlled-capacity Storage/Back frame. Six intermediate real-HAL Storage PGM frames differ only in host free-space digits (roughly 405 GB → 368 GB). Their strict re-audit, exact values and full before/after images are in `validation/storage-disk-change/`; every pixel outside the capacity sentence is identical. No row verdict changes. Hashes and the complete comparison list: `validation/capture-identity.json`.

Previous delivery: `8fdd6e9dbb10836e3078574e176cb21cf48eae35`; previous tested source: `47e29c34d299c9ce0e109f38a18004ae8f5525ae`; preserved gallery: `/Users/temporalis/booksync-review/captures/all/pr122-before-b735-8fdd6e9d/`. Current gallery: `/Users/temporalis/booksync-review/captures/all/pr122/index.html`.

The previous strict acceptance audit still applies: **7 matches / 5 differs / 0 blocked**. Remaining differences are the unchanged shared 16px/700 action-density threshold misses in diagnostics, export-done, export-failed, first-run and recovery-active. Their causes and calibrated crops remain in [the every-row review](c5-parity-review.md) and gallery validation evidence. No new wraps, clipping, focus or weight changes are introduced by metric packing.

Live gallery scenarios, normal-reboot checks, nine supplemental Storage/modal-Back modes and shared component/legibility probes pass on all three profiles.

## Firmware and reserves

Each of `default`, `x4-pro`, `x4-classic` passes `pio run -e <profile> -j 8` followed by `python3 tools/ci/measure.py <profile>`. Unchanged partition, map, retired-writer, emitted C5 frame and reserve gates pass.

| Profile | Binary bytes | Bytes free | Linked static RAM |
| --- | ---: | ---: | ---: |
| X3/C3 | 6,389,072 | 164,528 | 93,900 |
| X4 Pro | 6,323,952 | 229,648 | 157,248 |
| X4 Classic | 6,037,712 | 515,888 | 153,552 |

X3 is **33,456 B above** the unchanged **131,072 B floor**. Evidence: `validation/packed-build/firmware.json` plus each profile's binaries, maps, hashes, frame reports and logs. Static RAM is linked data/BSS, not runtime heap or whole-call-chain stack.

No devices, merges, releases, other PR branch edits, SDK/Orbify pin changes or upstream posts. Hardware follow-up remains the manual restart-report/Storage/Back/retry/basic-mode path in [the service receipt](c5-recovery.md); no hardware validation is claimed.
