# 0.12 C4: device, security, card and reader controls

Branch: `feat/012-c4-device-controls`; PR: https://github.com/Fledgewing/booksync-firmware/pull/120.
Base: `origin/main` (`06e66e2fd` at the last fetch). Reuses #112 Home menu,
#114 typed Wi-Fi leases, and #113 parity/capability work before C4 changes.

Spec: Orbify `origin/feature/0.12.1` (`c8c514c5f`),
`docs/design/booksync-firmware/PLAN.md` F38k/F43/B4 and
`docs/design/booksync-firmware/mockups.html`, including coordinator Q4.
No Orbify files or pins are changed. No device was accessed.

## Services before screens

`SettingsControls`, `SettingsSecurity`, `CardControls`, `FontAssets` and
`ReaderTools` are separate services with host tests committed before their screen
adapters. Public Library requests contain bounded values and epoch/revision
checks. Submission queues intent; native I/O runs on the main loop outside
painting. Paint uses cached projections. No UI calls a server adapter.

- Settings use retained preferences and HAL calibration, preserving unrelated
  fields. Failed writes keep published values and allow retry. Child Cancel
  restores the draft. A schedule requires a known clock and frontlight capability.
- A four-digit settings code uses the retained NVS salt/hash format, not SD.
  Entry buffers are wiped, failures retain the old code, and Home relocks editing.
  It protects settings changes, not books or card encryption. Wi-Fi credentials
  remain in their existing store. No code or credential is logged.
- USB reserves storage, drains sync/network users, releases cached SD fonts,
  hands the card to HAL, and returns through the retained flush/restart path.
  Failed flush retains host ownership. Missing/read-only/full checks have separate
  states. The owned USB flow follows the HAL capability on Pro and Classic; X3 explains how
  to remove the card. For 0.12, S3 keeps the native Settings escape and all profiles keep the
  native web Settings routes; remaining migration is planned for a later release.
- Card checks run on entry or explicit retry, rather than writing a probe each
  tick. A failed SD boot enters the same owned recovery screen. Retry remounts
  and uses the retained restart helper without saving default preferences; Back
  returns to the native boot error. Power off queues the root runtime shutdown.
- Fonts enumerate the existing registry in bounded pages and use the retained
  loader. Preparation is visibly deferred, and Cancel is handled before deferred
  work so it cannot accidentally apply a font. Failure selects the built-in serif.
  Publisher fonts remain a separate retained preference.
- Dictionary discovery is read-only and bounded to three entries per window.
  Lookup reuses the single existing worker. Book-specific changes require an
  explicit confirmation and checked temporary/backup publication. Plain
  definitions stream bounded UTF-8 pages; rich definitions offer the retained
  native renderer explicitly.
- Search supports TXT with exact file-byte offsets and its existing page index.
  One HAL file handle is reused and explicitly closed on retire. Reads are 256 bytes per step; at most six matches and three visible rows are
  retained. Stop pauses work and keeps completed matches for that reader session.
  Back/cancel preserves the native page. Only Open match navigates. EPUB and XTC
  have no locator adapter in this slice and show the approved unavailable state.
  Search folds ASCII case and otherwise compares UTF-8 bytes literally.

## Resources and verification

No new search task or framebuffer; dictionary lookup reuses the existing worker. The reader session is at most 2304 bytes, allocated
once on first use and released with its reader; its screen is at most 4096 bytes.
Other new screens are bounded by compile-time size assertions (512–1024 bytes).
The font transaction owner uses at most 216 static bytes so its epoch survives
screen replacement and stale requests cannot target a new screen.
The reader session and screens must survive navigation and use fallible owned
allocations. The fixed font transaction owner stays in static storage. Search buffers and
projections are members, not repeated heap allocations or large stack arrays.
Search-match scenarios assert the exact advertised native destination page.
C4 pure services stay outside C3 LTO and are compiled with the existing 256-byte stack-frame gate (measured C3 maximum: 96 bytes);
native adapter frames are collected separately. Collected C3 render-adapter
frames reach 448 bytes, including bounded translated/numbered label scratch space,
within the retained 16,384-byte reader render-task stack. This is compiler frame
evidence, not a runtime high-water measurement. Native simulator memory is not
ESP32 heap/stack evidence. The measured C3 image is 6,412,160 bytes with 141,440
bytes free, above the unchanged 131,072-byte reserve; linked static RAM is 93,396
bytes. Pro is 6,222,416 bytes with 331,184 bytes free and 154,664 bytes
linked static RAM. Classic is 6,075,328 bytes with 478,272 bytes free and
150,952 bytes linked static RAM. All three map/partition/reserve gates pass,
measured at product commit `680a84939`; budgets and baselines are unchanged.
The report accepts only the verified resolved build directory for relocated
objects; unrelated absolute paths and parent-directory escapes still fail.

