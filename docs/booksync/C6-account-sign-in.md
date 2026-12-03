# C6 manual native account sign-in

The settled maintainer decision remains: ship manual password sign-in
through the supported native server routes. Seven non-phone C6 states are live;
three phone-approval states remain blocked. No device was accessed.

## Round 3 coordinator correction

A verified signed-in account now exposes Sync and Catalog as **Available** when
its actual adapter advertises those capabilities. `AccountSnapshot::syncAvailable`
and `acquisitionAvailable` define this public account-screen availability for
both `AccountPassword::project` and the retained bootstrap projection. This fixes
the Round 2 signed-in capture, which incorrectly displayed Not set. Independent
connector readiness, owners and credentials remain separate worker authority;
service capabilities do not create connector logins or bypass transport checks.
No allocation or new persistent state is added.

The live simulator scenario asserts both published Library and current-form
availability after every successful sign-in/session check. The host adapter test
also varies supported/unsupported capabilities and verifies expiry clears account
availability without inventing connector credentials. Round 3 captures compare
the approved mockup, the actual Round 2 live before frame and the new live after
frame on Pro, Classic and X3.

**Keyboard changes are excluded from #119.** Connections #124 (sl-C1) owns the
shared square docked keyboard. It is still open at the Round 3 review; its landing
is the prerequisite for rebasing and recapturing that shared keyboard. These
captures explicitly precede that integration. Phone approval remains blocked on
the maintainer's issuer decision below.

## Supported boundary

The UI continues to call only `Library`. `services/AccountSignIn` owns the bounded
credential mailbox, command fencing and public display snapshot. The private
`server/bookorbit/AccountPassword` adapter implements native password login,
saved-session verification and one refresh attempt through `AccountHttp`.
`system/LibraryAccount` uses the existing serialized worker/admission path and
existing Wi-Fi credential store. No upstream endpoint, App Attest bypass or
SDK/submodule pin change is introduced.

The route schema was checked against the pinned server source
`c1dd6b4f1947ff50843a155e12e70f1e7d15f0c7`,
`server/src/modules/auth/auth.controller.ts` and its login/native DTOs:

* `POST /api/v1/auth/login`: username, password, `clientKind: native`,
  `deviceLabel: BookSync`; requires the native session fields and active user.
* `GET /api/v1/auth/me`: verifies a saved Bearer access token and matching active
  user before publishing signed-in state.
* After 401, `POST /api/v1/auth/refresh` uses the saved refresh token once, then
  checks `/auth/me` again. Refresh/recheck 401 expires the session. Other errors
  preserve the previous session. 404/426 shows the old-service state; 403 remains
  unsupported, never a fabricated phone/extra-factor or attestation workaround.

HTTPS uses the existing verified native trust policy; redirects are refused.
Explicit HTTP origins follow the existing server-address policy and enable the
isolated local HTTP test server. Authentication responses use a bounded RAM-only
HAL response path, never the ordinary SD HTTP spool. JSON bodies stream from the
write-only credential mailbox rather than constructing a second password body.

## Credentials and authority

The existing `KOReaderCredentialStore` owns an independent optional native session
slot in its existing `/.crosspoint/koreader.json` atomic checkpoint. There is no
new file, vault or credential persistence path. Existing sync credentials,
headers and settings retain their independent meaning. Native access/refresh
credentials use that store's existing device-bound CPV1 obfuscation, additionally
bound to the saved server origin; this is obfuscation, not a new encryption claim.
Unreadable/unknown session records are retained and cannot be overwritten by a
sign-in or an unrelated store save. The password is never persisted.

Worker replies stage candidates only. After join and current-form/current-account
checks, a successful durable checkpoint precedes adoption into the existing F15
Account authority. Back revokes the permit, discards late candidates and cannot
save or publish them. Expiry clears only the session slot and signs out the
account; independent connectors remain intact. New work records the current epoch
so reauthentication after expiry works in the same form. Public snapshots contain
only readiness/capabilities, never passwords, access tokens or refresh tokens.

The account activity explicitly reopens Home-safe network admission on entry and
closes it on exit; Home's exit otherwise leaves reading admission enabled and
prevents all account work. The controller/worker join contract remains unchanged.
The form's expired body now describes a saved native session when phone approval
is unsupported. Existing SDK keyboard/input controls remain in use.

Cold fallible allocations are bounded: one device-lifetime controller/mailbox;
per worker, an approximately 9 KiB response/parser workspace and <=2 KiB staged
session; an optional <=2 KiB session in the existing store. These cannot live on
the 6 KiB worker stack. Work/session destructors erase secret-bearing arrays.
The sole C3 framebuffer is still leased by existing network admission. Account,
controller and new private adapter/HTTP sources are included in the 512-byte
compiler/final-LTO frame checks. These checks are not hardware watermark evidence.

