# Native Settings retirement inventory — 2026-12-01

Audited base: `68c049400`, `feat/012-c4-device-controls` (PR #120).
The maintainer approved retiring the native Settings escape on **every** profile
on 2026-12-01. This supersedes C4's earlier permanent S3 escape decision.
Implementation is stopped at the requested inventory gate: useful rows beyond
About and calibration need a destination decision. The existing capability and
routes remain unchanged pending answers; this is not completed retirement.

## Classification

- **a**: already covered by BookSync Settings, with the destination cited.
- **b**: plugins/themes/OPDS retirement owned by `chore/012-trim-retired-native`.
- **c**: needs a BookSync Settings home or explicit disposition. A retained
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
| Display → Screen calibration: top; right; bottom; left; top corners; bottom corners; edit; restore defaults; Save; Cancel | a | Settings → Display → Calibration already exists, including drafts, reset and failure flow: `src/booksync/system/SettingsControlScreen.cpp:80–170`, `src/booksync/ui/settings/DeviceControls.cpp:32–95`, `src/booksync/system/SettingsControlRuntime.cpp`. A direct hub row is an approved follow-up, not a missing calibration engine. |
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
| System → Wi-Fi; Private connection | a | Owned hub rows 7/8 call `showConnections`: `src/booksync/system/SettingsControlScreen.cpp:295–298`. |
| System → Check updates; SD firmware update; release notes; notes → download languages | c | #128 owns Updates on another branch; it is not in this PR #120 base. Native routes at `src/activities/settings/SettingsActivity.cpp:1540–1556,1612–1617`. Do not silently delete while awaiting integration/disposition. |
| System → About → device; firmware; build; SDK revision; chip; CPU; flash; display/controller; resolution; touch; frontlight; RTC; IMU; SD transport/capacity; PSRAM; internal free/minimum/largest; PSRAM free/largest; uptime; reset reason; IDF SDK | c (approved) | New owned About home approved. Reuse `HalDeviceInfo::capture()` and `AppVersion` (`src/activities/settings/AboutActivity.cpp:20–91,99,209–365`) through bounded BookSync projections. UID is EEGO-only. |
| About → export support information → device only / include last EPUB → confirm/cancel → save/failure/recovery result | c | `src/activities/settings/AboutActivity.cpp:152–207`; does the approved About migration include this action? Do not silently lose it. |
| Licences/credits | c (approved intent) | The audited About implementation has diagnostics/export, without a licences/credits leaf. Confirm the intended retained source before adding content; do not invent native data. |

## Web inventory

All profiles currently register `/settings` GET, `/api/settings` GET/POST and
`/api/status-bars` GET/POST at `src/network/CrossPointWebServer.cpp:559–568`.
The HTML page renders the catalog and submits changes; it is not a separate
product API. Settings POST saves validated catalog changes. No route is removed
in this stopped inventory patch, so no new 404 behavior is claimed.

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

## Questions blocking disablement

1. Which owned Settings homes should retain language/downloads, keyboard layouts,
   device name, sleep timeout, clock/date preferences and Wi-Fi transmit power?
2. Should global reader/status-bar preferences, button/gesture/tilt mapping, sleep
   presentation, file policies, cache clearing and statistics backup/reset move
   into owned Settings, remain accessible through another approved route, or be
   explicitly retired? Reader-only access needs explicit acceptance for global defaults.
3. Does approved About include support export and its privacy confirmation?
   What retained source supplies the requested licences/credits?
4. Should Updates/SD update/release notes wait for #128 integration? What owns
   direct light controls and the web-only Nearby folder preference?

## Verification and deferred evidence

This change edits documentation only. No rows, captures, routes, translations,
partitions or binaries change. A/B/new-screen deltas are **not measured**; no
fresh-build reserve claim is made. Before/after captures under
`~/booksync-review/captures/all/retire-native/{before,after}/` are deferred until
implementation is authorized by the inventory answers. Existing captures were
not regenerated or compared, and no pixel-identity acceptance is claimed.

The generator already strips unused keys in PlatformIO (`scripts/gen_i18n.py:1098`),
but its regex scans raw source, including disabled preprocessor branches
(`scripts/gen_i18n.py:233–267`). Gating without deleting native sources therefore
will not itself remove their exclusive translation strings. Exact retained KB
requires fresh linked catalogs/ELFs after implementation; it is not measured
here. Do not change the generator to address this in this task.

Full implementation verification command (run after the stop gate is resolved):

```sh
python3 tools/test/test-booksync-c4.py
```

This includes the full root CTest suite and all three independent guards. New
navigation/About/calibration-interface/404/no-native-constructor tests and fresh
sequential profile builds plus `python3 tools/ci/measure.py default`, `x4-pro`,
and `x4-classic` remain required for implementation acceptance. Preserve the
131,072-byte reserve, reader TTF helpers and every unrelated capture.

Hardware follow-up, for the maintainer only: on X3, Pro and Classic, enter
Settings, inspect About and every diagnostics page, cancel/save/restore
calibration with buttons and touch where available, restart to check persistence,
and request each retired route expecting 404. No device was accessed; this
inventory patch needs no cache reset.
