# C1 Connections parity

Service prerequisite: [#123](https://github.com/Fledgewing/booksync-firmware/pull/123).
Presentation: [#124](https://github.com/Fledgewing/booksync-firmware/pull/124),
depends on #123 and reuses #112 / #114. Both remain draft; no merge.

All 28 C1 states are implemented, including the settled configured-Library
health contract for captive detection. This is a C1 update, not a new
whole-gallery parity count. User-visible acceptance remains with the maintainer.

| States | Production path |
| --- | --- |
| `wifi-list`, `wifi-empty`, `wifi-scan` | Library epoch → admitted foreground HAL scan; bounded pages |
| `wifi-hidden`, `wifi-password` | SDK keyboard → write-only bounded command input |
| `wifi-joining`, `wifi-save`, `wifi-ready`, `wifi-failed` | Real join → explicit existing-store Save/Not now; bounded failure |
| `wifi-forget` | Saved-row long press / button shortcut → confirmation → existing-store deletion |
| `private-off`, `pair-loading`, `pair-scan`, `pair-checking`, `pair-unapproved`, `pair-connected` | Library command → admitted Tailnet worker → joined/validated public approval link; explicit Check |
| `pair-failed`, `pair-expired`, `pair-no-wifi` | Transport failure, ten-minute local presentation expiry, or unavailable saved Wi-Fi |
| `relay`, `relay-regions`, `relay-empty` | Fallible route write and validated bounded public last-stopped region cache |
| `private-logout`, `private-repair` | Confirmation → admitted unpair → confirmed joined-flag clear |
| `network-wait`, `network-refused`, `network-recover` | Existing owner, reading refusal, or failed admission/teardown |
| `wifi-captive` | Real configured Library adapter health probe: redirect, HTML or TLS hostname mismatch after IP assignment |

The captive probe uses only the selected configured Library connector's private
adapter and its public health endpoint. It sends no credentials, follows no
redirect and never adds a third-party probe. Missing configuration skips the
request. Generic TLS, DNS and timeout failures do not imply a captive portal.

All 28 states run through production Library, service, admitted worker and actual
screen in the three simulator profiles, including Back, epoch retirement and
real keyboard input. Tailnet control replies, region maps and fault responses are
synthetic hardware evidence; the simulator cannot qualify real authentication.
Wi-Fi scan/join/save uses the simulator HAL and existing credential store.
The captive state comes from a real local HTTP redirect through the production
HAL and adapter; host tests also exercise HTML and precise TLS evidence.
Password and approval-link canaries are absent from logs. No fixture Library
supplies the screens. Independent host tests cover bounds, stale commands,
late results, invalid regions/links, paint-before-admission and privacy.

Captures live outside the repository at:
`/private/tmp/claude-501/-Users-temporalis/c9178628-fdf5-46d3-a4c3-904de2daad4d/scratchpad/fx/X4-012-UI/captures/sl-C1/index.html`.
Each row has its approved mockup, an honest actual pre-C1 Settings entry frame
(the owned screen was absent), and unretouched live after frames for Pro,
Classic and X3. `provenance.json` records source revisions and image hashes.

Hardware follow-up and service ownership/cache details are in
[connections-service.md](connections-service.md). No device was accessed,
Orbify pin changed, or upstream PR/issue/comment created.

Round 2 keeps the encoded QR during pending approval on Pro, Classic and X3,
reusing the existing 512-byte workspace (no additional QR buffer). Pro touch
uses the approved thirty square keys below a separate footer, including drawn
delete and confirm glyphs. The SDK's full letter/symbol sets remain available:
hold delete for symbols and confirm for case. Classic and X3 use the same thirty-key grid inline before the actions.
Button entry starts on the first key; Previous/Next moves focus, and the
orientation-aware Left/Right controls select symbols/case. Live input exercises deletion and confirmation with the existing
credential store, and every pending-approval capture asserts encoded QR geometry.


Parity correction for PR #124 uses Orbify mockups at
`c8c514c5feb7a77d5e68748cb1677024d670465d` and the gallery tool from PR #129
at `ab56eca3`. Approval/Waiting now precedes the QR and readable approval link.
X3 preparation, reading refusal and recovery use their own approved messages.
The English source already specifies “Choose network”; fresh generated strings
and simulator builds are required when checking ready/failed captures.

Review artifacts: `~/booksync-review/captures/all/pr124/index.html`.
These are simulator observations, not physical-display acceptance. On hardware,
open Settings → Connections → Other network and a secured network: check the
Pro dock and Classic/X3 inline grids, type/delete/confirm, and switch symbols and
case. Open private pairing and check Approval/Waiting above the QR/link. Verify
ready/failed say Choose network; on X3 exercise preparation, reading refusal and
recovery and compare the full messages. No EPUB cache reset is needed.


The remaining focus/marker correction keeps network and relay list rows
navigable while displaying the approved X3 primary-action marker. Private
connection status opens with Turn on focused, and the paired status opens with
Done focused on button readers. The focused scenario presses Select through
Turn on → Check → Done using the production activity and worker.
On hardware, also check these initial actions and the Connect, Save and Choose
markers while moving through network and relay rows; no cache reset is needed.


The Connections branch is stacked on typography PR #130 at
`edfb5e60069af71790bc743aa3d71559270253e4`. It preserves the Connections
controllers, network admission and input behavior, and uses the shared Flow
and tracked section caption roles for measurement and painting. Strict review
now records all non-font visual differences, including fixture values and QR
illustration/link differences, instead of treating those as matching rows.
Hardware follow-up remains Settings → Connections: compare caption/title/body
spacing, list and keyboard offsets, and Check/Cancel placement after pairing.

The Pro keyboard dock keeps its existing footer height but now uses the shared
footer's measured right alignment and vertical centering. Button keyboard focus
uses the specimen's two-pixel gap and three-pixel outline. Remaining native X3
viewport extent, one-bit row rules, live QR/link and fixture-value differences
must be reported by the strict gallery review; they are not approved deviations.


Acceptance uses `~/booksync-review/acceptance.md`: X3 proportional reflow,
1-bit thin rules, glyph/raster shapes and offsets up to four pixels are accepted.
The gallery fixture enters Book nook through the live keyboard, selects Automatic
without renaming the real Match library route option, and uses translated Region
one/two specimens. Connections maps known region codes to readable translated
names, retaining unknown codes as fallback without changing stored route values.
Name-entry instruction tracking is bounded to half a pixel to preserve the
specimen's one-line body on Pro/Classic; longer translations still wrap normally.
Approval QR uses the smallest fitting byte-mode version, a four-module white
quiet zone and integer modules of at least two physical pixels. The normal link
fits inside the specimen's action footprint; unusually long links may grow the
block to remain readable. Scannability is checked by decoding the captured
framebuffers, including the maximum-length-link scenario, without a device.
Hardware follow-up: Other network → type Book nook; Private connection → Check;
Connection route → Automatic / Choose a region. Compare initial focus, readable
region names and Check/Cancel placement; scan the approval QR with a phone when
hardware qualification is later authorized. No cache reset is needed.

The Pro/Classic captive heading retains its specimen two-line layout so the
body and actions keep their vertical positions with the shared serif face.


The weight follow-up stacks on #130 at
`e77f6b391ef2704ff6dd65a63570fd94505c23a0`. Connections retains shared Bold 700
row titles and action labels, with Regular 400 body, row values, keyboard labels
and footer text. Its bounded name-entry tracking adjustment uses the shared Body
weight for measurement, baseline data and painting. Font weight is checked as a
parity criterion on every device pair; only font face/glyph shape is exempt.
Hardware follow-up: Settings → Connections, compare Wi-Fi/route row titles and
action labels against the regular metadata/body/footer while navigating focus.
No cache reset is needed.


## Normal-menu navigation integration

The combo finding is combination-only: #124 alone still opens native Settings
on Pro, Classic and X3. The focused `connections_navigation.py` scenario starts
Home and drives Home menu → Settings → Wi-Fi and Private connection through
normal input, checking the actual Connections destinations and Back parent. It
never calls the Connections factory or capture entry. Only the private-network
device response is synthetic; Wi-Fi uses the simulator HAL.

#120 redirects X3 to its owned device-settings hub, which is absent on #124 and
has neither Connections entry in combo `6e7ac854`. The exact #120 change, an
apply-checkable patch, integration-test instructions and #128's shifted Updates
index are recorded in [the route handoff](handoffs/pr120-connections-route.md).
No other PR branch or combo worktree is edited. The combined route remains
unfixed until #120 applies and validates that change.

This change touches simulator tests and documentation only. The existing
28 matches / 0 differs / 0 blocked C1 gallery at `c672a7e12` remains unchanged;
it is not presented as a new capture or as proof of normal-menu reachability.
Hardware follow-up, when authorized: Home → menu → Settings → Wi-Fi and
Private connection on X3, Classic and Pro, then Back to Settings. With #120
stacked, use the owned hub, including on X3 with native escape disabled. No
cache reset is needed. No device access was performed.


## Pairing QR panel correction

The independent combo2 audit correctly found that the former 116px symbol and
extra raw URL did not match the approved panel. Both pending-approval states
now retain a 194px outer panel (190px plus the 2px outline), with the largest
integer modules that fit its interior including a four-module quiet zone. The
normal version-3 link uses 5px modules; the longest 255-byte link uses version
10 with 2px modules. The raw URL is encoded only, not drawn as tiny text.
The translated Phone sign-in label uses the shared 14px bold role below the
panel, outside its quiet zone, without moving Check/Cancel. This keeps readable
text away from encoded modules. No additional QR buffer or allocation is added.

The focused capture scenario now retains the longest link through both Pair
this reader and Not approved yet. Run `test/simulator/connections_qr.py` against
the generated gallery to decode all twelve native symbols and verify their
actual panel bounds, maximal module sizes and white quiet zones. Hardware
follow-up, when authorized: open private pairing, scan the displayed QR with a
phone, leave it unapproved and choose Check, then scan again. Expect both states
to retain the same panel and actions. No cache reset is needed.


The combined-build QR audit supersedes the earlier compact-QR match claim.
Pair scan and Not approved yet now use the specimen's 194px outer panel,
including its 2px outline. The real code uses the largest fitting integer
module size with four white modules per edge: 5px for the ordinary fixture
and 2px for the longest 255-byte approval link. No raw URL is painted. The
14px bold Phone sign-in label sits outside the encoded modules and quiet zone,
in the gap before Check. Actions move down 4px to clear the focus ring, within
the acceptance tolerance. No new QR workspace or heap allocation is introduced.

The focused pixel decoder checks both states and both link lengths on all three
profiles (12 decoded captures), including panel outlines, largest fitting
module size, quiet zones and the exact decoded bytes. Run it after the gallery:
`python test/simulator/connections_qr.py --gallery ~/booksync-review/captures/all/pr124 --out ~/booksync-review/captures/all/pr124/validation/qr-panel-decode.json`.
Hardware follow-up, when authorized: open Private connection → Turn on, scan
the full-size panel, choose Check before approval, then approve and Check again.
Expect a readable Phone sign-in label, complete focus rings, and return to the
paired state. No device access was performed and no cache reset is needed.
