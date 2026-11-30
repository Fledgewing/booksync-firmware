# C6 manual native account sign-in

Round 2 follows the settled maintainer decision: ship manual password sign-in
through the supported native server routes. Seven non-phone C6 states are live;
three phone-approval states remain blocked. No device was accessed.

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

Run the touched account/form/adapter host targets and UI/server boundary guards,
then build/run the live script for `x4-pro-simulator`,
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
