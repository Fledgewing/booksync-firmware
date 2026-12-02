# F36b book detail and actions

Stacked on `fix/012-library-series-parity` (`7a3e27155`). The source contract is
Orbify `origin/docs/f36b-detail-mockups`, `F36b-DETAIL.md` and
`f36b-detail.html`, approved by the maintainer through the implementation brief
on 2026-12-01. That explicit approval supersedes the documents' old approval
stamps. No feature flag is named by this contract. The existing Library Details
intent is the entry point; this adds no Home setting or top-level destination.

## Available behavior

Library Details pushes a foreground activity and leaves its parent's controller,
page, filter and focused book alive. Details reads saved title/author/primary
series and verified local-file availability through Library. Open uses the
existing native reader path and saved position; entering detail never connects.
More exposes source capabilities, with unknown status non-writable. View series
uses the existing Series screen and retains the initiating book. Back pops to
its caller. The navigation scenario returns to a non-default second-row focus
on page 2, with the saved 42% position and a further page still available. An invalid/retired projection closes back to that caller.

UI has 29 detail/action presentations, including consent, file choice, known and
unknown progress, cancellation, verification/link/auth/storage/open failures,
status/Undo and removal outcomes. The thirtieth specimen is the restored actual
Library caller. The contract explicitly says its drawing specifies return
behavior, rather than a replacement Library design; no synthetic "Return to
your list" screen is shipped.

Those presentations are not claims that missing Library operations work. The
concrete facade publishes basic offline metadata and verified local Open only.
Its mutation methods fail closed until the separate service capabilities below
are supplied. The simulator's neutral Library fake publishes proposed outcomes;
it never substitutes for the physical service implementation.

Complete repeatable verification (all host cases, all three guards, all native
scenarios and all three firmware reserve checks, with no device access):

```sh
python3 tools/ci/f36b.py --jobs 4 --pio-core /path/to/isolated-pio-core
```

Use Python 3 with Pillow and FontTools, CMake/CTest and PlatformIO installed.
Initialize the pinned SDK and microlink submodules first. Repeated
`--cmake-arg=-DNAME=path` options can reuse pinned dependency sources; they do
not filter tests. Receipts and the exact command ledger are written to
`reports/f36b-complete` (or `--out PATH`). Gallery image review remains a
separate acceptance step.

## Ownership and resource limits

The public projection is 1,352 bytes on the host ABI (bounded below 16 KiB).
The foreground controller is 2,840 bytes, allocated once using
`makeUniqueNoThrow` and released on exit. The activity also owns a fixed 640-byte scratch for the translated read-only
rating prefix and its description paragraph, keeping it off the render stack.
S3 adds one existing-format F25 cover
cache; X3 has no image decode/cache. The concrete publisher allocates its bounded
11,144-byte page/catalog-record workspace once for the detail lifetime, avoiding
a multi-KiB record on the task stack. There is no extra framebuffer or paint I/O.

Public reads return concrete values of at most 256 bytes. A revision stamp
brackets their assembly into the cached page. Lifetime, account owner/epoch,
book key, operation and monotonic publication revision all have to match.
Back invalidates pending child operations; a new visit receives a new lifetime.
Cancel/commit may retain a verified copy, but cannot regain open intent.
A transfer's Back retires delivery ownership before restoring detail. A stale
Undo answer returns to book review, and removal errors require a fresh preview.

Host Clang `-O2 -fstack-usage` measured a maximum controller frame of 288 bytes
(`pollDetail`), plus a 176-byte bounded slice-copy helper. These fixed scratch
values check coherent publications without allocating during polling. Native
measurements are not physical task high-water marks or internal-heap evidence.

The synthetic cover fixture can be regenerated without changing any capture:

```sh
python3 test/simulator/generate_detail_jacket.py --mockup /path/to/f36b-detail.html
```

This fixture generator needs Playwright/Chromium and Pillow. It emits the public
cover format's byte-aligned rows; X3 never acquires that image.

