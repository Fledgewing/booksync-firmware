# F20 finish recovery parity

Base: `06e66e2fd`. Before implementation all nine variants are missing. No recovery UI exists; the renderer entry is missing. The existing worker-only service is `src/booksync/services/Finish.cpp`; its service is reused unchanged.

## Prior work audit

Checked local `feat/*` and `checkpoint/*` branches and all 120 available PRs with `gh pr list -R Fledgewing/booksync-firmware --state all --limit 120`. `feat/f20-finish-journal`, merged [#47](https://github.com/Fledgewing/booksync-firmware/pull/47), supplies durable intent/Undo only. No unmerged F20 presentation found. Shared presentation kit from merged #77/#81 is reused.

## Initial audit

Committed before implementation in `58316eba8`: all nine state/device variants were missing. The final gap table below supersedes the initial matrix.

## Exposure and approval

The supplied gallery labels these states NEEDS APPROVAL. Keep physical navigation dormant pending maintainer capture approval and F46 reader integration. The existing SIMULATOR gate permits review without device activation. No finish capability exists in the current Library interface; do not claim one does. Back must retain the parent reading position, and paint must not perform network or storage work.

Captures: outside this repo at `/private/tmp/claude-501/-Users-temporalis/c9178628-fdf5-46d3-a4c3-904de2daad4d/scratchpad/fx/X4-012-UI/captures/par-F20`. Before images will explicitly identify the missing state; a real recovery-screen before capture is impossible because no such screen existed.

## Implemented surface and remaining decision

The renderer is `src/booksync/system/FinishRecoveryScreen.cpp:146`; state copy is selected at lines 151 and 170. Shared control geometry is at line 20, and foreground navigation is at line 52. The default-unavailable Library seam is `src/booksync/interface/Library.h:42`. Physical builds expose no recovery activity: the screen factory and renderer use the existing `SIMULATOR` gate. No server calls, journal access or progress mutation were added to UI.

All three states are now implemented. The sheet preserves the undimmed reader backdrop, heavy top rule, exact recovery wording, secondary Undo only for result-unknown, numbered/square X3 actions, initial Back focus, and Home/Back intent preservation. Captions, heading size and panel padding were iterated against simulator captures.

**D1 — maintainer typography/capture decision:** the HTML specifies Arial/Georgia; the firmware uses its retained Inter/Bitter families. Letterforms and some line breaks differ (notably the first Undo paragraph). Native layout also respects calibrated bezel-safe bounds; X3 uses its actual wider viewport rather than pretending its screen is 480 pixels wide. Approve these native font/profile adaptations in the capture index, or identify the exact approved font assets/layout treatment to use. Do not count these as pixel-identical matches. All nine rows remain review-blocked by D1; none is missing. Device activation and F46 integration remain outside this change.

Final per-row results follow; each capture row has a source-HTML mockup crop, a PNG pair, the reader-with-missing-overlay before image, and an after image. Before images are fixture-reader evidence because no old recovery screen existed; they are not fabricated old recovery UI.

| Mockup id / device | Current firmware drawing | Final verdict | X4 Pro / X3 notes |
|---|---|---|---|
| `result-unknown` / X4 Pro | `src/booksync/system/FinishRecoveryScreen.cpp:146` | differs: native typefaces/profile bounds; D1 approval required. Copy and controls match. | 480×800 Pro; rounded touch controls; visible-page tap returns to book. |
| `result-unknown` / X4 Classic | `src/booksync/system/FinishRecoveryScreen.cpp:146` | differs: native typefaces/profile bounds; D1 approval required. Copy and controls match. | 480×800 Classic: rounded button focus; X3: 528×792 native viewport, numbered square controls; Back initially focused. |
| `result-unknown` / X3 | `src/booksync/system/FinishRecoveryScreen.cpp:146` | differs: native typefaces/profile bounds; D1 approval required. Copy and controls match. | 480×800 Classic: rounded button focus; X3: 528×792 native viewport, numbered square controls; Back initially focused. |
| `undo-pending` / X4 Pro | `src/booksync/system/FinishRecoveryScreen.cpp:146` | differs: native typefaces/profile bounds; D1 approval required. Copy and controls match. | 480×800 Pro; rounded touch controls; visible-page tap returns to book. |
| `undo-pending` / X4 Classic | `src/booksync/system/FinishRecoveryScreen.cpp:146` | differs: native typefaces/profile bounds; D1 approval required. Copy and controls match. | 480×800 Classic: rounded button focus; X3: 528×792 native viewport, numbered square controls; Back initially focused. |
| `undo-pending` / X3 | `src/booksync/system/FinishRecoveryScreen.cpp:146` | differs: native typefaces/profile bounds; D1 approval required. Copy and controls match. | 480×800 Classic: rounded button focus; X3: 528×792 native viewport, numbered square controls; Back initially focused. |
| `previous-unknown` / X4 Pro | `src/booksync/system/FinishRecoveryScreen.cpp:146` | differs: native typefaces/profile bounds; D1 approval required. Copy and controls match. | 480×800 Pro; rounded touch controls; visible-page tap returns to book. |
| `previous-unknown` / X4 Classic | `src/booksync/system/FinishRecoveryScreen.cpp:146` | differs: native typefaces/profile bounds; D1 approval required. Copy and controls match. | 480×800 Classic: rounded button focus; X3: 528×792 native viewport, numbered square controls; Back initially focused. |
| `previous-unknown` / X3 | `src/booksync/system/FinishRecoveryScreen.cpp:146` | differs: native typefaces/profile bounds; D1 approval required. Copy and controls match. | 480×800 Classic: rounded button focus; X3: 528×792 native viewport, numbered square controls; Back initially focused. |

## Verification and resource ownership

`test/simulator/finish_recovery.py` runs each of the three states with Back, Select/tap, outside tap, Home, refusal and Undo. It checks no provider calls from repeated paint, no duplicate/unsafe Undo, retired-lifetime rejection, accepted compensation becoming pending, an actual Home destination, and identical parent activity/pixels after Back. Every action preserves the fixture's native position.

One fallible ActivityManager-owned allocation per opened review sheet is 304 bytes on the Pro native build. There is no new framebuffer or per-frame allocation in this screen. S3 reuses the existing fallible reader serif cache, prepared outside paint; C3 uses retained bitmap fonts. Native allocation size is not ESP32 heap/stack evidence. No new device task, store, credential, transport or EPUB cache layout is introduced.

C3 `default` build and the shared reserve gate pass: image 6,406,208 bytes, app slot free 147,392 bytes, required reserve 131,072 bytes, linked static RAM 92,476 bytes. This measures the image, not runtime heap or stack headroom.

After capture approval and later F46 activation, maintainer hardware acceptance should open each user-requested recovery detail on X4 Pro, check the undimmed last page and correct available actions, return with Back to the same native page/anchor, and use Home/reopen without losing the saved intent. For a lost reply, verify pending reconciliation wording and one durable Undo, never a claimed restoration before confirmation. On X3 check button focus/numbering and all text remains within the usable screen. No EPUB cache reset is needed. No agent accesses devices or serial.

## Final receipts

- 63/63 recovery scenarios pass: 21 each on `x4-pro-simulator`, `x4-classic-simulator`, and `simulator-X3`. All three native builds pass. The new runner is wired into `test/simulator/boot.py`; the broad boot suite was not rerun.
- `pio run -e default -j 6` and `pio run -e x4-pro -j 6` pass on the final production source. Both shared 128 KiB reserve gates pass. X4 Pro: image 6,210,912 bytes; slot free 342,688 bytes; linked static RAM 153,744 bytes.
- UI/server boundary checks pass; 22 rejection tests, UI-only compile/link, and two offline stub boots pass. Touched Python files compile and `git diff --check` passes.
- Capture `verification.json` records source/spec identity, program hashes, native profile dimensions, all 63 cases, and the D1 decision. Each of the nine rows has mockup / before / after PNGs and a pair; the index identifies the missing-overlay fixture baseline explicitly.

Final gap counts: **9 implemented, 0 missing, 0 unqualified visual matches, 9 review-blocked rows under one concrete D1 typography/profile decision.** No device access, upstream write, merge or Orbify pin change.