Run the complete C4 host suite with a Python environment containing `fonttools`,
a C++20 compiler, CMake and CTest with `--output-junit` support:

```sh
python3 tools/test/test-booksync-c4.py
```

This configures the root `build/host`, builds **every** default host target and
runs **every** registered CTest entry from the root, including shared retained
regressions and all `src/main.cpp` consumers such as `SleepChargeOverlayRegression`.
It does not select tests by C4 directory, name, label or case filter:

```sh
cmake -S test -B build/host
cmake --build build/host --parallel 4
ctest --test-dir build/host --output-on-failure
```

The command also runs all three independent guards and the complete font,
presentation-geometry and upstream-port suites:

```sh
python3 tools/test/test-ui-boundary.py
python3 tools/test/test-server-boundary.py
python3 tools/test/test-library-contract.py
```

All three guards must pass with zero errors. They run before the CMake steps,
so a host dependency failure cannot suppress them. Inherited GTest filters,
shards and CTest regex filters are cleared. Every registered GTest executable's
unfiltered list is checked against CTest discovery, and the complete root JUnit
inventory must equal the planned entries. Conditional skips in retained tests
are reported explicitly; skipped cases in the owned C4 areas still fail the
command. No test is removed, disabled or excluded.

Logs, full command inventory, discovery checks, JUnit and the result summary are
written under `build/host/c4-full-suite/` (`--build-dir` selects another build tree).

The all-source translation fixture checks every key and locale in batches bounded
by the production catalog capacity; the oversized-schema negative control keeps
the production capacity guard enforced. No unused translation is dropped from
this runtime coverage.
The date-formatting target generates keys from its own date/I18n consumers,
retaining every month/format assertion and every locale while respecting the
unchanged catalog bound. Its per-locale YAML fixture copies metadata and exactly
the generated schema keys, preserving values and the unknown-key guard.
The asset-download target uses the production stripped key set and tracks its
source dependencies; all installer assertions remain unchanged.

Language prefix generation, allocation and integration tests preserve schema
hashes and byte-identical SD language caches. UI guard tests retain isolated
compile/link and two offline boots; the only new public output-reference allowance
is the concrete bounded `ReaderToolsView`. The symbol scanner excludes C++
primitive keywords from names inferred from casts; private identifiers remain
rejected. No protocol boundary is relaxed.

Run the affected live scenarios after building the matching simulator:

```sh
python3 test/simulator/settings_controls.py x4-pro-simulator /tmp/c4/settings settings
python3 test/simulator/settings_controls.py x4-pro-simulator /tmp/c4/security security
python3 test/simulator/settings_controls.py x4-pro-simulator /tmp/c4/card card
python3 test/simulator/settings_controls.py x4-pro-simulator /tmp/c4/fonts fonts
python3 test/simulator/settings_controls.py x4-pro-simulator /tmp/c4/reader reader
python3 test/simulator/settings_controls.py x4-pro-simulator /tmp/c4/card-boot card-boot
python3 test/simulator/settings_controls.py x4-pro-simulator /tmp/c4/power-off power-off
```

The same commands accept `simulator-X3` and `x4-classic-simulator` and exercise
real button input. Private fault hooks fail durable writes/reads and model HAL
host health; they do not assign projected scenes. Real dictionary and TXT files
exercise discovery, the lookup worker, cancellation, pagination and exact match
navigation. All seven modes pass on Pro, Classic and X3 (21 runs). The strengthened exact
match-page check also passes on all three profiles. Measured pre-clip text bounds
reject overflow and overlapping text. The inherited Home-menu Settings/Back and
Library Sync worker regression also passes on all three profiles, with its route
expectation updated for the owned hub and its runner accepting an isolated build
directory.