## Capability blockers and precise questions

1. Which service increment will publish saved description pages, saved rating,
   metadata age and bounded secondary memberships? The retained projection has
   basic metadata and acquisition hints; a detail URL is not a description.
   This blocks rich local/remote detail and metadata-page acceptance.
2. Which control opens metadata page 2? The normal detail drawing has Open/
   Download, More and conditional View series; its action menu has no page
   control. The metadata page has Previous page. No extra visible control is
   invented. This also blocks `detail-metadata` navigation.
3. Which concrete Library bridge will own connection consent, supported file
   choices, durable transfer/resume/cancel and verification/link outcomes?
   Existing download jobs are not wired to the facade's public download methods.
   This blocks the remote download, consent, transfer, cancellation and recovery
   rows, including ready-on-return. The UI never dispatches to a named plugin.
4. Which F20 public status/Undo port should be bound? It must order final native
   position before status, journal local admission, hold/release Undo and reject
   stale tokens. No second writer or remote acknowledgment is fabricated. This
   blocks the three status/Undo specimens and the complete full-action menu.
5. Which service will publish/revalidate local removal preview tokens and reject
   the exact open/replacing file while retaining sidecars? There is no current
   public removal operation. This blocks removal preview, blocked/error and
   removed outcomes. UI never deletes a path or promises removal Undo.
6. Which public native-open result will distinguish a missing file from a native
   reader parse/open failure? The current route supplies an open request and a
   resolved path, not a typed completion/error result. This blocks the missing
   and native-open-error recovery paths. Existing reader behavior is retained.

The caption's initial button focus wins where the HTML's first `.primary`
class disagrees: Consent focuses Cancel; space/verification/open errors focus
Back. Touch uses the same emphasized safe action as the device-frame gallery. These are explicit brief rules,
not questions requiring a new UI decision.

## Complete verification command

After initializing the pinned SDK and microlink submodules, install PlatformIO,
CMake/CTest, a C++20 compiler and the normal host Python dependencies (including
FontTools/Pillow). Run:

```sh
python3 tools/ci/f36b.py --jobs 4 --pio-core /absolute/path/to/isolated-pio-core
```

This configures/builds the complete host tree, runs unfiltered CTest, runs the
UI/server/Library guards (including all unchanged rejection fixtures), builds
three native profiles, runs their 30-state capture/navigation scenarios, then
builds `default`, `x4-pro` and `x4-classic` with actual binary/static-RAM reserve
reports. It stops after a failed X3 reserve check, without feature cuts. Logs and
the command ledger go to `reports/f36b-complete/`. Repeated `--cmake-arg=-D...`
options can point to exact pinned offline dependencies. Never run physical and
native builds concurrently in the same source tree, because they share generated
font/I18n outputs.

The native runner asserts initial focus and Back behavior, caller page/book
focus, no implicit opens and no Library reads/writes during paint. Host tests
cover error focus, explicit consent, capability gates, opaque choice/removal/
Undo ownership, stale child/lifetime/account replies and cancel/commit races.
The four retained host targets that reuse Index's real Library source list now
also inherit its native host includes/capability definitions; real cover code
remains enabled. No checker, rejection fixture or exemption is changed.

The strict paired gallery is under
`~/booksync-review/captures/all/f36b/index.html`. Its manifest/review ledger binds
verdicts to source and native images. Visual matches, differences and runtime
capability blockers are recorded separately; scenario success is not visual
parity. The source SHA and final build/test/size receipts accompany the gallery.

Maintainer hardware follow-up (not performed here): on Pro touch and Classic/X3
buttons, open Library Details offline, check the saved title/author/series and
legible small copy, open the verified local file at its saved position, and
return to the same list page/book focus. After the blocked service increments
land, exercise every consent/download/cancel/error/status/Undo/removal path and
verify late completions never steal foreground reading. No EPUB cache reset is
needed; this work changes no reader or EPUB binary cache format. No device,
serial port, release, tag or merge is part of this change.
