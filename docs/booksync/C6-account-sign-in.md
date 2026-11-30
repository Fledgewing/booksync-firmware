# C6 account sign-in prerequisite and remaining decision

C6 implements the neutral staged-auth service before connecting the existing
F37a renderer. It does **not** close the ten live-parity rows. Synthetic plugin
captures exercise the service and Library, not a shipping authentication server.
The production adapter continues to open Limited. No device was accessed.

## Reuse and implementation

Read PRs #112, #113 and #114, `feat/f15-account-auth`, `feat/f37a-account`,
`feat/f37b-account`, `feat/f37c-account-confirmation` and the integrated F46a adapter.
The existing F37a screens, input controller and translations are reused unchanged.
PR #113 owns reminder/service-picker presentation; #114 owns foreground Wi-Fi
leases. C6 uses the existing serial worker/admission and saved Wi-Fi store rather
than adding another worker, radio initializer, store or direct UI transport.

`services/AccountSignIn` has a single bounded credential mailbox, typed outcomes
and a separate public display snapshot. Commands queue work without transport.
`takeWork` freezes the mailbox; `run` executes on the admitted worker; `settle`
adopts only after join. Back revokes the adapter's cancellation permit immediately,
retires the form and rejects late candidates. Account/selection changes also
retire the form. Approval expiry uses bounded monotonic elapsed time, including
clock wrap; an expired Check can never adopt a late successful reply. Waiting
clears the displayed QR/link. No automatic approval polling is added.

The adapter factory receives the actual F15 Account authority. F15's existing
`authenticate` path adopts immediately; the new guarded `adoptStagedAccount`
seam lets a verified candidate update that same authority locally after join,
without another authentication request. Tests cover stale/malformed/unsupported
adoption, App Attest failure and preservation of explicit user connectors.
Successful main-loop adoption clears the old reader capture binding before
publishing the new account.

The adapter owns the private approval session and staged credentials. It must
use bounded transport timeouts, check the supplied permit between operations,
validate its public approval URL (never expose a polling token), stage candidates
without changing the current account, and implement local atomic `adopt` against
the real F15 account authority. Adoption must advance the account epoch and keep
independent user connector logins. `discard` erases candidates/approval sessions
without signing out the previous account. No transport, secret storage, refresh
or connector provisioning is invented by this service. An App Attest requirement
must normalize to Unsupported/Limited; TwoStep is reserved for an actually
supported extra-factor/browser flow, never an attestation workaround.

`system/LibraryAccount` allocates the <=2560-byte mailbox once only when
`ServerAdapter::accountSignInAdapter()` supplies a supported implementation.
It must survive the UI and worker, so it cannot live on either small task stack.
The default retained-only adapter returns null and allocates no mailbox.
All attempts reuse it. C3 retains the existing sole-framebuffer admission path;
admission starts outside RenderLock. Account work waits for an active sync to
join; it cannot steal the worker or prevent sync polling. Both new account source
files and the F15 Account implementation join the existing 512-byte compiler
frame gate, including final LTO evidence. The guard accepts 512 bytes and rejects
513 bytes for each of these files in focused negative fixtures. These are compile/link
limits, not hardware heap or stack-watermark measurements.

## Decision needed before production activation

Identify the **supported BookSync plugin/server adapter or broker contract** that
issues reader approval sessions: request URL and schema, public readable approval
URL, private polling credential, bounded expiry, Check pending/approved/expired
replies, and the approved account-session/connector adoption and secure storage
contract. Supply a local controllable test endpoint for live scenarios.

The pinned design at Orbify `origin/feature/0.12.1`,
`docs/design/bookorbit-account.md:14–37`, documents password native login and
explicitly defers OIDC/browser login. It documents no reader device-code/phone
approval endpoint; it also says native TOTP challenges are absent from that pinned
login DTO. The checked-out upstream source was also verified at
`c1dd6b4f1947ff50843a155e12e70f1e7d15f0c7`:
`server/src/modules/auth/auth.controller.ts:59–244` has native password/OIDC and
magic-link routes, but no reader approval issuance/Check endpoint. Magic-link
creation at `:211` requires an already authenticated user; token login at `:237`
is not a reader approval/polling contract. No route or polling authority is inferred
from those APIs.

The firmware adapter (`server/bookorbit/LiveAdapter.h`) advertises
retained sync/acquisition credentials, not a web-account session. The manifest
plugin device-code path in the retired PluginCatalogActivity is not an authorized
BookSync account authority and must not be revived as one.

Choose a supported broker/adapter contract, or approve a manual-only first
increment using the documented native password API, with an explicit session
vault/refresh and connector-provisioning contract. Manual-only cannot close Phone,
Wait or approval expiry parity. No fake App Attest, official-app impersonation,
invented upstream route, upstream request/comment, or disabled verification is
an acceptable substitute.

## C6 rows

