# C2 validation on the public Style boundary

PR #121 is rebased on unmerged #130
`30303c1cbe03bb4ede38e9ceba923142ebbcd366`. Geometry comes from public
`booksync/interface/Style.h`, with #130's retained compatibility wrapper.

## Separate required results

| Step | Command/check | Result |
| --- | --- | --- |
| (a) | `python3 tools/test/test-ui-boundary.py` | PASS, zero errors; all 22 base rejection cases, isolated UI compile/link and two offline boots |
| (b) | `python3 tools/test/test-server-boundary.py` | PASS, zero errors |
| (c) | `python3 tools/test/test-library-contract.py` | PASS, zero errors; isolated UI compile/link and two offline boots |
| (d) | Complete BookSync host suite | PASS: 117 executables exercised, 2,339 CTest entries, 52 additional Python cases, five local HTTP scenarios, zero skips |
| (e) | Three live nine-state capture runners | PASS: all 27 PNGs and 27 raw PGM frames byte-identical to previous PR head `7f172f14e` |
| (f) | X3, Pro and Classic firmware/reserve checks | PASS: all three builds and partition/reserve/map/retired-writer/frame gates |

The documented complete command explicitly includes all three canonical guards:

```sh
python3 tools/test/test-c2-host.py --build-dir ~/booksync-review/rb121-host --out ~/booksync-review/logs/pr121-full-host
```

It discovers every BookSync host/shared-action executable and registered case,
checks executable coverage, runs the unregistered HTTP fixture's five local
modes, and runs geometry, CI parser/harness and all-registered compact-font
suites. CTest 3.29+ is required. No case-name subset or skipped tests is used.

## Rebase and boundary fixes

Dropped four obsolete C2 font-inventory commits now covered by #130, plus the
two old private-style guard/shim commits. `boundary.py`, all base rejection
fixtures and their tests are byte-identical to #130; no exemptions were added.
C2 uses its own properly classified interfaces/services/bridge files, and the
shared Continue renderer now imports the public Style interface. Inventory
conflicts kept #130's refreshed shared classifications/include lists.

The isolated contract's only C2-specific additions remain its real
`SavedChanges.cpp` and `SettingsGeneration.cpp` dependencies. There is no private
component-header shim. The previous 23rd guard case belonged to the dropped
private-style workaround; all 22 unchanged base cases run and pass. The complete
host command now invokes (a), (b) and (c) explicitly rather than substituting a
source scan for (a).

No new production fix or assertion change was needed this round. #130 supplies
the current approved Resume assertions, and C2 retains its non-vacuous control
presence checks for the five size variants.

## Capture identity and row verdicts

All 27 native PNGs and all 27 raw PGM frames match the previous owning PR
captures byte-for-byte. All mockup hashes also match. No changed row requires a
strict re-audit, and the prior hash-bound visual verdicts remain **9 matches /
0 differs / 0 blocked** under `~/booksync-review/acceptance.md`.

| Row | Verdict |
| --- | --- |
| queue-status | matches |
| queue-near | matches |
| queue-full | matches |
| queue-reconcile | matches |
| queue-recovered | matches |
| downgrade | matches |
| reset-confirm | matches |
| reset-failed | matches |
| reset-done | matches |

Per-row/profile paths and before/after hashes are in
`validation/capture-identity.json`. Previous captures are preserved at
`pr121-before-30303/`. New-base Home before images are explicitly labeled
navigation baselines because #130 lacks C2 routes.

## Firmware and evidence

| Firmware | Image bytes | Free app-slot bytes | Above reserve bytes | Static RAM bytes | Reserve/map/frame gates |
| --- | ---: | ---: | ---: | ---: | --- |
| `default` | 6,385,568 | 168,032 | 36,960 | 94,412 | PASS |
| `x4-pro` | 6,319,584 | 234,016 | 102,944 | 157,768 | PASS |
| `x4-classic` | 6,033,488 | 520,112 | 389,040 | 154,056 | PASS |

The minimum free reserve remains 131,072 bytes; no budgets were relaxed. These
are compiler/link results, not measured device heap/stack margins.

Gallery: `~/booksync-review/captures/all/pr121/index.html`.
Firmware/native program source: `16bea383f9433c98eeab59e4ee115cabc4137663`.
Capture receipt/index and full-command head:
`05de24992660736b5fd1bca6f43f08d4cadeca6d`.
Later changes are documentation only, with identical production source/config.
Unmodified gallery tool #129: `ab56eca3f75e9fea8970969e069369e2350bcf36`.
Mockups: Orbify `c8c514c5feb7a77d5e68748cb1677024d670465d`,
`docs/design/booksync-firmware/mockups.html`.

Separate (a)-(c) logs, `required-checks.json`, guard hashes in
`guard-integrity.json`, complete host logs/JUnit/inventories, program/scenario
receipts, raw captures/PNGs and firmware inputs/hashes remain in `validation/`.
The host summary confirms every executable is exercised and zero tests skip.

The settings-only reset, preserved native preferences/credentials/data and
Library-only UI contract remain unchanged. Maintainer hardware follow-up only:
Settings → Saved changes, counts/actions/Back, sync cancellation and saved
reading; Reset BookSync settings, Keep/Cancel/storage-failure/retry/reboot and
protected-data preservation. No cache reset needed. No devices, flashing,
releases, merges, upstream PR/issues/comments or Orbify pin changes were used.