Capture directory (outside the repo):
`/private/tmp/claude-501/-Users-temporalis/c9178628-fdf5-46d3-a4c3-904de2daad4d/scratchpad/fx/X4-012-UI/captures/sl-C4/`.
`index.html` compares all 48 source mockups, the unavailable baseline entry and
live after framebuffers. The repeated baseline image is labeled explicitly;
missing owned states are not fabricated. Captures do not imply device acceptance.

## Audit disposition

46 C4 service/state blockers are closed. `display` and `pin-forgot` retain the two
state decisions below. All 48 Pro rows have mockup/before/live-after PNGs; button
profiles include capability alternatives. The PR stays draft pending the additional
presentation and C3 scope approval described below.

## Maintainer decisions

PLAN.md:337–338 requires approval for additional unillustrated states. The compact
Settings hub, reader-tools menu, dictionary word entry, storage help/checking
wrappers are captured in the index for that approval. Fail-closed unreadable-code/generic settings-save error
presentations also need that review; their source is included in this draft. C3 omits the full native
Settings escape to retain its flash reserve. The maintainer's final 2026-12-01
decision keeps the native S3 escape and native web Settings on every profile for
0.12. Class-(c) controls in the [migration inventory](retire-native-settings.md)
are planned for a later release, rather than silently removed.

1. `pin-forgot`: Q4 approves **verified** recovery but defines no verifier or
   authority. The informational Back-only screen cannot remove the code. Choose
   a physical verification procedure or an authenticated service protocol before
   implementing the mockup's recovery action. Books and sign-ins must survive.
2. `display`: the retained capability excludes sunlight boost on Pro. The owned
   row truthfully says unavailable. Either accept that device-specific label or
   approve a reusable HAL implementation and its hardware validation scope.

## Maintainer hardware verification (not executed here)

On X4 Pro: Home → menu → Settings; adjust each edge/corner, Cancel and reopen,
restore defaults, Save and restart to confirm persistence. Test reading-line and
Back shortcut changes in a book. Set a known clock, schedule the frontlight and
verify start/end and wake behavior. Set a code, return Home, verify protected
entry, wrong code, Cancel, successful unlock and explicit removal. Confirm that
reading and saved books remain accessible while settings are locked.

For USB, close reading first. Confirm Cancel leaves normal card access; start
transfer, attach a computer, inspect the drive, request disconnect, keep connected,
then disconnect/eject and verify Home and the saved library after restart. Check
missing, write-protected and nearly full cards without changing existing books.
Also boot with a missing card: Back must retain the native error, Retry after
insertion must restart and preserve preferences, and Power off must sleep safely.
On Classic, repeat the transfer with button input. X3 must offer card-removal instructions instead.

On every profile: select a saved SD font, check fallback for a damaged font, and
return to the same reading page. Use a small StarDict dictionary for found,
missing and unreadable entries, confirm a book-specific dictionary and verify
another book keeps its default. In TXT search, cancel/Stop without moving the
page, reopen completed results, then explicitly open a match and verify its real
page. EPUB/XTC should explain that search is unavailable.

Inspect internal free heap, largest allocatable block and task high-water marks;
on S3 also inspect PSRAM. No EPUB binary cache layout changed, so no cache reset
is required. Per-book dictionary selection uses the existing cache directory.

## PR #120 visual parity correction

The review target is Orbify `c8c514c5feb7a77d5e68748cb1677024d670465d`,
`docs/design/booksync-firmware/mockups.html`. Previous state/service closure
claims do not establish visual parity. Fresh comparison evidence is retained in
`~/booksync-review/captures/all/pr120/`; its manifest records image-bound human
verdicts and its provenance records the source, mapping and tool hashes.

Calibration has five full-height edge/corner rows. Selecting the dashed preview
opens the existing restore confirmation, keeping that route without the added
Restore defaults list row. PIN entry uses the dashed instruction box and short
rectangular cells on button devices. Holding Back (800 ms) on Unlock or Wrong
opens the unchanged informational recovery screen without adding an unapproved
forgotten-code link. A short Back retains its previous behavior.

All profiles expose the light entry in Settings. Readers without a frontlight
show the approved explanation with Back only; they cannot edit a schedule or
open clock/time controls. The three light gallery rows intentionally share that
capability state. X3's seven USB rows share the live card-reader panel, with Back
and the existing queued Power off action; they never start USB ownership.