## Live evidence and scope

`test/simulator/account_password.py` starts an isolated HTTP server implementing
only the existing native route shapes and runs the production adapter, actual
boot-initialized authority, Library, worker, credential store and UI. It does not
publish fake account snapshots or assign scenes. Synthetic server credentials
are never printed or captured. HTTP receipts contain only method/path/status.
Each run scans simulator logs and all SD files for plaintext secrets. The 15
runs per profile also preserve unknown-version and origin-tampered session
records rather than overwriting them.

The seven captures on each profile are `account-out`, `account-manual`,
`account-busy`, `account-in`, `account-failed`, `account-old`, `account-expired`.
The checks also cover retry, Start again, actual in-flight Back cancellation,
closed-view paint guards, malformed/redirect/truncated replies, process restart,
saved-session verification and refresh. Touch Back is used on Pro and logical
button Back on Classic/X3. Mockup and before images retain PR #113 provenance;
Round 1 synthetic captures remain historical evidence only.

Capture index (outside the repository):
`/private/tmp/claude-501/-Users-temporalis/c9178628-fdf5-46d3-a4c3-904de2daad4d/scratchpad/fx/X4-012-UI/captures/sl-C6/index.html`.

A separate smoke check starts a fresh isolated instance of the actual pinned
`ghcr.io/bookorbit/bookorbit:3.9.0` image (digest
`79cd9c66c990a82944514e3e82d5be5987f21eda96cb37a378ed1484043716fc`) and its
Postgres, creates only a synthetic local test account, and signs in through the
production adapter. This verifies the existing native password response against
the actual server, beyond controllable HTTP reply fixtures. Its volumes and
containers are removed after the run; no existing test server is modified.

## Precise remaining issuer contract

`account-phone`, `account-wait` and `account-two-step` stay blocked. The missing
contract must identify a supported reader approval issuer endpoint and request
schema; a public readable approval URL separate from a private polling credential;
bounded expiry; explicit pending/approved/expired/denied Check responses; any
extra-factor/browser transition; and the approved native account-session handoff
into this existing credential-store/adoption interface. No such issuer/Check
contract exists in the inspected pinned native password DTO/controller.
Magic-link creation requires an authenticated user and its token-login route is
not a reader approval polling contract. OIDC/browser login and native extra-factor
challenges cannot be inferred from those routes. Do not revive the retired
manifest device-code authority, invent a route, impersonate an official app,
forge App Attest, or make upstream requests/comments to fill this gap.

## Verification without device access

Run the complete account-area host suite (requires CMake, a C++20 compiler,
OpenSSL, pkg-config/libcurl and Python with `fonttools` installed):

```sh
python3 tools/test/test-account-suite.py
```

The runner discovers every executable in the account, account-surface,
credentials, device-index, live-adapter, service-choice, phase-HTTP and retained
credential consumer directories, plus the action-button and existing shared-UI
integration targets. The previous complete gate's executable families remain a
minimum even when shared code moves upstream. It also includes
every target compiling a production or test source changed from the pinned review base,
changed CMake directories, and all sibling executables (`--base-ref` overrides that
base). It builds every selected executable and runs all of its registered CTest
commands, including their fixture arguments, working directories, environment
and GTest disabled-case settings. Registration indices keep duplicate test names
in different binaries distinct. Standalone assertion programs do not need GTest
JSON: CTest's JUnit record proves execution and carries the real result.
It also runs all cases in the boundary, retired-writer, presentation-geometry,
font-subset, shared-table and compact-glyph Python modules, followed by the full
UI/server closure and offline-contract gates. Failures do not hide later targets.
Only the 11 exact retained conditional skips recorded by #130/combo5 may skip:
five backend-specific cases in each HTTP downloader binary and the optional
Adobe supplied-book font fixture. Each is reported by target, case and reason;
every additional skip fails, including all Account-owned tests. No tests are
deleted, disabled or filtered out to achieve a pass.
The real host worker runs all five phase-HTTP
socket-fixture scenarios; inherited external-server settings are cleared so the
command cannot silently use a real server or reduce this to two scenarios.
The other unregistered helper, `scalable_font_subset_compare`, uses its documented
two-font-directory driver when selected; the original fonts are extracted from
the recorded `origin/main` commit, or supplied with `--font-baseline-dir`.
Any other target without a registration or driver fails dispatch.
Per-target logs, JUnit/JSON results and the total
case counts are written to `build/account-host/account-suite-results/`.
Use `--build-dir` and `--out` for explicit external artifact directories.
Use `--root <combined-worktree>` to execute this runner against a combined stack
without editing or committing in that worktree. Reports record both the stack
head and the runner head/hash. The runner's own five regression cases compile
real standalone, argument-taking and GTest programs and verify CTest dispatch,
baseline reporting, Account skip rejection and assertion-failure propagation.

