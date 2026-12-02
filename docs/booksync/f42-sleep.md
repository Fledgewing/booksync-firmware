# F42 cached sleep scenes

The maintainer approved the F42 gallery as a whole on 2026-12-01 (implementation
request). Its source branch still contains the older “NEEDS APPROVAL” labels;
those labels do not override that approval. Gallery and contract source:
`Fledgewing/Orbify`, `origin/docs/f42-sleep-approval`,
`docs/design/booksync-firmware/F42-sleep{,-mockups.html}`. The capture gallery
records the exact Orbify source commit and each native program hash.

X4 Pro and Classic use their existing Display → Sleep screen → Cover route.
The existing current/last-book selection, Fit/Crop, filter, power/wake routing
and reader persistence remain native. The X4 Cover renderer reads an existing
BMP and falls back to the native default if it is missing or corrupt; it no
longer builds a cover at sleep. The existing book-open flow prepares the selected
cover using the already-loaded EPUB/XTC/TXT object, before reader sections own
memory; failure logs and preserves the native fallback. It does not start a connection or writer. X3
and the legacy C3 X4 firmware retain the native sleep implementation.

The kit extension implements the missing-recommendation notice, optional 7%/10%
bottom band, top/bottom plates, opposite-corner captured battery, and rotated
left/right text plates. Text is limited to 60 valid Unicode scalar values;
horizontal text is bounded to two lines and vertical text to one, with ellipsis.
The payload is frozen with the sleep activity. Optional extras default off.
Sleep has no controls, focus index, Back target, unlock hint, live clock or live
battery. No late Library publication updates the adopted pass; wake/reboot and
returning simulator sleep retire the volatile pass.

The drain timer starts after local reader capture. At expiry, existing worker,
file and display leases remain intact and sleep is deferred with the existing
log. No task is killed, no leased framebuffer is drawn and no SD rail is cut.

## Blocked production rows and decisions

The base Library has only 128×192 shelf-cover references. It has no cached
sleep-recommendation producer, source/rotation selection, or persisted optional
sleep-extra preferences. No new picker is approved. The fixture runner exercises
these presentations without inventing a server capability or enabling a hidden
setting. It does not prove production reachability.

1. **Recommended / Covers not ready (Pro and Classic, four rows):** which
   ServerAdapter-owned cached recommendation source/rotation contract should
   supply the Library sleep projection? Should the existing Cover setting use
   current by default, with recommended enabled only by a future approved
   preference path? No server identifiers or source selectors are added to UI.
2. **Bar / two-line / top / bottom / left / right (Pro and Classic, twelve
   rows):** which approved existing preference/import path supplies text, style,
   text edge and battery-enabled values? This branch has none. Adding a picker
   would contradict the F42 contract. The renderer and native pipeline are
   implemented and previewed, but these production rows remain blocked.
3. **Native fallback / X3 specimen (three rows):** the actual retained native
   screen contains the CrossInk logo and Sleeping label, while the mockup draws
   a moon and explanatory native-retained text. The contract says retain native.
   Audit-round-4 coordinator ruling accepts these three rows: the moon and
   native-retained wording are annotations, not replacement screen content.
   Keep the native screen unchanged.

## Memory and verification

There is no new worker, framebuffer, image decoder, persistent store or heap
allocation. X4's existing heap-owned SleepActivity holds a 244-byte value payload;
that field and the new painter compile out on X3/C3. Text preparation uses bounded 244-byte
values, including the 241-byte UTF-8 buffer needed for 60 four-byte scalars; the
public by-value seam may require an additional 244-byte argument copy. Scaled text uses an explicit monochrome-mask opt-in for
native grayscale replay; existing renderer callers retain their behavior.
Hardware heap/largest-block and task high-water marks cannot be inferred from a
native simulator. Compiler stack reports remain in the physical build outputs.

A complete command (Python 3 with Pillow/fontTools, CMake/CTest, PlatformIO,
native SDL/OpenSSL/wolfSSL development libraries and initialized pinned
submodules required):

```sh
python3 tools/ci/typography.py --jobs 6 &&
for profile in x4-pro-simulator x4-classic-simulator simulator-X3; do
  python3 test/simulator/sleep.py "$profile" &&
  python3 test/simulator/sleep_scenes.py "$profile" || exit 1
done
```

`typography.py` runs all three guards, their rejection controls, the complete
unfiltered host CTest suite, native builds/kit scenarios and all three firmware
builds with the unchanged reserve gates. It accepts `--pio-core` for an isolated
firmware toolchain cache and `--cmake-arg` to reuse pinned host dependency sources.
The scene runner exports actual framebuffer PGM/PNG captures and receipts. The
sleep runner covers power wake, cold reboot, returning sleep, preserved native
reader position, plugins disabled and zero network requests. Host tests cover
first-deadline retention, wraparound, live-worker/display ownership, failed
transport stop, late-pass retirement, UTF-8 bounds and battery/edge placement.

Maintainer hardware follow-up (not performed here): on X4 Pro and Classic choose
Display → Sleep screen → Cover, open/reopen a book, read and turn a page, power-sleep, wake and reboot.
Confirm the same native reading position, Fit/Crop/filter settings and usable
cached cover. Repeat offline and with plugins disabled; remove or corrupt the
cached cover and expect the native default, without a connection. Repeat on X3
and confirm its native screen and wake behavior. A delayed fake transport must
produce the drain-deadline log while retaining the reader, worker and SD/display
ownership; normal release must permit a later sleep attempt. No EPUB cache reset
is required, except deliberately removing a cover for the error-path check.

## Audit round 4

All 27 PR-head baseline scene captures are byte-identical to combined head
`76853d308aba11d1d4868d2f75c5fe64f5a3e2ae`; no other PR interacts with these rows.
The 16 Pro/Classic art-caption findings reproduce in the synthetic fixture's
Pillow conversion to a 1-bit BMP. The scene runner now thresholds the two small
embedded captions onto solid backing after dithering the artwork. This is fixture
preparation, not a change to production cover decoding. `SleepArtCaptions` covers
all three artwork assets and checks that art outside those regions is unchanged.
The separate native cache-entry fixture keeps its original bytes.

The two reported full-width missing-cover separators do not reproduce: both
PR-head and combined PGMs have ink at x16–463, y350. Against the specimen's
x18–462, this is within the acceptance rule's 4 px allowance. The scene runner
now asserts the endpoints as well as the existing text-band measurements.