Button search puts its keyboard between the query and actions. Touch keeps its
bottom keyboard dock. Search result columns show the destination section and
native page, rather than a snippet. Standalone `Chapter <number>` TXT headings
(including CRLF and headings split across read chunks) supply the chapter number.
Unstructured TXT uses a Match label rather than inventing chapter information.
The scanner reuses its session with a bounded 32-byte heading buffer and scalar
metadata; it adds no allocation, file handle, task or framebuffer. Actual page
numbers remain native-reader values and vary with fonts/device pagination.

Display sunlight support and Back-only recovery remain pending decisions, not
approved visual deviations. The search-unsupported heading wrap is excluded
from this correction because a shared heading-metrics change owns it.

Maintainer hardware check: on X3 and Classic, open Settings → Light schedule and
expect No built-in light with Back only. On X3, open Card storage and expect Use a
card reader with Back/Power off. On all three devices, check the five calibration
rows, select the preview to restore/cancel, enter/repeat/unlock a code, and check
that Wrong offers only Try again/Back. Hold Back to inspect recovery, then return
without changing the code. Search a TXT containing numbered chapter headings,
confirm chapter/page columns, and open each result at the advertised native page.
No cache reset is needed. No device access or hardware acceptance was performed.

### Stacked typography review

PR #120 is stacked on unmerged typography PR #130 at
`edfb5e60069af71790bc743aa3d71559270253e4`. Conflict resolution retains the
shared font roles, full-canvas frame and explicit disabled-badge API alongside
the C4 controllers, keyboard symbols and recovery behavior. The PR #130 migration
patch is applied: reader tools use `Flow`, and USB Returning requests its paused
badge explicitly. Settings, security, card and font screens also use `Flow`.
Settings rows use the specimen's 62-pixel spacing; the seven-entry hub retains
its bounded 52-pixel rows so the native settings escape remains above the footer.

This review supersedes the earlier parity verdicts: font face/metrics alone are
excluded, but every other visible content, focus, rule, shape, or layout difference
is recorded. Live native values and viewport differences are not approvals.
The hash-bound gallery and its review file hold the final row verdicts.
Sunlight correction and the missing View recovery action remain pending user
decisions, as explicitly requested. No new approved deviations are inferred.

Hardware follow-up (not performed by this task): on X3, X4 Classic and X4 Pro,
open Settings → Device, compare the listed panels and Back/Cancel placement,
enter and repeat a settings code, and exercise reader search and dictionary
navigation. Confirm the keyboard fills the usable width, definition opens with
Back to book focused, and selecting the second search match opens its advertised
native page. No reader-cache reset is needed for these layout changes.


### Acceptance fixture correction

The acceptance rules in `~/booksync-review/acceptance.md` supersede the prior
strict viewport/rule verdicts. X3 proportional reflow, black thin rules, font
faces/glyph shapes and offsets up to four pixels are accepted. Missing content,
wrong fixture values, focus, body line counts on Pro/Classic and clipping are not.

The isolated capture fixtures now seed the approved settings and card serif,
exercise calibration edits to the specimen values through real input, and use
a real TXT whose native matches paginate to pages 18/46/92. A same-length
no-match fixture retains the query “lantern”. Native locator assertions and
second-match navigation remain enabled; production defaults and search logic
are unchanged. Hardware follow-up remains Device → calibration/PIN and reader
search/dictionary controls on X3, Classic and Pro; check initial focus and
opening the advertised second match. No device access is performed here.


### December 1 shared font/stroke stack

PR #120 is rebased on #130 at
`66b2b15dcc889a4f73797e6f53083b0a6a2a9642`. Shared subset fonts, Classic
strokes and focus geometry are retained. C4 adds the primary X3 action prefix
when focus belongs to a row or key, including dictionary Choose, Open match,
settings actions, font selection and PIN/search entry; it forwards the actual
focus unchanged to the shared renderer and avoids duplicating its focused arrow.
The adapter uses bounded stack scratch and adds no heap allocation.

The December 1 acceptance additions apply: specimen annotations are outside
the screen, and cross-PR screens are judged on the relevant stacked build.
Only #120 is changed/pushed. Hardware follow-up (not performed): on X3 compare
Choose/Open match and each settings/PIN/keyboard primary action with row/key
focus, then move to the primary action and verify one arrow and an intact ring.


