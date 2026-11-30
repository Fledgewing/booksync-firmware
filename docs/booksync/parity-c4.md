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
  to remove the card. S3's existing native Settings escape remains available.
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

Focused host tests: 39 service/controller cases, plus 27 dictionary/DictZip cases.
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
wrappers are captured in the index for that approval. The calibration Restore
defaults entry and fail-closed unreadable-code/generic settings-save error
presentations also need that review; their source is included in this draft. C3 omits the full native
Settings escape to retain its flash reserve; S3 keeps it. This scope choice also
needs explicit maintainer acceptance before release.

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
