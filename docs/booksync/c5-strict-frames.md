# C5 strict application frame preservation

Finding: combined head `6e7ac8547748c030a27565543776626bf0bf8126` rejects LTO on strictly bounded recovery/update translation units.

**Reproduces on #122 alone**, at `c9418a68bf226f2b591f5677c869fb16c4ec2fa5`. The unchanged test first fails on `RecoveryRuntime.cpp`; enumeration using its same middleware and flag generator finds exactly the five C5 files below. No update files appear in the standalone failure set.

## Fix and compiler evidence

Tested build source: `78bd815481d7085632597d9e428b1562715bcc33`. `SyncBuild.py` now also keeps these five C5 translation units outside C3 application LTO, alongside the existing strict cohort. They compile to machine code where their existing `-Werror=stack-usage` limits execute. The final store gate remains separate. This changes the optimization policy to satisfy the contract; no guard, include closure, test assertion, threshold or reserve was changed.

| C5 source | Reproduced alone | Maximum actual C3 frame | Unchanged compiler gate |
| --- | --- | ---: | ---: |
| `src/booksync/services/Recovery.cpp` | yes | 144 B | 256 B |
| `src/booksync/services/StorageStatus.cpp` | yes | 32 B | 256 B |
| `src/booksync/system/RecoveryRuntime.cpp` | yes | 64 B | 256 B |
| `src/booksync/system/RecoveryScreen.cpp` | yes | 352 B | 1024 B |
| `src/booksync/system/StorageScreen.cpp` | yes | 256 B | 1024 B |

All five actual C3 object files have no `.gnu.lto_*` sections and emit ordinary per-source `.su` records. Object hashes, section listings and static frame records are under the external receipt root. No UI source, font, navigation, fixture or simulator behavior changed.

## Checks now passing

Run from the #122 worktree:

```sh
python3 tools/ci/test_harness.py HarnessTests.test_c3_lto_preserves_each_strict_application_frame_gate HarnessTests.test_reading_stack_middleware_has_one_builder_per_source
```

Both unchanged checks pass. The three firmware builds and partition/map/retired-writer/emitted-frame/reserve checks pass:

```sh
PLATFORMIO_CORE_DIR=/Users/temporalis/booksync-review/rb122-firmware-core pio run -e default -j 8
PLATFORMIO_CORE_DIR=/Users/temporalis/booksync-review/rb122-firmware-core python3 tools/ci/measure.py default
PLATFORMIO_CORE_DIR=/Users/temporalis/booksync-review/rb122-firmware-core pio run -e x4-pro -j 8
PLATFORMIO_CORE_DIR=/Users/temporalis/booksync-review/rb122-firmware-core python3 tools/ci/measure.py x4-pro
PLATFORMIO_CORE_DIR=/Users/temporalis/booksync-review/rb122-firmware-core pio run -e x4-classic -j 8
PLATFORMIO_CORE_DIR=/Users/temporalis/booksync-review/rb122-firmware-core python3 tools/ci/measure.py x4-classic
```

Build/measure commands ran in the isolated detached firmware checkout at the tested source above. Later documentation-only commits do not change compiled sources or build policy.

| Profile | Binary bytes | Bytes free | Linked static RAM |
| --- | ---: | ---: | ---: |
| X3/C3 | 6,398,224 | 155,376 | 93,068 |
| X4 Pro | 6,303,776 | 249,824 | 154,592 |
| X4 Classic | 6,017,536 | 536,064 | 150,896 |

The unchanged reserve is 131,072 B; X3 has **24,304 B above** it. Static RAM and compiler frames do not measure runtime heap or whole-call-chain stack usage.

## Gallery preserved

The existing **12 matches / 0 differs / 0 blocked** weight-aware parity gallery is retained. Its index, manifest, image-bound reviews, source provenance, capture receipts and native identities are unchanged; no gallery rerun was needed for this build-only fix.

External evidence: `/Users/temporalis/booksync-review/captures/all/pr122/validation/strict-frame/`. Original failing output is `before.log`; passing output is `after.log`; exact standalone conflicts are `alone-before.json`.

## Exact handoff to #128

The other nine combined conflicts are update-owned and absent from #122’s standalone failure set. Their status on #128 alone was not tested here. In #128’s `src/booksync/server/bookorbit/SyncBuild.py`, preserve the following strict application files outside C3 LTO, alongside the existing preserved cohort. Retain their current compiler gates and all guard tests, then fix any real frame overflow rather than increasing limits:

```python
'system/UpdateFlow.cpp',
'system/UpdateFetch.cpp',
'system/UpdateProof.cpp',
'system/UpdateDescriptor.cpp',
'system/UpdateImage.cpp',
'system/SavedWifi.cpp',
'system/UpdateStage.cpp',
'system/UpdateNative.cpp',
'system/UpdateRuntime.cpp',
```

Do not add exceptions to the strict test or remove stack middleware. Re-run its unchanged strict-frame test and all three firmware/reserve checks on #128; combined validation must be rerun after the independent fixes are integrated. No #128 or combined branch was edited or merged here.

Hardware follow-up only: Settings → Previous restart → Recovery options; export/failure → Storage → Back → Try again, then basic mode and normal restart. UI behavior should be unchanged. No device was accessed and no EPUB cache reset is needed.
