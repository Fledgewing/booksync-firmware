# C1 / C4 Connections route handoff

Finding: combo `6e7ac8547748c030a27565543776626bf0bf8126`,
`~/booksync-review/captures/combo/findings.json`, navigation integration gap.

## Ownership and reproduction

On #124's incoming head `c672a7e12bbeb4bf44d71be5320a26b989757e65`,
`ActivityManager::goToSettings()` opens native `SettingsActivity` on every
profile. Its System rows open Wi-Fi and Private connection through the public
BookSync Connections screen factory. C4's `SettingsControlScreen.cpp` is absent.
The new `connections_navigation.py` scenario exercises both entries from Home
through ordinary menu input on all three profiles. It does not call a direct
Connections capture entry or mutate Settings selection.

In the combined source, `ActivityManager.cpp:1128` instead selects C4's owned
hub when native Settings escape is unavailable. C4 also opens that hub directly
from Home's Settings row. The hub has only seven rows (Display through Fonts)
and no Connections factory call. This is a combination-only routing failure;
restoring the native Settings escape on X3 would undo C4's intended boundary.
The hub must be fixed in **#120**, not copied into #124.

## Design evidence

Pinned Orbify `c8c514c5feb7a77d5e68748cb1677024d670465d`,
`docs/design/booksync-firmware/mockups.html`, `#wifi-list` and `#private-off`,
shows Wi-Fi and Private connection under Connections on Pro, Classic and X3.
The leaf gallery does **not** draw the parent device-settings hub. Its linked
Home prototype `docs/design/booksync-home/prototype.html` contains a Settings
"Sync, Wi-Fi & power" section, but its Wi-Fi policy control is not a Connections
screen entry. Thus the missing routing is established by the actual menus,
not by claiming a nonexistent parent-hub mockup. Preserve the existing
Home → Home menu → Settings route on each profile and expose both B1 entries
in the hub that route now reaches.

## Exact change for #120

`pr120-connections-route.patch` is a proposed implementation against the recorded
combo source. It is **not applied** to #120 or the combo. `git apply --check`
passes there; compilation and visual layout validation remain with #120.
It requires #124's Connections factory/translated keys when stacking.

- Include `ConnectionsScreen.h` in `SettingsControlScreen.cpp`.
- Preserve hub row indices 0–6; append index 7 `STR_WIFI_NETWORKS` and index 8
  `STR_CONNECTION_PRIVATE`. Dispatch them to `showConnections(renderer,
  mappedInput, index == 8)` before generic hub-action handling.
- Increase hub rows to nine and use 40px rows consistently in Flow, hit rectangles
  and row layout. Only the hub changes; existing leaf layouts stay intact.
  Validate that all nine rows and all profile-specific actions fit and remain
  readable. Nine 40px rows occupy 360px, below the old seven 52px rows
  (364px), so both entries fit without pushing the existing actions down.
  This also preserves room for standalone #120’s stacked actions before
  #128 makes the hub actions horizontal. No existing control is removed.
  Increase the simulator target array/bound to twelve for nine rows plus
  Updates / More settings / Back on capable profiles.
- Record the new `ConnectionsScreen.h` include in the existing
  `module-layers.json` **source inventory**, preserving its role/dependency
  boundaries and every guard implementation. The patch does not alter guards.
- Preserve Settings authorization and `CROSSINK_APP_CAP_NATIVE_SETTINGS_ESCAPE`;
  X3 must not use native More settings as its Connections escape.
- Add the user-facing Connections-entry fix to #120's changelog.

Run #124's new normal-menu scenario against the stacked build on all profiles.
Its owned-hub path requires Wi-Fi and Private connection at indices 7 and 8;
missing routes fail, rather than falling back to native Settings or direct
capture entry. If #122's fresh-SD Recovery notice is present, integrate its
existing `test/simulator/RecoveryFixtureSetup.h` helper before entering Home:
include that header and call
`require(booksync::simulator::acknowledgeRecoveryNoticesForFixture(), "acknowledge optional setup notices");`
in scenario stage 0;
this acknowledges the real notice and must not suppress production behavior.
Retain the direct-capture scenario separately for visual parity coverage.

#128's combo `UpdateUiScenario.h` currently selects Updates at hub index 7.
After these two rows it must select index 9 (or locate the Updates action
semantically). This is an exact test-fixture handoff to #128; production Updates
routing already uses `rows()` and must remain intact. Do not edit #128 here.

After applying in #120, run its touched navigation/layout tests, unchanged
boundary/include-closure guards and firmware reserve checks; regenerate its
hub UI evidence. On hardware later (not performed here), on X3, Pro and Classic
use Home → menu → Settings → Wi-Fi and Private connection, then Back. Expect
both Connections destinations and return to the same hub. No cache reset.
