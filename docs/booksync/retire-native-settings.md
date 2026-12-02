# Native Settings: 0.12 retention and later migration plan

Audited base: `68c049400`, `feat/012-c4-device-controls` (PR #120).
The maintainer's final 2026-12-01 decision keeps native Settings for **0.12**:
S3 retains its on-device escape; all profiles retain `/settings`, `/api/settings`
and `/api/status-bars`. X3 retains its existing escape capability policy. This
supersedes the earlier all-profile retirement direction. Class-(c) rows below
are planned for migration in a later release; they are not silently dropped.

This PR adds BookSync About (diagnostics and support export, with the retained
privacy confirmation) and a direct Calibration hub row. Native About,
calibration and frontlight schedule/time entries reuse owned screens. Only the
three duplicate leaf implementations are excluded from overlay builds. Release
Notes stays unchanged with #128. Native About has no licences/credits section.

## Classification

- **a**: already covered by BookSync Settings, with the destination cited.
- **b**: plugins/themes/OPDS retirement owned by `chore/012-trim-retired-native`.
- **c**: planned later-release migration to a BookSync Settings home. A retained
  reader control is not automatically global Settings parity.

Each semicolon-separated item below is a separate leaf row/action with the same
classification. Parent rows identify navigation to those leaves. Pro and Classic
use the same catalog with runtime capability filtering: touch, multitouch, home
key, front buttons, IMU, frontlight, clock and side-button-chord support determine
which rows appear. Classic's tilt labels preserve its opposite X-axis convention.
Do not infer that every conditional row appears on both devices. See
`src/SettingsList.h:653–846`, `src/SettingsList.cpp:227–239`, and the independent
web filters in `src/network/CrossPointWebServer.cpp:151–220`.

## On-device inventory

| Native parent / leaves and actions | Class | Existing home / required decision and evidence |
| --- | --- | --- |
| Display → Screen calibration: top; right; bottom; left; top corners; bottom corners; edit; restore defaults; Save; Cancel | a | Settings → Display → Calibration already exists, including drafts, reset and failure flow: `src/booksync/system/SettingsControlScreen.cpp:80–170`, `src/booksync/ui/settings/DeviceControls.cpp:32–95`, `src/booksync/system/SettingsControlRuntime.cpp`. The direct hub row and native catalog route reuse that same flow. |
| Display → Refresh frequency; sunlight fading fix | a | Settings → Display (`src/booksync/system/SettingsControlScreen.cpp:162–167`); unsupported sunlight is shown truthfully. |
| Display → Sleep screen → wallpaper; cover fit/crop; cover filter; quick resume timeout | c | Global sleep presentation has no equivalent in the C4 Settings interface. Native builder: `src/SettingsList.h:1134–1152`. |
| Display → Frontlight → restore on wake; schedule enabled; start time; end time; time-picker Save/Cancel | a | Settings → Light schedule, capability explanation and clock prerequisite: `src/booksync/system/SettingsControlScreen.cpp`, `src/booksync/interface/SettingsControls.h:8–15`. |
| Display → Status bar: slots; battery style; text size; clock/date fields | c | No BookSync Settings editor: `src/SettingsList.h:1103`, `src/activities/settings/StatusBarSettingsActivity.cpp`. |
| Display → Dark mode; UI scale | c | Native preferences at `src/SettingsList.cpp:37–43`; not fields of `SettingsValues`. |
| UI theme; Library/File Browser swap; plugins; OPDS; KOReader sync | b | Catalog entries are already absent at this base; builder lookups/no-op dispatch remnants are not live rows. Leave those areas to the separate worker (`src/SettingsList.cpp:39–43`, `src/activities/settings/SettingsActivity.cpp:1584–1592`). |
| Reader → Font options → font family | a | Settings → Font assets selects installed/built-in families with apply/fallback: `src/booksync/system/FontAssetsScreen.cpp:31–105`. |
| Reader → Font options → font size | c | Font assets has no point-size editor. Native builder: `src/SettingsList.h:883–905`. |
| Reader → Font options → publisher fonts; dictionary font; dictionary font size; line spacing; word spacing; character spacing; text antialiasing; text darkness; focus reading; guide reading; SD font size range | c | Native builder `src/SettingsList.h:883–905`; no corresponding global fields in `src/booksync/interface/SettingsControls.h`. Two-tone AA is EEGO-only, not a Pro/Classic row. |
| Reader → Font options → ruled lines | a | Settings → Reading lines (`src/booksync/system/SettingsControlScreen.cpp`, `src/booksync/interface/SettingsControls.h:12`). |
| Reader → Font options → Download fonts; TTF hinting; raster mode; interpreter; weight; slant; stem darkening; reset defaults; Back/apply saved profile | c | C4 Font assets is not proof of download/render-option parity. Preserve reader-drawer static helpers regardless: `src/activities/reader/EpubReaderDrawerActivity.cpp:635–662`; native dispatch `src/activities/settings/SettingsActivity.cpp:1617–1644`. |
| Reader → Page layout → orientation; margins → vertical/horizontal; alignment; hyphenation enabled; hyphenation packs/install/select; extra paragraph spacing; forced paragraph indents | c | Retained reader access does not supply a BookSync Settings home: `src/SettingsList.h:907–927`. |
| Reader → Status bars: top/bottom slots; hide; center; separators; battery style; percentage format; progress mode; thickness; text size; XTC mode; preview | c | Native `StatusBarSettingsActivity`; structured web parity below also needs disposition. |
| Reader → publisher page numbers; disable reader touchscreen; embedded style; images; dictionary default; indexing method | c | Native reader parent `src/SettingsList.h:853–869`. C4 dictionary lookup/book selection is not global preference parity. |
| Controls → Home button → enabled in reader; tap; double tap; long press | c | Capability-filtered native builder `src/SettingsList.h:1029–1037`; no C4 Settings editor. |
| Controls → Power button → short press; long press; footnote Back behavior; power chord | c | `src/SettingsList.h:1039–1052`; not covered by the limited C4 Back/Menu shortcut editor. |
| Controls → Front buttons → remap navigation; remap reader; orientation aware; left long press; right long press | c | `src/SettingsList.h:1054–1065`. |
| Controls → Front buttons → Back long press; Menu long press | a | Settings → Button shortcuts (`src/booksync/interface/SettingsControls.h:12`, `src/booksync/system/SettingsControlScreen.cpp`). |
| Controls → Side buttons → orientation aware; chord; left/up short; left/up long; right/down short; right/down long | c | `src/SettingsList.h:1068–1083`. Left/right section headers are labels only. |
| Controls → Quick actions → shortcut trigger; slot action choices | c | Native action routes to the existing quick-actions editor; no owned Settings replacement. `src/activities/settings/SettingsActivity.cpp` (`SettingAction::QuickActions`). |
| Controls → Taps/gestures → word hold; next page; previous page; pinch resize; two-finger rotation; tap to hide status bar | c | `src/SettingsList.h:983–1004`. Touch/multitouch filtering applies. |
| Controls → Two-finger swipe → up; down; left; right; Edge gestures → left up/down; right up/down | c | `src/SettingsList.h:1006–1027`; each action chooser includes supported light/chapter/font/Home/reader/chapter-picker/disable-gesture choices from `src/SettingsList.cpp:154–194`. |
| Controls → tilt enabled; direction; sensitivity; next-page-only; menu navigation | c | `src/SettingsList.h:933–980`. Slide switch is Picco-only, not Pro/Classic. |
| System → Device → device name; sleep timeout; custom bootscreen; language select/apply; download/install/update languages; filename fallback font; keyboard layouts | c | `src/SettingsList.h:1181–1192`; language and keyboard access are useful independently of themes/plugins. |
| System → Device → clock format; UTC offset; date format; date separator; sync clock now | c | `src/SettingsList.h:1193–1199`; C4 exposes clock sync as a schedule prerequisite, not the other global clock preferences. |
| System → Files/cache → show hidden; hide extensions; one/two-line browser; remove read from recents; move finished to read; clear reading cache (confirm/cancel) | c | `src/SettingsList.h:1203–1222`; first three also reachable directly from File Browser's native Settings activity. |
| System → Reading statistics → track enabled; idle threshold; all-time statistics → automatic backup; backup now (confirm/cancel/result); reset all-time statistics (confirm/cancel) | c | `src/SettingsList.h:1224–1243`; retain data and maintenance access pending disposition. |
| System → Advanced → Wi-Fi transmit power | c | `src/SettingsList.h:1174–1179`; Connections does not prove transmit-power parity. |
| Reminders tab → reminder settings and schedule editing | a | Native category delegates to `showReminderSettings` (`src/activities/settings/SettingsActivity.cpp:519–523`); owned implementation: `src/booksync/system/ReminderSettingsScreen.cpp`, `src/booksync/ui/reminders/Settings.cpp`. |
| System → Wi-Fi; Private connection | a | Owned hub rows 7/8 call `showConnections`: `src/booksync/system/SettingsControlScreen.cpp:295–298`. |
| System → Check updates; SD firmware update; release notes; notes → download languages | c | #128 owns Updates on another branch; it is not in this PR #120 base. Native routes at `src/activities/settings/SettingsActivity.cpp:1540–1556,1612–1617`. Do not silently delete while awaiting integration/disposition. |
| System → About → device; firmware; build; SDK revision; chip; CPU; flash; display/controller; resolution; touch; frontlight; RTC; IMU; SD transport/capacity; PSRAM; internal free/minimum/largest; PSRAM free/largest; uptime; reset reason; IDF SDK | a | Settings → About uses `src/booksync/system/AboutRuntime.cpp` / `AboutScreen.cpp` and `src/booksync/ui/settings/About.cpp`. Reuses `HalDeviceInfo::capture()` and `AppVersion` (`src/activities/settings/AboutActivity.cpp:20–91,99,209–365`) through bounded BookSync projections. UID is EEGO-only. |
| About → export support information → device only / include last EPUB → confirm/cancel → save/failure/recovery result | a | Settings → About → Export retains scope/Cancel/privacy confirmation and `SupportInfoExport::save()` via `AboutRuntime` outside paint and the render lock. Native reference: `src/activities/settings/AboutActivity.cpp:152–207`. |

## Web inventory

All profiles currently register `/settings` GET, `/api/settings` GET/POST and
`/api/status-bars` GET/POST at `src/network/CrossPointWebServer.cpp:559–568`.
The HTML page renders the catalog and submits changes; it is not a separate
product API. Settings POST saves validated catalog changes. No route is removed: all three native web endpoints remain supported for 0.12.

| Web row/action | Class | Destination / evidence |
| --- | --- | --- |
| `/settings`: render categories; edit values; save; status-bar editor/preview | c | These are the web entry/actions for the native catalog, not a BookSync Settings implementation. `web/pages/settings.*`. |
| `/api/settings`: sleep wallpaper/mode/filter/quick resume; dark mode; UI scale; library metadata; hide clock (filtered out); refresh; sunlight fix | c except refresh/sunlight a | `src/SettingsList.cpp:10–47`; refresh/sunlight owned by Settings → Display. Hide clock is not offered by this endpoint. Library metadata is web-accessible even though absent from the grouped device display list. |
| `/api/settings`: restore light; schedule enabled/start/end | a | Settings → Light schedule; native catalog `src/SettingsList.cpp:48–60`. |
| `/api/settings`: font family/size; SD size range; line/word/character spacing; orientation; margins; publisher page numbers; alignment; publisher fonts; embedded style; hyphenation; text darkness/AA; images; touchscreen disable; extra spacing; forced indents; focus/guide; indexing | c except font family/ruled lines a | Same unresolved global reader preferences as above (`src/SettingsList.cpp:64–142`); font family is covered by Font assets and ruled lines by Settings → Reading lines. Dictionary's dynamic device choices are not part of this base web catalog. |
| `/api/settings`: all Home/power/front/side button mappings, orientation/chord/footnote controls; word hold; pinch/rotation; four two-finger swipes; four edge swipes; tilt controls; next/previous-page gestures; tap-hide-status; menu navigation | c except Back/Menu long-press a | `src/SettingsList.cpp:145–283`; hardware filters apply separately. |
| `/api/settings`: transmit power; device name; sleep timeout; custom bootscreen; hidden/extensions/browser display; recents/read-folder policy; statistics enabled/idle/automatic backup; Nearby receive folder | c | `src/SettingsList.cpp:293–332`. Nearby receive folder is an additional web preference; no BookSync Settings replacement established. OPDS folder is b and already capability-gated. |
| `/api/settings`: brightness; warmth; light on | c | Web-only catalog fields at `src/SettingsList.cpp:334–340`; schedule parity does not establish direct light-level parity. |
| `/api/settings`: clock offset/format; date format/separator; clock-synced reset (forces later resync) | c | `src/SettingsList.cpp:380–401`. |
| `/api/status-bars`: top/bottom left/center/right slots; hidden; centered; separator; battery style; percentage format; progress mode/thickness; XTC mode; display slots/battery style/text size; reader text size; preview | c | Structured editor `src/network/CrossPointWebServer.cpp:1734–1869`; legacy catalog status fields are filtered from `/api/settings`, not additional duplicates. |

## Maintainer disposition

- Keep native Settings and web Settings for 0.12. Move class-(c) rows in a later
  release; this table is the migration plan, not a request to remove them now.
- Add About now, including support export and its existing privacy confirmation.
  Skip licences/credits because native About has no such section.
- Add the direct Calibration hub row now and share the existing owned flow.
- Redirect the three equivalent native leaves and exclude their duplicate
  activity sources. Leave Release Notes alone; #128 owns Updates separately.
- Keep plugins, themes and OPDS implementation outside this PR.

## Verification

Measurements, full host/guard results and simulator capture comparisons are
recorded in PR #131. Builds run sequentially with an isolated PlatformIO core;
`tools/ci/measure.py` must verify the unchanged 131,072-byte reserve on X3, Pro
and Classic. No device is accessed. About uses a single bounded foreground
activity allocation; its cached snapshot, page rows and controller are released
on exit. The retained exporter owns its existing short-lived export workspace.
No new task, framebuffer or persistence format is introduced.

The full host gate covers every registered CTest entry with zero failures and
11 retained conditional skips (transport capability cases and an optional
supplied-book font fixture). All new About/routing/calibration tests run without
skips. The three guards pass with zero errors, including the 24 rejection tests,
UI-only compilation/link closure and two offline boots; the eight additional
complete Python suites contain 39 cases. All 27 live after scenarios pass across
X3, Pro and Classic, including About in portrait and landscape. The unchanged
C4 capture comparison has 175 byte-identical PNGs and only seven intentional
hub differences: hub/rules-saved on all profiles and schedule-cancelled on Pro.


Captures: `~/booksync-review/captures/all/retire-native/{before,after}/`.
Hub appearances intentionally change to add Calibration and About. Existing
calibration and other C4 leaf screens retain their presentation; only the new
About screens and hub appearances are intended to differ.

The generator already strips unused keys in PlatformIO (`scripts/gen_i18n.py:1098`),
but its regex scans raw source, including disabled preprocessor branches
(`scripts/gen_i18n.py:233–267`). Gating without deleting native sources therefore
will not itself remove their exclusive translation strings. The catalog remains 195,428 bytes in the generated flash report. Nine keys
exclusive to these native source files retain at least 220 bytes (0.21 KiB) of
unique English text, excluding offset metadata and guarded simulator references.
This is a source-attribution lower bound, not a claimed linked-byte saving.
Source filtering alone does not remove those references. Do not change the generator to address this in this task.

Full verification command:

```sh
python3 tools/test/test-booksync-c4.py
```

This includes the full root CTest suite and all three independent guards.
The About host target exercises projection data, page navigation, privacy
confirmation and queued export. Settings host tests cover direct calibration and
native time entry return/persistence. Route tests verify every profile excludes
the three duplicate activities, calls owned factories and retains web routes.
Fresh profile builds plus `python3 tools/ci/measure.py default`, `x4-pro`, and
`x4-classic` provide partition/map/reserve evidence. No boundary guard or
rejection fixture is modified.

Hardware follow-up, for the maintainer only: on X3, Pro and Classic, enter
Settings, inspect About and every diagnostics page, cancel/save/restore
calibration with buttons and touch where available, restart to check persistence,
and request the retained native web Settings routes expecting their normal responses. No device was accessed; no
reader cache reset is needed.

## Coordinator capture refinement

About uses the same compact 32px list rows and dividers as the Settings hub,
with the page counter in the existing section line above the title, and page
capacity calculated from usable height after reserving actions and
footer space. Unavailable or absent hardware rows are omitted; the captured
snapshot is still bounded and stable for the activity lifetime. Native and
BookSync About share `lib/DeviceInfo/AboutDiagnostics` formatting. Physical X3
chip, CPU, flash and heap values still come from the real HAL; the simulator
HAL deliberately omits those measurements, so its pages contain fewer rows.

The owned UI depends on the dedicated bounded `AboutSource` interface. This
avoids adding About slots to every `Library` vtable and removes the global
callback binding. Cached page rows are bounded to 16; the one foreground
activity allocation is statically limited to 2,304 bytes, with no separate page
allocation, task or framebuffer. Page rows refresh only on entry or page change.
All new labels reuse existing I18n keys; Screen calibration uses the existing
key with corrected sentence case. Final page counts, fresh per-profile flash
measurements, symbol contributors and capture hashes are recorded in PR #131.

The X3 flash refinement preserves the native exporter schema and privacy
normalization. Its byte-sized scalar assignments use a flash-resident typed
member-pointer table generated from the same explicit allowlist; three wide
fields remain explicit, and a compile-time special-field count requires review
when that changes. A host test compares every captured scalar with its original
assignment, including wide values and the language slot. Cold out-of-line
About/export functions avoid repeated inlining. No extra copy buffer or heap
allocation is added. A measured `-Oz` experiment was larger and was discarded.
Remaining support-export code and JSON keys are retained, rather than dropping
export fields or weakening the privacy confirmation to claim a smaller size.


## Audit round 4: calibration defaults

The three `pr == 131`, `verdict == "differs"` entries in the combined-head
`76853d308aba11d1d4868d2f75c5fe64f5a3e2ae` audit all concern
`about/calibration-direct.pgm`. They are accepted under the coordinator ruling
that real calibration defaults must be reported rather than replaced with
zero-valued specimen data:

| Profile | Disposition | Evidence |
| --- | --- | --- |
| X3 | Accepted | Fresh simulator SD shows Top/Right/Bottom/Left = 9/3/3/3. |
| Pro | Accepted | Fresh simulator SD shows Top/Right/Bottom/Left = 9/3/3/3. |
| Classic | Accepted | Fresh simulator SD shows Top/Right/Bottom/Left = 9/3/3/3. |

`lib/ScreenCalibration/ScreenInsets.h` initializes these edges to 9/3/3/3.
`lib/ScreenCalibration/HalScreenCalibration.cpp` returns that object for
simulators; physical Pro/Classic instead use 9/7/3/7. Saved calibration takes
precedence. `src/booksync/system/SettingsControlRuntime.cpp` copies the actual
renderer insets into the Settings view. The zero values in the specimens are
not the defaults for these profiles. There is no interacting PR to fix.

The direct-calibration simulator scenario now asserts the exact uncalibrated
simulator defaults, the renderer's use of those defaults on fresh storage, and
the saved Settings view's agreement with the renderer before capturing. Existing
host calibration tests separately cover device defaults and saved-value loading.
Production behavior and rendering are unchanged.

Local evidence is under `~/booksync-review/captures/a4fix-131/`: profile/mode
captures, `commands.json`, and `comparison.json`. The comparison covers every
PNG and PGM from all nine existing capture modes on all three profiles against
the prior own-branch capture set, whose provenance records head
`d3702247d23e6c7d0ad177ddd78fb03dfafde05b`. Firmware evidence is under
`reports/{default,x4-pro,x4-classic}/`; host evidence is under
`build/host/c4-full-suite/`.

Maintainer hardware verification: on an uncalibrated X3 open Settings → Screen
calibration and expect 9/3/3/3; on uncalibrated Pro/Classic expect 9/7/3/7.
On a calibrated device expect its saved values. Cancel should preserve them;
Save and restart should retain edits. No cache reset is needed. No hardware was
accessed during this audit.

Controls capture completion regression: `python3 test/scripts/test_simulator_capture_completion.py`
executes the actual smoke capture action with an accepted focus change still
waiting to be drawn. The previous lock-only action is a failing negative control;
a rejected completion must fail before writing a capture. The full command above
also runs this check. `requestUpdateAndWait()` is called before taking RenderLock;
there is no frame delay, retry, pixel tolerance or capture exception.