| Row | Service/Library status | Live parity |
| --- | --- | --- |
| account-out | Initial state, capability-gated | Pending supported adapter |
| account-in | Joined candidate adoption and account epoch transition | Pending supported adapter/account authority |
| account-manual | Bounded write-only input and unconditional erasure | Pending password transport/session vault |
| account-busy | Queued/running operation, duplicate coalescing | Pending supported transport |
| account-phone | Validated public link; private approval stays in adapter | Pending approval issuer contract |
| account-wait | Explicit Check pending; no QR/link in Wait | Pending Check contract |
| account-expired | Local monotonic expiry and late-success rejection | Pending approval issuer/expiry contract |
| account-failed | Typed failure, retry, previous login unchanged | Pending supported transport |
| account-two-step | Typed extra-step result; phone retry | Pending supported factor/browser contract |
| account-old | Typed incompatible-service result | Pending capability/version contract |

Every row remains blocked C6. No fixture is counted as a production parity match.

## Validation and captures

The focused account service tests cover successful Check and manual sign-in,
erasure, failed adoption, Back during work, stale epoch/service, duplicate and
wrong-scene commands, expiry across clock wrap and during Check, retries, typed
failures, unsafe public URLs and launch failure. Existing F15 account and F37a
controller tests remain required.

`test/simulator/account_sign_in.py <profile> <outside-repo-directory>` drives a
synthetic plugin through the real service, Library facade and account activity.
Each of the ten states is reached by commands and worker completion, not by
assigning a display scene. Each capture is followed by actual Back input and a
closed-view no-paint/no-plugin-call check. This proves local integration only;
there is no production server/HTTP evidence. Its joined synthetic thread does
not qualify the radio/admission path with a supported auth adapter. Physical
reserve receipts cover the shipping retained-only adapter; any future enabled
adapter/vault/payload must be measured again.

Capture index (outside the repository):
`/private/tmp/claude-501/-Users-temporalis/c9178628-fdf5-46d3-a4c3-904de2daad4d/scratchpad/fx/X4-012-UI/captures/sl-C6/index.html`.
Mockups and before renderer fixtures retain PR #113 provenance. After images are
labeled synthetic service evidence; unavailable production captures are explicit.
Build/size and test receipts are retained beside the index under `validation/`.

## Maintainer hardware verification after the adapter exists

On X4 Pro open Library → Account → service → Continue. Verify sign-out/signed-in
values, manual keyboard at the bottom, password masking, phone QR and full live
link, explicit Check/Wait, expiry/retry, failed credentials, extra-step guidance
and old-service response. Back from every state must return without late repaint
or a late sign-in; repeat while a request is in flight and during service/account
changes. Repeat with Classic/X3 buttons. Offline saved books must remain usable.
Inspect internal free/largest RAM and worker high-water marks on C3; verify its
single framebuffer restores after admission. Existing saved Wi-Fi credentials
must be reused, with no secrets in logs. No EPUB/cache reset is needed.

## Final local receipts

- 44 account tests, 19 existing account controller tests, 52 Library/index tests,
  and 8 retired-writer/final-frame guard tests pass. The new concurrency case
  retires the form while the adapter callback is actually executing, observes
  permit revocation, then rejects its late Ready reply without adopting a login.
- UI/server source boundaries and 22 rejection cases pass. The final isolated
  UI compile/link and both retained-only offline stub boots pass.
- All three final simulator builds and all nine affected scenarios pass. Each
  profile has 10 command-driven C6 frames, 14 existing form frames and 5 existing
  picker frames, with geometry, epoch, Back and closed-view checks. Pro uses
  touch on the header Back link; Classic/X3 use logical Back. After captures use
  runtime `59fd758f`; they remain synthetic plugin evidence, not live HTTP auth.
- The capture index has 50 PNGs (10 mockups, 10 before fixtures, 30 service after
  frames). PNG chunk CRCs, lossless framebuffer conversion, image hashes and all
  local gallery links were checked. Manual and phone frames were visually checked.

| Build profile | Image bytes | Free app-slot bytes | Linked static RAM | Embedded source |
| --- | ---: | ---: | ---: | --- |
| default (C3, X3/C3 X4) | 6,408,544 | 145,056 | 92,476 | a1270a05 |
| x4-pro | 6,213,504 | 340,096 | 153,720 | 59fd758f |
| x4-classic (configured S3 button profile) | 5,927,456 | 626,144 | 150,024 | bb0fa117 |

All three images pass the unchanged 131,072-byte reserve, partition/map,
retired-writer and final-frame gates. `x4-classic` uses the S3 board configured in
`platformio.ini:679–680`; it is not evidence of flashing a C3 Classic device.
The application implementation is unchanged after `a1270a05`; subsequent runtime
commits add simulator touch Back and the host in-flight cancellation test. The
final documentation commit does not change application behavior. No hardware
heap, largest-block, PSRAM or task high-water mark is claimed.

Builds used the isolated `/private/tmp/booksync-sl-c6-pio-core`; final native
validation used `/private/tmp/booksync-sl-c6-native`. The first same-checkout
native build lost temporary objects during overlapping build configuration;
final profiles were built serially in the isolated checkout. An initial C3 tool
startup failed to import SCons FortranCommon; its source matched the installed
package and imported successfully, and the unchanged-toolchain retry passed.
Initial failure logs and final receipts are retained with the captures. No
failing scenario was hidden or converted into a live-parity match.

On the current shipping adapter, a maintainer's hardware check should still see
Library → Account → Limited, with Back returning normally and saved books usable.
The full live sign-in checks above await the supported adapter contract. **C6
remains 0/10 live rows closed and 10/10 pending.**