### December 1 weight correction stack

PR #120 now stacks on #130 at
`e77f6b391ef2704ff6dd65a63570fd94505c23a0`. The shared Bold 700 row
title and action roles are retained, with Regular 400 metadata/body/captions.
C4 has no local font-weight override to remove: all five owned screen families
use the shared row/action helpers; PIN digits, keyboard keys and calibration
instructions retain their regular caption role as specified. The X3 primary
action prefix and controller-owned focus remain unchanged.

Font weight is explicitly judged in every visual pair under acceptance.md;
only face/glyph shape is exempt. Hardware follow-up (not performed): compare
row titles and action labels against regular trailing values on Pro, Classic
and X3, including Dictionary and Search matches, then move focus and confirm
labels retain their weight and exactly one X3 primary-action prefix.

The USB confirmation fixture snapshots its initial Cancel focus once before
button navigation moves to Start transfer. It asserts that initial focus;
production focus and card-transfer behavior are unchanged.

### Connections integration handoff

C4 now stacks on #124 `31e780e7014168ee35cf8463e615a89da1abf9c9`,
which retains #130 `e77f6b391`. The nine-row owned hub keeps indices 0–6
unchanged and appends Wi-Fi (7) and Private connection (8). All hub drawing,
Flow and hit targets use 40px rows, occupying 360px instead of the former
364px. Both rows call the public Connections factory. Settings authorization
and the disabled X3 native escape remain unchanged.

Pinned Orbify c8c514c5 draws the Wi-Fi and Private connection leaf screens;
it contains no parent device-settings-hub specimen. Hub images are layout
proof, not an invented mockup match. The normal Home/menu/Settings scenario
must reach both destinations and return to the same hub on all profiles.
The C4 leaf gallery is regenerated, with pixel identity checked against the
owning C4 capture; Connections captures are checked against #124's owning
images under the combined-build rule. Only the intentional hub rows change.

The unchanged guards also enforce inventory and public include closure.
Inherited #130 source/font assets are explicitly inventoried. Pure shared
style tokens live in the public PresentationStyle value header; the retained
component header forwards to it. Token values and rendering remain identical.
Existing concrete output/input contracts and both C1/C4 frame checks survive
the stack; no rejection rule is removed or relaxed.

#128's Updates fixture needs index 11 after the Connections, Calibration and
About hub additions. Earlier #124 handoff builds used index 9. That branch is not edited here. Hardware follow-up (not run):
Home → menu → Settings → Wi-Fi / Private connection → Back on X3, Pro and
Classic. Expect both Connections destinations and return to the owned hub;
all nine rows and retained actions must fit, with no native X3 Settings escape.
No cache reset is needed.

The first combined build correctly rejected 2,101 generated live translation
keys against the unchanged 2,048-key language-cache capacity. Unused keys were
already stripped. Fifty-three exact-English duplicate labels now reuse existing
semantic keys (32 C4, 20 Connections, and the shared Space key), leaving 2,048
live keys. The source English file, format signatures, cache capacity, limits
and validation remain unchanged. The explicit mapping is recorded in
`handoffs/pr120-language-key-reuse.json`; generator compatibility tests and
rendered pixel identity verify this integration repair.

### December 1 native Settings retention and migration decision

The maintainer's final decision keeps native Settings for 0.12: S3 retains the
on-device escape, and every profile retains `/settings`, `/api/settings` and
`/api/status-bars`. This supersedes the earlier all-profile retirement direction.
The [inventory](retire-native-settings.md) remains the plan for moving class-(c)
controls to BookSync Settings in a later release; it is not a disablement gate.

This slice adds owned About with the retained diagnostics and support export,
and a direct Calibration hub row. Native About, calibration and frontlight
schedule/time rows route to owned screens. Only those three duplicate native
activities are excluded from overlay builds; their source files stay intact.
Release Notes remains with #128. Native About has no licences/credits section,
so none is added. Existing native Settings and web access remain supported.

