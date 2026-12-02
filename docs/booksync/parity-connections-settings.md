# B1–B5 and F37a parity audit

Baseline: `origin/main` `06e66e2fd95ea2be5d3dc6e419067233e1431135`; SDK `f7fa9b6871192ea27d8aa37a03beaa749462c3ab`.
Spec: Orbify `origin/feature/0.12.1` at `c8c514c5feb7a77d5e68748cb1677024d670465d`, `docs/design/booksync-firmware/mockups.html`, including recorded Q1–Q7. Review stamps are provenance, not product UI.

## Reuse audit (before implementation/build)

Inspected local `feat/*`, `checkpoint/*` branches and all 111 PRs returned by `gh pr list -R Fledgewing/booksync-firmware --state all --limit 120` on 2026-11-29. No open PR was returned. Relevant merged work: [#77 presentation kit](https://github.com/Fledgewing/booksync-firmware/pull/77), [#81 account/upgrade FK migration](https://github.com/Fledgewing/booksync-firmware/pull/81), [#39 service picker](https://github.com/Fledgewing/booksync-firmware/pull/39), [#48 account](https://github.com/Fledgewing/booksync-firmware/pull/48), [#59 account confirmation](https://github.com/Fledgewing/booksync-firmware/pull/59), [#57 reminder Settings](https://github.com/Fledgewing/booksync-firmware/pull/57), [#44 upgrade notice](https://github.com/Fledgewing/booksync-firmware/pull/44), [#38 update policy](https://github.com/Fledgewing/booksync-firmware/pull/38), and [#68 device bridge](https://github.com/Fledgewing/booksync-firmware/pull/68). Reuse their bounded controllers, kit and scenarios; do not duplicate them. Relevant branch-only commits were inspected with `git log --all --not origin/main -- <screen files>`; these are historical copies of integrated features, not a completed B1–B5 service/UI slice.

`Bootstrap.cpp` HomeSettingsActivity belongs to fx-HOMEMENU012. Network ownership belongs to fx-WIFI012. This slice must avoid overwriting either worker.

## Screen/state inventory

Presentation matches below are a visual audit, not maintainer approval. Production reachability remains a separate condition. Missing interfaces are listed explicitly; native activities are not counted as BookSync parity. No missing screen is represented by a fabricated simulator screenshot.

| Mockup/state | Firmware drawing entry | Verdict | X4 Pro and X3 notes / prerequisite |
| --- | --- | --- | --- |
| `wifi-list` — Wi-Fi | src/activities/network/WifiSelectionActivity.cpp:1206 (native, not BookSync parity) | blocked C1: owned BookSync screen/service path missing | Pro: touch; X3: text/buttons.  C1 |
| `wifi-empty` — No networks found | src/activities/network/WifiSelectionActivity.cpp:1206 (native, not BookSync parity) | blocked C1: owned BookSync screen/service path missing | Pro: touch; X3: text/buttons.  C1 |
| `wifi-scan` — Looking for networks | src/activities/network/WifiSelectionActivity.cpp:1206 (native, not BookSync parity) | blocked C1: owned BookSync screen/service path missing | Pro: touch; X3: text/buttons.  C1 |
| `wifi-hidden` — Other network | src/activities/network/WifiSelectionActivity.cpp:1206 (native, not BookSync parity) | blocked C1: owned BookSync screen/service path missing | Pro: touch; X3: text/buttons.  C1 |
| `wifi-password` — Wi-Fi password | src/activities/network/WifiSelectionActivity.cpp:1206 (native, not BookSync parity) | blocked C1: owned BookSync screen/service path missing | Pro: touch; X3: text/buttons.  C1 |
| `wifi-joining` — Connecting | src/activities/network/WifiSelectionActivity.cpp:1206 (native, not BookSync parity) | blocked C1: owned BookSync screen/service path missing | Pro: touch; X3: text/buttons.  C1 |
| `wifi-save` — Save this password? | src/activities/network/WifiSelectionActivity.cpp:1206 (native, not BookSync parity) | blocked C1: owned BookSync screen/service path missing | Pro: touch; X3: text/buttons.  C1 |
| `wifi-ready` — Wi-Fi connected | src/activities/network/WifiSelectionActivity.cpp:1206 (native, not BookSync parity) | blocked C1: owned BookSync screen/service path missing | Pro: touch; X3: text/buttons.  C1 |
| `wifi-failed` — Could not connect | src/activities/network/WifiSelectionActivity.cpp:1206 (native, not BookSync parity) | blocked C1: owned BookSync screen/service path missing | Pro: touch; X3: text/buttons.  C1 |
| `wifi-captive` — This network needs a web sign-in | src/activities/network/WifiSelectionActivity.cpp:1206 (native, not BookSync parity) | blocked C1: owned BookSync screen/service path missing | Pro: touch; X3: text/buttons.  C1 |
| `wifi-forget` — Forget this network? | src/activities/network/WifiSelectionActivity.cpp:1206 (native, not BookSync parity) | blocked C1: owned BookSync screen/service path missing | Pro: touch; X3: text/buttons.  C1 |
| `private-off` — Private connection | missing | blocked C1: owned BookSync screen/service path missing | Pro: touch; X3: text/buttons.  C1 |
| `pair-loading` — Getting sign-in ready | missing | blocked C1: owned BookSync screen/service path missing | Pro: touch; X3: text/buttons.  C1 |
| `pair-scan` — Pair this reader | missing | blocked C1: owned BookSync screen/service path missing | Pro: touch; X3: text/buttons.  C1 |
| `pair-connected` — Reader paired | missing | blocked C1: owned BookSync screen/service path missing | Pro: touch; X3: text/buttons.  C1 |
| `pair-failed` — Pairing did not finish | missing | blocked C1: owned BookSync screen/service path missing | Pro: touch; X3: text/buttons.  C1 |
| `pair-expired` — Sign-in has expired | missing | blocked C1: owned BookSync screen/service path missing | Pro: touch; X3: text/buttons.  C1 |
| `relay` — Connection route | missing | blocked C1: owned BookSync screen/service path missing | Pro: touch; X3: text/buttons.  C1 |
| `relay-regions` — Choose a region | missing | blocked C1: owned BookSync screen/service path missing | Pro: touch; X3: text/buttons.  C1 |
| `relay-empty` — Regions not saved yet | missing | blocked C1: owned BookSync screen/service path missing | Pro: touch; X3: text/buttons.  C1 |
| `private-logout` — Unpair this reader? | missing | blocked C1: owned BookSync screen/service path missing | Pro: touch; X3: text/buttons.  C1 |
| `private-repair` — Reader unpaired | missing | blocked C1: owned BookSync screen/service path missing | Pro: touch; X3: text/buttons.  C1 |
| `network-wait` — Connecting safely | missing | blocked C1: owned BookSync screen/service path missing | Pro: touch; X3: text/buttons.  C1 |
| `network-refused` — Connect after reading | missing | blocked C1: owned BookSync screen/service path missing | Pro: touch; X3: text/buttons.  C1 |
| `network-recover` — Connection could not start | missing | blocked C1: owned BookSync screen/service path missing | Pro: touch; X3: text/buttons.  C1 |
| `pair-checking` — Checking approval | missing | blocked C1: owned BookSync screen/service path missing | Pro: touch; X3: text/buttons.  C1 |
| `pair-unapproved` — Not approved yet | missing | blocked C1: owned BookSync screen/service path missing | Pro: touch; X3: text/buttons.  C1 |
| `pair-no-wifi` — Connect to Wi-Fi first | missing | blocked C1: owned BookSync screen/service path missing | Pro: touch; X3: text/buttons.  C1 |
| `upgrade-notice` — Welcome to BookSync 0.12 | src/booksync/system/Bootstrap.cpp:3594 | matches: presentation and existing route; maintainer capture approval pending | Pro: touch; X3: text/buttons.   |
| `queue-status` — Saved changes | missing | blocked C2: owned BookSync screen/service path missing | Pro: touch; X3: text/buttons.  C2 |
| `queue-near` — Saved changes are nearly full | missing | blocked C2: owned BookSync screen/service path missing | Pro: touch; X3: text/buttons.  C2 |
| `queue-full` — No room for more saved changes | missing | blocked C2: owned BookSync screen/service path missing | Pro: touch; X3: text/buttons.  C2 |
| `queue-reconcile` — Checking saved changes | missing | blocked C2: owned BookSync screen/service path missing | Pro: touch; X3: text/buttons.  C2 |
| `reset-confirm` — Reset BookSync settings? | missing | blocked C2: owned BookSync screen/service path missing | Pro: touch; X3: text/buttons.  C2 |
| `downgrade` — Older software may miss changes | missing | blocked C2: owned BookSync screen/service path missing | Pro: touch; X3: text/buttons.  C2 |
| `reset-done` — Settings restored | missing | blocked C2: owned BookSync screen/service path missing | Pro: touch; X3: text/buttons.  C2 |
| `reset-failed` — Settings could not be restored | missing | blocked C2: owned BookSync screen/service path missing | Pro: touch; X3: text/buttons.  C2 |
| `queue-recovered` — Saved changes have room again | missing | blocked C2: owned BookSync screen/service path missing | Pro: touch; X3: text/buttons.  C2 |
| `update-ready` — Update ready | missing | blocked C3: owned BookSync screen/service path missing | Pro: touch; X3: text/buttons.  C3 |
| `update-download` — Downloading update | missing | blocked C3: owned BookSync screen/service path missing | Pro: touch; X3: text/buttons.  C3 |
| `update-check` — Checking update | missing | blocked C3: owned BookSync screen/service path missing | Pro: touch; X3: text/buttons.  C3 |
| `update-space` — Not enough space for the update | missing | blocked C3: owned BookSync screen/service path missing | Pro: touch; X3: text/buttons.  C3 |
| `update-network` — Download stopped | missing | blocked C3: owned BookSync screen/service path missing | Pro: touch; X3: text/buttons.  C3 |
| `update-deferred` — Install when you are ready | missing | blocked C3: owned BookSync screen/service path missing | Pro: touch; X3: text/buttons.  C3 |
| `update-confirm` — Install and restart? | missing | blocked C3: owned BookSync screen/service path missing | Pro: touch; X3: text/buttons.  C3 |
| `update-install` — Installing update | missing | blocked C3: owned BookSync screen/service path missing | Pro: touch; X3: text/buttons.  C3 |
| `update-restart` — Restarting | missing | blocked C3: owned BookSync screen/service path missing | Pro: touch; X3: text/buttons.  C3 |
| `update-signature` — This update cannot be trusted | missing | blocked C3: owned BookSync screen/service path missing | Pro: touch; X3: text/buttons.  C3 |
| `update-root` — Update trust could not be checked | missing | blocked C3: owned BookSync screen/service path missing | Pro: touch; X3: text/buttons.  C3 |
| `update-board` — This update is for another reader | missing | blocked C3: owned BookSync screen/service path missing | Pro: touch; X3: text/buttons.  C3 |
| `update-layout` — This update does not fit this reader | missing | blocked C3: owned BookSync screen/service path missing | Pro: touch; X3: text/buttons.  C3 |
| `update-interrupted` — Update did not finish | missing | blocked C3: owned BookSync screen/service path missing | Pro: touch; X3: text/buttons.  C3 |
| `update-rollback` — Return to the previous version? | missing | blocked C3: owned BookSync screen/service path missing | Pro: touch; X3: text/buttons.  C3 |
| `update-no-rollback` — Previous version unavailable | missing | blocked C3: owned BookSync screen/service path missing | Pro: touch; X3: text/buttons.  C3 |
| `update-success` — Update complete | missing | blocked C3: owned BookSync screen/service path missing | Pro: touch; X3: text/buttons.  C3 |
| `update-rollback-progress` — Starting the previous version | missing | blocked C3: owned BookSync screen/service path missing | Pro: touch; X3: text/buttons.  C3 |
| `display` — Screen and display | src/booksync/system/SettingsControlScreen.cpp:358 (Library-owned; services tested before UI) | decision C4: implemented/live; Pro sunlight boost capability is unavailable; accept label or approve HAL support | Pro: touch; X3: text/buttons.  C4 |
| `calibration` — Screen edges | src/booksync/system/SettingsControlScreen.cpp:358 (Library-owned; services tested before UI) | closed C4: service + live transitions/Back + capture; see parity-c4.md for gates and integration approval | Pro: touch; X3: text/buttons.  C4 |
| `calibration-fail` — Screen edges were not saved | src/booksync/system/SettingsControlScreen.cpp:358 (Library-owned; services tested before UI) | closed C4: service + live transitions/Back + capture; see parity-c4.md for gates and integration approval | Pro: touch; X3: text/buttons.  C4 |
| `calibration-reset` — Restore screen edges? | src/booksync/system/SettingsControlScreen.cpp:358 (Library-owned; services tested before UI) | closed C4: service + live transitions/Back + capture; see parity-c4.md for gates and integration approval | Pro: touch; X3: text/buttons.  C4 |
| `rules` — Reading lines | src/booksync/system/SettingsControlScreen.cpp:358 (Library-owned; services tested before UI) | closed C4: service + live transitions/Back + capture; see parity-c4.md for gates and integration approval | Pro: touch; X3: text/buttons.  C4 |
| `font-assets` — Fonts on this reader | src/booksync/system/FontAssetsScreen.cpp:230 (Library-owned; services tested before UI) | closed C4: service + live transitions/Back + capture; see parity-c4.md for gates and integration approval | Pro: touch; X3: text/buttons.  C4 |
| `font-loading` — Preparing font | src/booksync/system/FontAssetsScreen.cpp:230 (Library-owned; services tested before UI) | closed C4: service + live transitions/Back + capture; see parity-c4.md for gates and integration approval | Pro: touch; X3: text/buttons.  C4 |
| `font-error` — This font could not be opened | src/booksync/system/FontAssetsScreen.cpp:230 (Library-owned; services tested before UI) | closed C4: service + live transitions/Back + capture; see parity-c4.md for gates and integration approval | Pro: touch; X3: text/buttons.  C4 |
| `shortcuts` — Button shortcuts | src/booksync/system/SettingsControlScreen.cpp:358 (Library-owned; services tested before UI) | closed C4: service + live transitions/Back + capture; see parity-c4.md for gates and integration approval | Pro: touch; X3: text/buttons.  C4 |
| `shortcut-choice` — Hold the Back button | src/booksync/system/SettingsControlScreen.cpp:358 (Library-owned; services tested before UI) | closed C4: service + live transitions/Back + capture; see parity-c4.md for gates and integration approval | Pro: touch; X3: text/buttons.  C4 |
| `light-schedule` — Light schedule | src/booksync/system/SettingsControlScreen.cpp:358 (Library-owned; services tested before UI) | closed C4: service + live transitions/Back + capture; see parity-c4.md for gates and integration approval | Pro: touch; X3: text/buttons. X4 Pro frontlight only; X3 must not offer schedule controls. C4 |
| `light-clock` — Set the time first | src/booksync/system/SettingsControlScreen.cpp:358 (Library-owned; services tested before UI) | closed C4: service + live transitions/Back + capture; see parity-c4.md for gates and integration approval | Pro: touch; X3: text/buttons. X4 Pro frontlight only; X3 must not offer schedule controls. C4 |
| `pin-settings` — Settings lock | src/booksync/system/SettingsSecurityScreen.cpp:246 (Library-owned; services tested before UI) | closed C4: service + live transitions/Back + capture; see parity-c4.md for gates and integration approval | Pro: touch; X3: text/buttons.  C4 |
| `pin-new` — Choose a settings code | src/booksync/system/SettingsSecurityScreen.cpp:246 (Library-owned; services tested before UI) | closed C4: service + live transitions/Back + capture; see parity-c4.md for gates and integration approval | Pro: touch; X3: text/buttons.  C4 |
| `pin-repeat` — Enter the code again | src/booksync/system/SettingsSecurityScreen.cpp:246 (Library-owned; services tested before UI) | closed C4: service + live transitions/Back + capture; see parity-c4.md for gates and integration approval | Pro: touch; X3: text/buttons.  C4 |
| `pin-unlock` — Unlock settings | src/booksync/system/SettingsSecurityScreen.cpp:246 (Library-owned; services tested before UI) | closed C4: service + live transitions/Back + capture; see parity-c4.md for gates and integration approval | Pro: touch; X3: text/buttons.  C4 |
| `pin-wrong` — That code did not match | src/booksync/system/SettingsSecurityScreen.cpp:246 (Library-owned; services tested before UI) | closed C4: service + live transitions/Back + capture; see parity-c4.md for gates and integration approval | Pro: touch; X3: text/buttons.  C4 |
| `pin-remove` — Remove the settings code? | src/booksync/system/SettingsSecurityScreen.cpp:246 (Library-owned; services tested before UI) | closed C4: service + live transitions/Back + capture; see parity-c4.md for gates and integration approval | Pro: touch; X3: text/buttons.  C4 |
| `pin-forgot` — Forgot your settings code? | src/booksync/system/SettingsSecurityScreen.cpp:246 (Library-owned; services tested before UI) | decision C4: implemented/live Back-only; verified recovery authority/protocol is unspecified (Q4) | Pro: touch; X3: text/buttons.  C4 |
| `usb-confirm` — Use the card on a computer? | src/booksync/system/CardControlScreen.cpp:374 (Library-owned; services tested before UI) | closed C4: service + live transitions/Back + capture; see parity-c4.md for gates and integration approval | Pro: touch; X3: text/buttons. Pro/Classic HAL USB capability; X3 must not offer card sharing. C4 |
| `usb-prepare` — Preparing card transfer | src/booksync/system/CardControlScreen.cpp:374 (Library-owned; services tested before UI) | closed C4: service + live transitions/Back + capture; see parity-c4.md for gates and integration approval | Pro: touch; X3: text/buttons. Pro/Classic HAL USB capability; X3 must not offer card sharing. C4 |
| `usb-wait` — Connect your computer | src/booksync/system/CardControlScreen.cpp:374 (Library-owned; services tested before UI) | closed C4: service + live transitions/Back + capture; see parity-c4.md for gates and integration approval | Pro: touch; X3: text/buttons. Pro/Classic HAL USB capability; X3 must not offer card sharing. C4 |
| `usb-active` — Computer is using the card | src/booksync/system/CardControlScreen.cpp:374 (Library-owned; services tested before UI) | closed C4: service + live transitions/Back + capture; see parity-c4.md for gates and integration approval | Pro: touch; X3: text/buttons. Pro/Classic HAL USB capability; X3 must not offer card sharing. C4 |
| `usb-disconnect` — Has the computer ejected the card? | src/booksync/system/CardControlScreen.cpp:374 (Library-owned; services tested before UI) | closed C4: service + live transitions/Back + capture; see parity-c4.md for gates and integration approval | Pro: touch; X3: text/buttons. Pro/Classic HAL USB capability; X3 must not offer card sharing. C4 |
| `usb-failure` — Card transfer could not start | src/booksync/system/CardControlScreen.cpp:374 (Library-owned; services tested before UI) | closed C4: service + live transitions/Back + capture; see parity-c4.md for gates and integration approval | Pro: touch; X3: text/buttons. Pro/Classic HAL USB capability; X3 must not offer card sharing. C4 |
| `usb-return` — Returning to your books | src/booksync/system/CardControlScreen.cpp:374 (Library-owned; services tested before UI) | closed C4: service + live transitions/Back + capture; see parity-c4.md for gates and integration approval | Pro: touch; X3: text/buttons. Pro/Classic HAL USB capability; X3 must not offer card sharing. C4 |
| `sd-missing` — Card not found | src/booksync/system/CardControlScreen.cpp:374 (Library-owned; services tested before UI) | closed C4: service + live transitions/Back + capture; see parity-c4.md for gates and integration approval | Pro: touch; X3: text/buttons.  C4 |
| `sd-readonly` — Card cannot be changed | src/booksync/system/CardControlScreen.cpp:374 (Library-owned; services tested before UI) | closed C4: service + live transitions/Back + capture; see parity-c4.md for gates and integration approval | Pro: touch; X3: text/buttons.  C4 |
| `sd-full` — Card is full | src/booksync/system/CardControlScreen.cpp:374 (Library-owned; services tested before UI) | closed C4: service + live transitions/Back + capture; see parity-c4.md for gates and integration approval | Pro: touch; X3: text/buttons.  C4 |
| `dictionary-list` — Dictionary | src/booksync/system/ReaderToolsScreen.cpp:527 (Library-owned; services tested before UI) | closed C4: service + live transitions/Back + capture; see parity-c4.md for gates and integration approval | Pro: touch; X3: text/buttons.  C4 |
| `dictionary-empty` — No dictionary on this card | src/booksync/system/ReaderToolsScreen.cpp:527 (Library-owned; services tested before UI) | closed C4: service + live transitions/Back + capture; see parity-c4.md for gates and integration approval | Pro: touch; X3: text/buttons.  C4 |
| `dictionary-lookup` — Looking up “lantern” | src/booksync/system/ReaderToolsScreen.cpp:527 (Library-owned; services tested before UI) | closed C4: service + live transitions/Back + capture; see parity-c4.md for gates and integration approval | Pro: touch; X3: text/buttons.  C4 |
| `dictionary-no-match` — No definition found | src/booksync/system/ReaderToolsScreen.cpp:527 (Library-owned; services tested before UI) | closed C4: service + live transitions/Back + capture; see parity-c4.md for gates and integration approval | Pro: touch; X3: text/buttons.  C4 |
| `dictionary-error` — Dictionary could not be read | src/booksync/system/ReaderToolsScreen.cpp:527 (Library-owned; services tested before UI) | closed C4: service + live transitions/Back + capture; see parity-c4.md for gates and integration approval | Pro: touch; X3: text/buttons.  C4 |
| `dictionary-change` — Use this dictionary for this book? | src/booksync/system/ReaderToolsScreen.cpp:527 (Library-owned; services tested before UI) | closed C4: service + live transitions/Back + capture; see parity-c4.md for gates and integration approval | Pro: touch; X3: text/buttons.  C4 |
| `search-entry` — Search this book | src/booksync/system/ReaderToolsScreen.cpp:527 (Library-owned; services tested before UI) | closed C4: service + live transitions/Back + capture; see parity-c4.md for gates and integration approval | Pro: touch; X3: text/buttons.  C4 |
| `search-progress` — Searching this book | src/booksync/system/ReaderToolsScreen.cpp:527 (Library-owned; services tested before UI) | closed C4: service + live transitions/Back + capture; see parity-c4.md for gates and integration approval | Pro: touch; X3: text/buttons.  C4 |
| `search-empty` — No matches in this book | src/booksync/system/ReaderToolsScreen.cpp:527 (Library-owned; services tested before UI) | closed C4: service + live transitions/Back + capture; see parity-c4.md for gates and integration approval | Pro: touch; X3: text/buttons.  C4 |
| `search-error` — Search could not finish | src/booksync/system/ReaderToolsScreen.cpp:527 (Library-owned; services tested before UI) | closed C4: service + live transitions/Back + capture; see parity-c4.md for gates and integration approval | Pro: touch; X3: text/buttons.  C4 |
| `search-unsupported` — Search is unavailable for this file | src/booksync/system/ReaderToolsScreen.cpp:527 (Library-owned; services tested before UI) | closed C4: service + live transitions/Back + capture; see parity-c4.md for gates and integration approval | Pro: touch; X3: text/buttons.  C4 |
| `search-stop` — Stop searching? | src/booksync/system/ReaderToolsScreen.cpp:527 (Library-owned; services tested before UI) | closed C4: service + live transitions/Back + capture; see parity-c4.md for gates and integration approval | Pro: touch; X3: text/buttons.  C4 |
| `calibration-edit` — Adjust top edge | src/booksync/system/SettingsControlScreen.cpp:358 (Library-owned; services tested before UI) | closed C4: service + live transitions/Back + capture; see parity-c4.md for gates and integration approval | Pro: touch; X3: text/buttons.  C4 |
| `calibration-corners` — Adjust screen corners | src/booksync/system/SettingsControlScreen.cpp:358 (Library-owned; services tested before UI) | closed C4: service + live transitions/Back + capture; see parity-c4.md for gates and integration approval | Pro: touch; X3: text/buttons.  C4 |
| `light-time` — Schedule start time | src/booksync/system/SettingsControlScreen.cpp:358 (Library-owned; services tested before UI) | closed C4: service + live transitions/Back + capture; see parity-c4.md for gates and integration approval | Pro: touch; X3: text/buttons. X4 Pro frontlight only; X3 must not offer schedule controls. C4 |
| `pin-mismatch` — The codes did not match | src/booksync/system/SettingsSecurityScreen.cpp:246 (Library-owned; services tested before UI) | closed C4: service + live transitions/Back + capture; see parity-c4.md for gates and integration approval | Pro: touch; X3: text/buttons.  C4 |
| `pin-save-failed` — The code could not be saved | src/booksync/system/SettingsSecurityScreen.cpp:246 (Library-owned; services tested before UI) | closed C4: service + live transitions/Back + capture; see parity-c4.md for gates and integration approval | Pro: touch; X3: text/buttons.  C4 |
| `dictionary-definition` — lantern | src/booksync/system/ReaderToolsScreen.cpp:527 (Library-owned; services tested before UI) | closed C4: service + live transitions/Back + capture; see parity-c4.md for gates and integration approval | Pro: touch; X3: text/buttons.  C4 |
| `search-matches` — Matches for “lantern” | src/booksync/system/ReaderToolsScreen.cpp:527 (Library-owned; services tested before UI) | closed C4: service + live transitions/Back + capture; see parity-c4.md for gates and integration approval | Pro: touch; X3: text/buttons.  C4 |
| `crash-summary` — Previous restart | src/activities/home/CrashActivity.cpp:33 (native analogue; BookSync state missing) | blocked C5: owned BookSync screen/service path missing | Pro: touch; X3: text/buttons.  C5 |
| `crash-empty` — No restart report saved | src/activities/home/CrashActivity.cpp:33 (native analogue; BookSync state missing) | blocked C5: owned BookSync screen/service path missing | Pro: touch; X3: text/buttons.  C5 |
| `diagnostics` — Recovery options | missing | blocked C5: owned BookSync screen/service path missing | Pro: touch; X3: text/buttons.  C5 |
| `export-confirm` — Save a recovery report? | missing | blocked C5: owned BookSync screen/service path missing | Pro: touch; X3: text/buttons.  C5 |
| `export-progress` — Saving recovery report | missing | blocked C5: owned BookSync screen/service path missing | Pro: touch; X3: text/buttons.  C5 |
| `export-done` — Recovery report saved | missing | blocked C5: owned BookSync screen/service path missing | Pro: touch; X3: text/buttons.  C5 |
| `export-failed` — Report could not be saved | missing | blocked C5: owned BookSync screen/service path missing | Pro: touch; X3: text/buttons.  C5 |
| `recovery-start` — Start with basic settings | missing | blocked C5: owned BookSync screen/service path missing | Pro: touch; X3: text/buttons.  C5 |
| `report-clear` — Remove this restart report? | missing | blocked C5: owned BookSync screen/service path missing | Pro: touch; X3: text/buttons.  C5 |
| `first-run` — Welcome to BookSync | missing | blocked C5: owned BookSync screen/service path missing | Pro: touch; X3: text/buttons.  C5 |
| `account-out` — Your server | src/booksync/system/AccountFormScreen.cpp:300 | blocked C6: renderer captured; production auth state unavailable | Pro: touch; X3: text/buttons.  C6 |
| `account-in` — Your server | src/booksync/system/AccountFormScreen.cpp:300 | blocked C6: renderer captured; production auth state unavailable | Pro: touch; X3: text/buttons.  C6 |
| `account-limited` — Your server | src/booksync/system/AccountFormScreen.cpp:300 | matches: presentation and existing route; maintainer capture approval pending | Pro: touch; X3: text/buttons.   |
| `account-manual` — Sign in to your server | src/booksync/system/AccountFormScreen.cpp:300 | blocked C6: renderer captured; production auth state unavailable; SDK keyboard controls also differ from schematic mockup | Pro: touch; X3: text/buttons.  C6 |
| `account-busy` — Signing in | src/booksync/system/AccountFormScreen.cpp:300 | blocked C6: renderer captured; production auth state unavailable | Pro: touch; X3: text/buttons.  C6 |
| `account-phone` — Sign in from your phone | src/booksync/system/AccountFormScreen.cpp:300 | blocked C6: renderer captured; production auth state unavailable | Pro: touch; X3: text/buttons.  C6 |
| `account-wait` — Waiting for sign-in | src/booksync/system/AccountFormScreen.cpp:300 | blocked C6: renderer captured; production auth state unavailable | Pro: touch; X3: text/buttons.  C6 |
| `account-expired` — Sign-in has expired | src/booksync/system/AccountFormScreen.cpp:300 | blocked C6: renderer captured; production auth state unavailable | Pro: touch; X3: text/buttons.  C6 |
| `account-failed` — Could not sign in | src/booksync/system/AccountFormScreen.cpp:300 | blocked C6: renderer captured; production auth state unavailable | Pro: touch; X3: text/buttons.  C6 |
| `account-two-step` — Use your phone to sign in | src/booksync/system/AccountFormScreen.cpp:300 | blocked C6: renderer captured; production auth state unavailable | Pro: touch; X3: text/buttons.  C6 |
| `account-old` — This service needs an update | src/booksync/system/AccountFormScreen.cpp:300 | blocked C6: renderer captured; production auth state unavailable | Pro: touch; X3: text/buttons.  C6 |
| `server-choice` — Choose your library service | src/booksync/system/AccountScreen.cpp:109 | matches: presentation and existing route; maintainer capture approval pending | Pro: touch; X3: text/buttons.   |
| `upgrade-news` — A familiar place for your books | missing | blocked C5: owned BookSync screen/service path missing | Pro: touch; X3: text/buttons.  C5 |
| `recovery-active` — Basic settings for this start | missing | blocked C5: owned BookSync screen/service path missing | Pro: touch; X3: text/buttons.  C5 |

## Photo defects outside the HTML inventory

| Screen | Firmware drawing entry | Verdict | X4 Pro and X3 |
| --- | --- | --- | --- |
| Settings | src/booksync/system/Bootstrap.cpp:190 | differs: only Home widgets and Reminders; worker-owned | Coordinate fx-HOMEMENU012. |
| Reminders | src/booksync/system/ReminderSettingsScreen.cpp:686 | revised: overlap/Back/control defects fixed; full R1 parity still differs | Pro portrait captures ready; unknown-clock warning styling, fixture values and 0.12/0.12.1 footer remain visible differences. X3 retains its prior layout. |
| Rest your eyes editor and interval | src/booksync/system/ReminderSettingsScreen.cpp:686 | revised: separated title, rows, help and actions; approval pending | Back/Save/interval and pre-clip text bounds pass in real Pro simulator. X3 retains prior layout. |

## Missing prerequisites and maintainer decisions

The spec’s `PLAN.md:196–201, 343–353` requires each F38k control to have a separate tested service before its UI slice and maps B1/B4/B5 to F43 (B4 also F41r). These service prerequisites are absent in the supplied base. These are missing implementation dependencies, not a claim that the approved mockups need redesign. The initial audit's blanket account-navigation wording is superseded: Library → Account → service picker → Limited works; live sign-in is the missing part. The approved B2 revision is accepted despite the older Q3 annotation saying its revision needs approval.

- C1: Connections needs bounded network/pairing/region views and epoch-bound commands in Library; coordinate ownership with fx-WIFI012. Retired native login activities cannot be reactivated as BookSync UI.
- C2: Library lacks queue-capacity/reconciliation and settings-only-reset projections/commands. F43 must expose journal-confirmed counts and keep Q2/Q4 preservation semantics before these states can be real.
- C3: Update.h:64 explicitly leaves the F32 policy disconnected from feed/hardware writer. Library needs verified update progress/results plus admitted install/return/restart commands; no UI may infer trust from a selected filename.
- C4: implemented in draft PR #120 with five separately tested Library service families for settings, security, card ownership, fonts and dictionary/bounded TXT search. The 46 closed state blockers and two specification decisions are recorded below; additional presentation/C3 scope approval remains pending.
- C5: ActivityManager.cpp:840 defers owned setup/news to F43. Library has no restart-report/export/delete/basic-start/first-run state or commands. Q4 recovery verifier and Q6 report retention/export behavior need implementation.
- C6: Library.cpp:276–298 only admits the Limited account scene; the default adapter supports retained connectors. Manual/phone/check/expiry/error auth needs the missing neutral live-auth service. Fixture rendering does not prove production auth reachability.

Maintainer scope decision: implement the missing F43/device/diagnostics and live auth/update prerequisites in this parity effort, or land the functional-screen correction separately and track those prerequisite slices. The original request authorizes parity; this distinction is recorded because rendering fixtures alone cannot establish the missing real operations. `wifi-save` also conflicts with the task's literal prohibition on storing passwords/keys. Until clarified, this slice adds no credential persistence. The `wifi-save` screen is the specific conflict; existing retained credentials are unchanged.

## Evidence and validation

At the audit baseline, 128 mockup rows had **3 presentation matches on existing routes; 125 blocked**. See the slice updates below for subsequent work. Of the blocked rows, 10 account states have renderer captures but lack live auth, and 115 have no owned BookSync screen/service path. The two revised R1 photo-defect surfaces and the separate worker-owned Settings row are additional to those 128. This is an incomplete parity result, not a release acceptance claim.

External capture index: `/private/tmp/claude-501/-Users-temporalis/c9178628-fdf5-46d3-a4c3-904de2daad4d/scratchpad/fx/X4-012-UI/captures/par-B/index.html`. There are 136 source mockup PNGs, 13 B/F37a triples, 8 R1 triples and all 57 before/after scenario frames. The index has one row for each mockup and explicit missing-implementation entries rather than fabricated frames for the 115 absent states. This does **not** satisfy the requested simulator PNG pair for every missing state.

Verified against the final X4 Pro simulator binary:

- `python3 test/simulator/reminder_ui.py x4-pro-simulator`: 35 captures, safe input routes, memo-only rendering, measured pre-clip text overlap/overflow checks pass.
- `python3 test/simulator/account_forms.py x4-pro-simulator`: 14 captures, entry/Check/Back/epoch/closed-view and QR/waiting checks pass.
- `python3 test/simulator/account_surface.py x4-pro-simulator`: 5 captures, selection/Back/epoch/closed-view and text geometry pass.
- `python3 test/simulator/upgrade_notice.py x4-pro-simulator`: Now/Later/Back scenarios and text geometry pass.
- `python3 tools/test/test-ui-boundary.py`: source guard, 22 rejection cases, isolated UI compile/link and two offline stub boots pass.
- `python3 tools/test/test-server-boundary.py`: pass.

Physical validation for code commit `63deedf02` passes with the final translation set. The shared global package directory intermittently lost Arduino headers during concurrent builds; retrying with isolated installed-package copies resolved it. No dependency pins changed. Supported `PLATFORMIO_PACKAGES_DIR` / `PLATFORMIO_PLATFORMS_DIR` overrides point to `scratchpad/fx/PARB012/toolchain/{packages,platforms}`. `pio run -j 6 -e x4-pro -e default` and both `python3 tools/ci/measure.py <environment>` gates pass, including partition, map and retired-writer checks.

| Final local physical image | Image bytes | Free slot bytes | Static RAM bytes | Required reserve |
| --- | ---: | ---: | ---: | ---: |
| X4 Pro | 6,217,488 | 336,112 | 153,704 | 131,072 — PASS |
| default / C3 | 6,407,024 | 146,576 | 92,444 | 131,072 — PASS |

Compiler stack frames: Pro `render` 1,024 bytes and separate `paintCompact` 368 bytes; C3 `render` 992 bytes. These pass the unchanged 1,024-byte frame gate. One shared message scratch and an explicitly separate paint function avoid combining compact UI locals with the legacy editor's frame. This is a frame bound, not a claim about total call-chain stack or hardware high-water marks. C3 has only 15,504 bytes beyond the mandatory flash reserve, so missing service/UI families need measured footprint admission.

Fresh [CI X4 Pro job](https://github.com/Fledgewing/booksync-firmware/actions/runs/46337831360/job/141582164452) also passes build and size gates on `63deedf02`: 6,214,912-byte image, 338,688 bytes free, 153,704 bytes static RAM. Raw local and CI size/stack evidence lives beside the external capture index under `validation/`. No hardware runtime measurements are claimed. There are no new object fields, tasks, framebuffers or heap allocations; rendering reuses the existing bounded message scratch. The portrait path is compiled out on button-only profiles and retains the prior adaptive layout for short rotated viewports.

No device was accessed. No commit to Orbify, pin update, merge, upstream issue/PR or comment was made. New UI remains pending maintainer approval of captures.

## Maintainer-only hardware verification after capture review

No device was accessed during this work. After approving the captures, on X4 Pro open Home → Settings → Reminders. Check that the title, first row, clock warning and Add action are separated. Open Rest your eyes → Interval, select an interval, return, toggle, Back without saving and reopen to confirm the draft was discarded. Save a change and reopen to confirm persistence. Check an empty bedtime list, saved reminders and paging. From Library → Account, check the service-picker context, touch selection, Continue and Back. Live manual/phone auth remains unavailable until C6 is implemented. No EPUB/cache reset is needed.

X3: check the existing button Settings → Reminders path and Back; this slice retains its text layout. Simulator/linked static-RAM measurements do not substitute for hardware heap, largest-block or task high-water measurements.

### C4 integration review

C4 closes 46 service/state blockers; `display` and `pin-forgot` retain the two explicit decisions above. All 48 Pro rows have mockup/before/live-after captures. The draft PR remains gated on PLAN.md:337–338 approval of the additional navigation wrappers and the C3 compact Settings scope; these are captured and explained in `docs/booksync/parity-c4.md`. TXT search has exact locators; EPUB/XTC truthfully use `search-unsupported`. Device acceptance has not been performed.
