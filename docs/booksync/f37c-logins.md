# F37c independent logins and sign-out

This draft implements the approved 31-state / 93-view foreground inventory for
X4 Pro, X4 Classic and X3. The maintainer's 2026-12-01 approval in the task takes
precedence over the proposal's older NEEDS APPROVAL stamps.

The implementation adds explicit public connector origins, masked independent
entry, an explicit derived-key toggle, inline errors, origin results, safe
confirmation focus, and owner/form-correlated delivery. Local sign-out and
removal use the same Account authority as native sign-in. No new sync writer,
transport, device access, connection unpairing or reader/cache change is added.

Navigation is Library → account/service choice → Continue → Your server. The
summary's service rows open the selected login. Cancel/Back clears transient
input and returns to the same row. Sign in again opens the existing account
form as an Activity result child; only its exact correlated adoption can show
origin results. Done/Back returns to summary. Stay signed in and Keep it are
initially focused and Back has their non-destructive effect.

A pending login delivery is retired on Cancel/Back. Account epochs and process-
unique request IDs reject a result from an earlier form, including reopening in
the same epoch and A → B → A. Retired controllers do not read Library values.
Foreground loops yield to queued navigation, so an epoch change cannot make a
retiring form pop and discard its pending replacement. Paint uses cached values only. Passwords are write-only command input and are
cleared even on unsupported/refused submission. No stored password is prefetched.

## Existing capability blockers and precise questions

These are explicit blockers, not simulated production success. Simulator fixtures
can exercise each approved presentation without claiming a live capability.

1. `src/booksync/server/bookorbit/LiveAdapter.h` has a stub
   `LoginTransport::authenticate`; independent validation and durable replacement
   do not exist. Which staged ServerAdapter validation/checkpoint capability
   should validate and persist an independent Sync password/derived key and OPDS
   login before adoption? Save/Replace currently return Unsupported and erase
   all command bytes. A password is never treated as an already-derived key.
   Affects the six origin forms, three entry views, two saving views and their
   live error paths. All five approved error messages are implemented inline;
   the isolated error specimens use the same presentation copy.
2. `AccountPassword` adopts an account session without supplying connectors;
   `SignInReply` does not report Created/Found and the live adapter has no
   account-login replacement implementation. What service capability supplies
   optional connectors and authoritative Created/Found outcomes, and stages an
   explicit replacement while preserving independently entered slots on failure?
   The UI never infers these outcomes from readiness, names or addresses.
   Affects supplied/kept results and origin-dependent fixtures that the current
   live account cannot produce. The live no-connector result reports Not set.
3. `Bootstrap.cpp` restores eight acquisition accounts into distinct authorities;
   native account sign-in uses the Library sync authority. Which selected legacy
   OPDS slot, if any, should populate the single new OPDS login? No slot, identity
   or origin is guessed. Existing imported accounts are neither overwritten nor
   silently removed. Affects the OPDS origin summary and legacy OPDS management.
4. The contract specifies login-save errors but no wording for a failed local
   sign-out/removal checkpoint. What inline copy should those confirmations show?
   Failed revocation preserves authority, keeps the confirmation open, logs the
   failure, and performs no automatic retry. Its additional error presentation
   remains blocked pending that copy decision.

5. Until the live edit capability exists, should Save/Replace remain present with
   the explicit inline Unsupported refusal, or should a capability flag disable
   them? The approved unsupported-capability check does not specify that copy or
   disabled appearance. This draft keeps the approved control layout and refuses
   safely; that fallback presentation remains blocked for a product decision.

The four normal-path states that can be exercised against existing production
capabilities are `sync-remove`, `signout-none-none`, `signout-user-none`, and
`origin-result-missing` (12 device views). The other 27 gallery states (81 views)
remain live-capability blocked, even when their native rendering matches. The
checkpoint-error copy question applies separately to failed destructive actions.

## Memory and layering

The foreground activity is bounded at 4096 bytes, including two bounded entry
buffers: editable fields and the write-only command copy that Library erases.
This allows correction of nonsecret fields after failure without retaining the
submitted password. A single fallible allocation is owned by ActivityManager
and cleared on exit; these buffers are too large for a C3 task stack. No paint-
time allocation or second framebuffer is introduced. The local authority owner
is a small device-lifetime static, bound through private composition callbacks.
It drains the existing network borrower before revocation and invalidates reader
capture context only after the authority changes. Downloaded files and durable
old-owner work remain in their existing scopes.

UI includes only the public Library interface. Protocols, derivation and durable
credentials stay behind ServerAdapter. The module inventory records exact
include edges and rationale. Boundary guards and rejection fixtures are unchanged.
F37c presentation helpers live in BookSyncPresentation. Its CSS sizes reuse the
registered typography families. A new S3-only native hinted 14px Liberation Sans
caption matches this gallery’s Arial subtitle measure without changing shared
roles. It adds one bounded startup registry entry and immutable flash data. C3 gets a
separate compact native hinted 13px origin-metadata role, also one bounded startup
registry entry; its compact bitmap pool avoids retaining the S3 micro-font pool.
Other small roles keep the existing native hinted faces. Neither addition changes
reader fonts or shrinks a body bitmap for small text.

## Complete verification command

With the pinned submodules initialized, PlatformIO, CMake/CTest and the native
simulator dependencies installed:

```sh
python3 tools/test/test-logins.py --jobs 4
```

This builds every host target, runs the complete unfiltered CTest suite, runs all
three named boundary/Library guards, builds all three matching simulators, and
runs their actual foreground navigation/capture scenarios. For isolated native
builds use `--native-build /absolute/path`; `--skip-native-build` reuses programs
already built from the same sources. It never opens a device or serial port.

Build real images separately, without upload targets:

```sh
pio run -j 4 -e default -e x4-pro -e x4-classic
```

`tools/ci/size_report.py` measures the actual binary against the unchanged slot.
The full image, not the toolchain's temporary dummy framework image, is required.
X3/C3 must retain at least 131072 bytes. No feature may be cut to pass this gate.

Capture output is `reports/<profile>/logins/`. The gallery tool exports the
read-only pinned Orbify contract and pairs the 93 unmodified native captures:

```sh
python3 test/simulator/logins_gallery.py --export-mockups \
  --orbify "$HOME/GitHub/Orbify" --ref origin/docs/f37c-account-approval \
  --out "$HOME/booksync-review/captures/all/f37c"
python3 test/simulator/logins_gallery.py \
  --out "$HOME/booksync-review/captures/all/f37c" \
  --audit "$HOME/booksync-review/captures/all/f37c/audit.json"
```

The gallery additionally needs Pillow and Playwright Chromium. Native PGM files
are copied into `native/{pro,classic,x3}/` without modification. Every audit row
must explicitly record match/differ, blockers and notes. Font weight remains a
parity requirement. Frames, stamps and captions outside the device are excluded.

## Maintainer hardware follow-up

No hardware was accessed. On Pro open Library → account/service choice → Your
server and exercise the two login rows, bottom keyboard, masking, Cancel and
summary focus. Repeat with buttons on Classic and X3. For each supported mixed-
origin pair, cancel sign-out first, reopen, then explicitly confirm and verify
only account-supplied connectors disappear. Check retained books/local places,
independent login behavior, queued old-owner work, and that an old result cannot
present over a resumed EPUB. Check internal free/largest heap and task-stack
watermarks; on S3 also record PSRAM. No cache reset is needed. Live save/replace
and supplied outcomes require the capabilities above before hardware acceptance.