Then build/run the live script for `x4-pro-simulator`,
`x4-classic-simulator`, `simulator-X3`. Build `default`, `x4-pro`, `x4-classic`
and run their existing size/reserve gates. `default` is the constrained C3
X3/X4 environment; the repo's named `x4-classic` environment is an S3 button board.

For later maintainer hardware verification: from Library choose the service,
open Your server, sign in manually to a supported server, verify the checking and
signed-in screens, reopen after restart, revoke the server session to verify
expiry/Start again, reject a password to verify retry, and press Back during a
slow request. Expect no late sign-in and no secret log output. Existing Wi-Fi
credentials remain in the device's existing Wi-Fi store. No cache reset is needed.

## Round 2 final receipts

- 83 focused account/password/form/retained-adapter host tests pass; eight
  retired-writer/frame-guard tests pass, including 512-byte acceptance and
  513-byte rejection for both new private adapter source files.
- UI/server boundary scans, 22 rejection cases, isolated UI compile/link and two
  offline stub boots pass. Offline stubs remain test-only.
- All three final native builds pass. All 45 live HTTP scenarios pass (15 per
  profile), with 21 live state captures, Back, retry, expiry, cancellation,
  restart, refresh, framing, redirect and unreadable-store checks. All three
  existing 14-state form regressions pass; the Pro synthetic staged-service
  regression also passes, without counting it as live auth evidence.
- All three profiles sign in and verify the saved session against the actual
  pinned native server: six process runs. The isolated server and its volumes
  are removed after the checks.
- The active gallery contains 41 mockup/before/after PNGs. CRCs, image hashes,
  lossless framebuffer bytes and local links pass. Manual, signed-in, expired,
  Classic busy and X3 manual frames were visually inspected. Three supplemental
  actual-server signed-in PNGs and the historical gallery remain available.

| Profile | Image bytes | Free app-slot bytes | Linked static RAM |
| --- | ---: | ---: | ---: |
| default | 6,418,880 | 134,720 | 92,524 |
| x4-pro | 6,222,816 | 330,784 | 153,760 |
| x4-classic | 5,936,576 | 617,024 | 150,048 |

All three firmware profiles pass the unchanged 131,072-byte reserve,
partition/map, retired-writer and final compiler-frame gates. C3 has 3,648 bytes
above that reserve. Linked static RAM does not measure runtime free/largest heap,
PSRAM demand or task high-water marks; no hardware acceptance is claimed.
Production auth implementation is `e6d978f08`; `49065aab4` corrects only the
corrupt-session test setup. The final documentation commit changes no runtime
behavior. The source and Orbify/SDK pins are unchanged by validation. Firmware
and simulator builds run serially per checkout using the isolated toolchain;
native validation uses `/private/tmp/booksync-sl-c6-native`.

Full logs (including initial failures), binary hashes, firmware artifacts,
size/frame receipts, actual-server receipt/reproduction script, and the gap-table
snapshot are outside the repo under `captures/sl-C6/validation/round2/`. The
external gap table records seven closed rows and precisely three blocked phone
rows. No merge, upstream mutation, pin change or device access occurred.

## Round 3 receipts

Implementation `fed4416ac` passes 7 password adapter, 44 account/service and
19 form/controller host tests. UI/server source boundaries pass. All 45 live HTTP
runs pass on Pro/Classic/X3, with explicit Library/form capability-derived
availability assertions after login, restart/session checking and refresh.
All 21 state captures are refreshed. The index compares the approved mockup,
actual Round 2 live before and Round 3 live after; 49 unique PNGs pass CRC/hash,
lossless framebuffer and link checks. Signed-in captures are visually checked
on all three profiles. The actual pinned native-server login/check smoke also
passes on all three (six processes), with its isolated containers/volumes removed.

| Profile | Image bytes | Free app-slot bytes | Linked static RAM |
| --- | ---: | ---: | ---: |
| default | 6,418,912 | 134,688 | 92,524 |
| x4-pro | 6,222,848 | 330,752 | 153,760 |
| x4-classic | 5,936,624 | 616,976 | 150,048 |

