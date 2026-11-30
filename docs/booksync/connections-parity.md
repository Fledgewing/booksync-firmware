# C1 Connections parity

Service prerequisite: [#123](https://github.com/Fledgewing/booksync-firmware/pull/123).
Presentation: [#124](https://github.com/Fledgewing/booksync-firmware/pull/124),
depends on #123 and reuses #112 / #114. Both remain draft; no merge.

27 C1 states are implemented. One state has its presentation but needs the
maintainer's production detection contract. This is a C1 update, not a new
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
| `wifi-captive` — decision remains | Typed presentation is tested; no approved production portal signal exists |

The decision is whether Library will report a captive-portal condition, or
which probe endpoint and exact expected response may be used to detect it.
A failed join or generic network error is not enough evidence to claim a portal.
No browser or speculative external probe is introduced.

All 28 states run through production Library, service, admitted worker and actual
screen in the three simulator profiles, including Back, epoch retirement and
real keyboard input. Tailnet control replies, region maps and fault responses are
synthetic hardware evidence; the simulator cannot qualify real authentication.
Wi-Fi scan/join/save uses the simulator HAL and existing credential store.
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
