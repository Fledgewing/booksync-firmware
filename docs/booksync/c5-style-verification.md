# C5 public-style integration verification

PR #122 stacked on unmerged #130 `30303c1cbe03bb4ede38e9ceba923142ebbcd366`. Application, simulator and firmware source: `1aa49e05ad2ba84184f85aaff6bc5de436dff6db`. The subsequent receipt commit is documentation only.

Rebase resolution preserves #130's public Style.h and shared font/include inventory plus C5's Recovery/Storage entries. Four superseded C5 shared-typography/exemption commits were dropped; no guard, rejection fixture or shared typography change remains relative to #130. The documented complete host command now explicitly invokes all three guard commands, including the standalone Library contract. No runtime code or geometry assertion fix was required.

## Requested checks, separately

| Item | Command / scope | Result |
| --- | --- | --- |
| (a) | `python3 tools/test/test-ui-boundary.py` | PASS, zero errors; all 22 upstream rejection cases, isolated compile/link and two boots pass. |
| (b) | `python3 tools/test/test-server-boundary.py` | PASS, zero errors. |
| (c) | `python3 tools/test/test-library-contract.py` | PASS, zero errors; isolated headers/objects/link and two offline boots. |
| (d) | `python3 tools/test/test-c5-host.py` | PASS, all 137 cases, all suites/executables unfiltered; explicitly includes (a)-(c). |
| (e) | Three-profile parity gallery + reboot/Back/Storage/presentation probes | PASS; mapped row pixels identical, real-HAL capacity-only changes reviewed below. |
| (f) | `pio run -e <profile> -j 8` then `python3 tools/ci/measure.py <profile>` for default, x4-pro, x4-classic | PASS; partition/map/retired-writer/emitted-frame/reserve gates unchanged. |


Complete host prerequisites: CMake, C++ compiler, Python/fontTools. The documented command uses `--font-python /path/to/venv/bin/python` when fontTools is in a separate environment; `--build-dir`/`--out` select evidence locations. Every C5 executable and supporting Python suite runs whole, with no case filters or disabled tests.

**137 cases** = Recovery/store/Storage 19 + Index 52 + shared buttons 10 + upstream boundary rejection 22 + CI harness 9 + size 10 + size-report 4 + font subset 5 + shared tables 4 + compact glyphs 2. The previous 138-case total included one C5 private-style-header allowance case from the obsolete exemption commit. That whole commit is superseded by #130's public interface and is absent from the stack; the upstream 22-case rejection file is byte-for-byte unchanged. Standalone guards/contract also pass separately; (c) runs again explicitly inside the full command. No case filter or test skip is used.

Exact commands/results: `validation/guards.json`, `validation/complete-host/results.json` and adjacent logs. Font decoder tests compare all 42 registered faces' metrics, bitmap bytes, coverage and all kerning pairs.

## Capture identity

All **36/36 mapped owner PNGs are byte-identical** to previous delivery 22454c76 (tested source 38b537e8). Across the compared gallery PNG/PGM files, **448/454 are byte-identical**. The 6 changed intermediate Storage frames show only the real host filesystem's changed free-capacity text; full before/after frames and strict review are in `validation/live-capacity-review/`. Controlled-capacity Storage states and Back frames are identical. No row verdict changes: **7 matches / 5 differs / 0 blocked**.

Fresh gallery: `/Users/temporalis/booksync-review/captures/all/pr122/index.html`; previous gallery: `/Users/temporalis/booksync-review/captures/all/pr122-before-30303c1c-22454c76/`. Generator #129 ab56eca3 and pinned Orbify c8c514c5 are unchanged. Before frames use a newly built exact #130 baseline. Hashes/complete comparison: `validation/capture-identity.json`; runner and native build receipts bind executable hashes/source.

The five unchanged differences are the shared 16px/700 action-density misses in diagnostics (Pro Save 0.787x), export-done (Pro Done 0.747x), export-failed (Pro Try 0.693x, X3 0.778x, Classic 0.791x), first-run (Pro Use 0.744x), recovery-active (Pro Home 0.760x). See [every-row audit](c5-parity-review.md). No local weight override is introduced and #130 is not edited.

## Firmware and reserves

| Profile | Binary bytes | Bytes free | Linked static RAM |
| --- | ---: | ---: | ---: |
| X3/C3 | 6,389,072 | 164,528 | 93,900 |
| X4 Pro | 6,323,952 | 229,648 | 157,248 |
| X4 Classic | 6,037,696 | 515,904 | 153,552 |

X3 is **33,456 B above** its unchanged **131,072 B floor**. Binaries, maps, hashes, compiler-frame evidence and logs: `validation/style-build/`. Static RAM is linked data/BSS, not runtime heap or whole-call-chain stack.

No devices, merges, releases, other feature-branch edits, SDK/Orbify pin changes or upstream posts. Hardware follow-up remains the manual report/Storage/Back/retry/basic-mode path; no device verification is claimed.