The unchanged reserve/partition/map/retired-writer/final-frame gates pass for all
three firmware profiles. No static RAM or heap allocation is added by the
availability calculation. These remain compiler/link measurements, not device
heap or watermark evidence. Full logs, hashes, live receipts and gate reports
are in `captures/sl-C6/validation/round3/` outside the repository.

Keyboard code is unchanged; #124 remains open, so its rebase and shared-keyboard
recapture are pending landing. Phone issuer rows remain blocked. No devices,
merges, upstream mutations or Orbify/SDK pin changes occurred. Later maintainer
hardware check: Library → Your server → manual sign-in on Pro/Classic/X3; expect
Sync/Catalog Available only for supported adapter services, and confirm expiry
removes account-derived availability while independent logins remain intact.
No cache reset is needed.

## PR #119 parity correction

The prior Round 3 parity claim was incomplete. Classic and X3 are both button
profiles: account screens now explicitly request `Back · Select · Previous · Next`
and the shared footer gives that label the space left by the brand. The account
manual keyboard follows the approved three-row, ten-column grid. Pro docks it
above the footer; button profiles place it after the actions. Holding the period
key opens the complete SDK keyboard for numbers, punctuation and case; it uses
the existing SDK key tables and shared drawing/hit-test geometry without another
allocation or framebuffer. The initial uppercase key legends retain the SDK's
lowercase output, as before.

The live busy scenario now waits for the published Busy scene and eight activity
loops before requesting its capture; worker startup alone did not establish that
the foreground activity had polled that scene. No synthetic Busy state is used.
The expired presentation restores the approved QR/link copy. This is visual
parity only: production issuance of that QR/link remains part of the unresolved
phone approval contract above, and Start again still falls back to manual entry
when phone approval is unsupported. This limitation is not user approval of a
deviation or evidence that phone approval works.

Reproduce the comparison with the parity-gallery tool at `ab56eca3`, Orbify
`c8c514c5feb7a77d5e68748cb1677024d670465d`, and its `specs/pr119.json`.
Review all ten rows on Pro, Classic and X3; keep `account-phone`, `account-wait`
and `account-two-step` blocked, regardless of renderer fixture appearance.
Artifacts live outside Git at `~/booksync-review/captures/all/pr119/`.

Later hardware verification (not performed in this work): Library → Your server,
exercise every non-phone state on X3/Classic/Pro; confirm button hints, compact
keyboard entry and held-period access to all SDK keys, masking, the visible
Signing in screen and Back during a delayed request. No cache reset is needed.

The held-period regression also caught a simulator input shim defect:
`wasScreenTapped(x, y, heldMs)` used the HAL duration even for mapped synthetic
contacts, which bypass the HAL. The SIMULATOR-only duration now uses the injected
contact's start time. Physical input handling and firmware code are unaffected;
the form regression exercises the same held-period route on all three profiles.

Visual inspection of the new capture showed that waiting extra loops alone did
not fix X3 Busy: C3 network admission parks the sole framebuffer before the
foreground form gets its next poll/render. The account worker now waits for the
visible form's exact Busy form/revision to finish rendering before taking work
and entering admission. A small RenderLock-guarded presentation fence records
only two IDs, the scene and visibility; no view copy, allocation or framebuffer
is added. Headless work is unaffected. The live Busy check now also rejects any
retained editable field or keyboard target, rather than trusting service state.

## Stacked shared typography follow-up

This branch is rebased onto unmerged #130, pinned at
`30303c1cbe03bb4ede38e9ceba923142ebbcd366`. The footer resolution retains both
#130's selected-caption-face width measurement and this branch's room for the
complete button hint. Account forms now use the shared `Flow` rather than the
old duplicated 26px title offset. The touch keyboard divider includes its CSS
border pixel, and the local button-keyboard focus outline follows the specimen's
3px outline with 2px separation. Input and sign-in controllers are unchanged.

The refreshed gallery compares the exact #130 base to this account branch,
against the same pinned Orbify source and unchanged #129 tool. The December 1
acceptance rules supersede the earlier font-only audit: APPROVED stamps are
mockup annotations, thin gray rules can be black on the one-bit panel, and the
proportional X3 viewport is exempt when content is preserved. These exemptions
are not approved screen deviations. Phone, waiting and extra-step production
routes remain blocked on the same server contract decision.

Account actions use the shared drawActions helper without local border or focus
overrides. #130 owns the main action border, gap, stroke and growing outer radius.
The compact keyboard has a separate key outline matching its specimen (3px
stroke, 2px gap, 5px key radius plus the 5px outset); it does not draw over the
shared action outlines. The complete button footer hint remains an account
integration requirement, using #130's caption metrics.