The final hub preserves existing indices 0–8, appends Screen calibration (9)
and About (10), and uses 32px rows so every row and the retained S3 escape fit
above the footer on X3, Pro and Classic. #128's Updates row follows at index 11
when integrated; that branch is not edited here. About shares native diagnostic formatting and omits unavailable fields. It uses
the compact Settings list rows/dividers and sizes pages from the safe viewport
after reserving actions and the footer, including landscape. Physical X3
chip/CPU data remain real; simulators omit these measurements in the HAL.
Native calibration uses portrait and restores its caller's orientation on exit;
owned native light leaves use the same bounded portrait kit and restore the caller.

Hardware follow-up (not performed): Home → menu → Settings → About / Screen
calibration on all three readers. Page through diagnostics, Cancel each export
scope/confirmation before explicitly saving an export, and inspect the file's
retained exclusions. On Pro and Classic, use More settings → System → About and
Display → Screen calibration / Frontlight schedule / Start / End; expect owned
screens and return to the native caller, with its orientation restored. Check
Save/Cancel and restart persistence, then load the retained web Settings routes.
No reader-cache reset is required.

### Maintainer decisions, December 2

These decisions supersede the pending pin-forgot/display decisions above.
Forgot code uses the specimen's information layout, with short recovery text
replacing View recovery. Put the SD card in a computer and delete
`/settings-code.bin`; X4 Pro may also use USB drive mode. Books, progress,
settings and sign-ins remain in their existing stores. No on-screen action
clears the code. Corrupt records stay locked; held Back also opens instructions
from the unavailable screen.

The dedicated SD record contains a version tag, salt/hash and SHA-256 integrity
check. The former NVS `crossink_pin/v1` record migrates only after SD sync; NVS
`sd_v1` then prevents resurrection when the file is deleted. No backup or temp
code file is restored. Failed or interrupted migration stays locked and retries.
A torn later write leaves a locked record, recoverable by deleting that one file.
No code, credential or hash is logged. HAL storage owns file-handle allocation;
records and hash scratch stay bounded on the stack (each under 256 bytes), with
no new task, framebuffer or long-lived heap buffer.

Sunlight visibility follows the existing saved capability, just like unavailable
light controls; row labels, values, hit targets, action placement and controller
indices all use the same supported-row count. Pro/Classic hide it, X3 retains it.

The documented complete C4 host command includes actual runtime storage tests
compiled against HAL/NVS fault doubles, including all byte corruptions and
power loss at each migration card operation. Run the unchanged three guards,
three native profiles and hardware builds with measure.py as documented above.
Maintainer hardware verification: set a code, reboot and unlock, then remove
/settings-code.bin on a computer and reboot. Expect no code, with books,
progress and sign-ins unchanged. Repeat with a damaged file: protected settings
must remain locked until deletion. On Pro and Classic inspect Display for only
calibration/refresh; X3 also offers sunlight fading fix. No cache reset is needed.

The code file reuses `FilePublish::syncParent()` only as a durability barrier:
the pinned simulator HAL lacks volume sync, so this existing helper fsyncs the
POSIX parent directory there and calls HAL volume sync on hardware. No backup
publication/recovery path is used for codes. The actual-runtime storage test
links that production helper too.


### Coordinator correction: recovery body and final Back action

The recovery steps now occupy the specimen's body position directly below the
heading. Back follows the measured body as the only final action; no text is
painted below it. X3 and Classic use the short SD-card instructions. Pro adds
"On this reader you can also use USB drive mode." through the dedicated
`CROSSINK_APP_CAP_SETTINGS_CODE_USB_RECOVERY` policy, which also requires the
existing USB-drive capability. Classic's general USB-drive capability is retained.
The native regression checks the actual Back target against measured text flow;
the compiler matrix checks Pro, Classic, X3 and USB-disabled Pro selections.
Only pin-forgot captures change. Storage format and recovery behavior are unchanged.
Maintainer hardware check (not executed): hold Back on code entry to open recovery;
confirm the instructions precede Back, fit X3, and mention USB only on Pro.
R12 control review: button-device settings-code entry shares the existing twelve-key
keypad with touch. Left/Right move focus, Confirm presses the key, and Back leaves
the screen. Cancel/Back is the initial action; code removal defaults to Keep.
The same-loop scenario checks that navigating focus never edits the code and
that Back after entering a digit returns to Settings. The old digit/key prose
and dashed instruction box are removed. No new font, allocation or framebuffer.