The strict stacked audit also found an X3 measure issue: its wider runtime canvas
made the signed-in body one line and moved the rows/actions up by a line. Account
paragraphs now cap their measure at the approved 444 design pixels, scaled by the
existing Frame unit. The same bounded paragraph frame drives Flow measurement
and painting; controls retain runtime dimensions. This adds only small stack
values and no heap allocation. The corrected capture must keep the two-line
signed-in body and the associated row/action positions.


The shared weight follow-up supplies Bold 700 row titles and main action labels,
with Regular 400 body, trailing values, footer and compact key labels. Account
screens select these shared roles; there are no local row/action font-weight
overrides to remove. Font weight is part of parity acceptance on every profile;
only face/glyph shape is exempt. Presentation Kit checks actual painted row and
button ink in addition to source-face weight metadata. The widget 600 and Word
400 roles remain owned by #130 and are not remapped by this account screen.


The native small-text follow-up keeps the Account footer at hinted native
12px/400 and row values / Back at native 14px/400 or 700, selected by the shared
role table. Account has no local bitmap scaling or weight override for these
roles. Clock and rich-widget adapter migrations do not apply to this screen.
The calibrated weight rule judges sub-14px text by its actual role face; larger
uncertain samples use the specified 50%-threshold density comparison. Wrapping,
clipping, copy, focus and controls remain mandatory on every profile.


The lossless metric-packing follow-up changes storage/decoding only. Account
captures must remain byte-identical to the prior owning PR head, not merely
visually similar. Run the complete host suite above before the three native and
firmware profiles. Any changed capture requires explanation and a strict row
review; a passing focused filter does not establish complete-suite coverage.


The public geometry header, compatibility wrappers, font-input classification,
four refreshed include lists and Continue radius assertion correction are owned
solely by #130. This branch uses `booksync/interface/Style.h` through those
wrappers and carries no duplicate outline header or shared inventory repair.
Its remaining inventory changes classify only the Account feature's own inputs.

The documented account command explicitly runs all three standalone guards:

- `python3 tools/test/test-ui-boundary.py`
- `python3 tools/test/test-server-boundary.py`
- `python3 tools/test/test-library-contract.py`

Each guard has its own exit result and retained log in the complete-suite report.
All must pass with zero errors; the source boundary checker and its rejection
fixtures are never modified or exempted. The account suite still runs every case
in each selected executable and includes all consumers of its changed sources.


## Unreadable retained credentials (2026-12-01)

The retained native codec accepted binary legacy decode results, including a
damaged CPV1 marker, and checksum-valid binary plaintext after a subsequent save.
Both now reject control bytes and invalid UTF-8 without logging values. The
F26b importer independently verifies CPV1/checksum but previously checked only
embedded NUL in the decoded text (`import/Credentials.cpp:179-186`); it now uses
the same pure text validator before publishing a private retained login. It
leaves the source bytes unchanged and requires fresh sign-in if unresolved.

The account web password path remains transient (`server/bookorbit/AccountPassword.cpp:161-176`
and `:248-249`); it checkpoints a session, not an encoded password. Sync
normalization (`server/bookorbit/Auth.cpp:89-101`) derives the legacy sync key
before handing it to the existing transport/store. No second CPV1 encoder was
found in F37c, F26b or the slim-upgrade retention path. Binary source credentials
are rejected before either restore or authentication.

`CredentialDecodeTest` exercises the real retained codec with synthetic hardware
only; `BookSyncCredentialsTest.ValidatedBinaryPasswordNeverBecomesRetainedLogin`
uses an independently encoded synthetic fixture and checks no publication,
restore or authentication. Both fail against their original production source.
The incident's initial byte corruption and introducing device build remain
unproven: a synthetic damaged marker reproduces the reported prefix class, but
there is no original corrupted record to attribute it. No real secret or device
identity is needed or recorded.


### Maintainer decisions, December 2

0.12 supports password sign-in only. Sign in, Sign in again and retry open the
existing username/password form directly. Phone, waiting and two-step screens,
QR rendering and approval polling are removed from firmware navigation and code.
A two-step response stays an unsuccessful sign-in; no App Attest is forged or
bypassed. BookOrbit transport/session details remain in the plugin. Retired
numeric action values are rejected, even when an adapter advertises phone support.

Verify with `python3 tools/ci/host.py`, the three unchanged guards, all three
native profiles and all three physical builds followed by `tools/ci/measure.py`.
Run `test/simulator/account_forms.py`, `account_sign_in.py` and
`account_password.py` for each profile. On hardware (maintainer only), open
Your server → Sign in and retry a failure: both must open password entry directly.
Check cancel, restart/session restore and saved-book access. No cache reset.
