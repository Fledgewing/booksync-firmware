# BookSync 0.12 retired native trim

Base: `30303c1cbe03bb4ede38e9ceba923142ebbcd366` (`origin/fix/booksync-serif-heading`).

Verified before changing code:

- Plugin catalog and navigation are retired (`platformio.ini` `[booksync-retired]`, `ActivityManager::goToPlugins`), but native web registration still roots plugin delivery, runner, crypto/fetch/book-key and multipart plugin writes. Filter the implementation and guard its registrations, state and cleanup. Retain `PluginEvents`, SD outbox capture and interrupted plugin-install recovery.
- The OPDS browser is already filtered from physical images; navigation returns Home and native Settings' OPDS action is empty. Guard OPDS web handlers and the reader's store release, then filter the store and unused OPDS editors from physical images. The named `CROSSINK_APP_CAP_NATIVE_SETTINGS_ESCAPE` macro is absent at this base; the direct `ActivityManager::goToSettings()` escape remains unchanged. Preserve the default download-folder setting and its validation because `/settings` remains supported.
- Dashboard and Minimal are not wholly unused: `SleepActivity` constructs them and `SleepCoverAssets` needs their calibrated cover bounds. Preserve both sleep implementations and geometry. Retire theme selection and Minimal's unused UI virtual overrides, allowing linker garbage collection to drop those UI methods. Filter RoundedRaff like the previously filtered Lyra variants. All upstream files remain on disk.

`include/RetiredNativeCapabilities.h` owns the three overlay flags, retired URL reservation, and enum fallback. Saved RoundedRaff, Minimal, Dashboard, Lyra 3 Covers and Carousel values normalize to Lyra in physical firmware, including the in-memory setting used by layout consumers. Normal settings persistence saves the fallback; boot adds no settings write or allocation. Existing Classic/Lyra and cover-grid capability behavior remains available.

As with the existing Lyra 3 Covers/Carousel source filter, the legacy simulator theme matrix remains available. Plugin/OPDS routes are retired in simulators too. WebDAV rejects all retired path names before its SD catch-all, including raw PUT, so matching SD files cannot revive retired routes. Retired names also bypass the captive-portal redirect; foreign Host headers still receive 404 for these paths, while ordinary captive navigation retains its redirect.

## Measurements

Clean physical builds use one isolated PlatformIO core and identical compiler packages. Base, C and D run `tools/ci/measure.py <profile> --collect-baseline`; E runs the ordinary `tools/ci/measure.py <profile>` gate. Both validate partitions, reserve, stack evidence, native-writer exclusion and maps; the ordinary gate also reports against the repository's committed size baseline. The measured order is C server host, D OPDS, E theme UI, then C browser integration. C's net result includes the final optional-initializer guard cost; each step has fresh image evidence. Reported deltas are physical `firmware.bin` bytes, including image alignment, not estimates from symbol totals. Static RAM and raw symbol/section evidence are separate from runtime heap.

The PR records the measured free bytes and cumulative C/D/E deltas per profile. Raw evidence is retained locally under `reports/trim/{base,C,D,E}/<profile>/`, with build logs, source commits, physical image/ELF/map/partition artifacts and measurement hashes. Each implementation step is a separate commit for reproduction. C's browser integration only wraps the existing Files/Settings plugin calls in function-availability guards, retaining the settings routes and safe behavior when `/plugin-host.js` returns 404. The Node host test checks absent and present hooks for both pages.

## Verification

The complete command is:

```sh
python3 scripts/check_retired_native.py --baseline reports/trim/base --jobs 6
```

`reports/trim/base/<simulator-profile>/` must first contain fresh base `test/simulator/boot.py` reports for all three profiles. The command runs all three guards (including rejection self-tests), the complete host gate/CTest suite, clean physical builds and ordinary reserve measurements, serial simulator builds and independent complete boot suites in parallel, with fresh capture-output directories, and SHA-256 comparisons for every PGM/PBM/PPM/PNG/BMP under each profile's report directory. Missing, added or changed images fail identity.

The added host test compiles actual guarded production theme selection, route registration, not-found and WebDAV predicates with host-only ports. It checks all retired URLs over GET/HEAD/POST/PUT/DELETE/OPTIONS and WebDAV verbs, even when the fake SD port has a matching file, and proves Settings/ordinary WebDAV still work. Saved removed themes run selection twice to verify normalized identity, Lyra class and Lyra metrics. The existing F05 simulator suite boots with installed SD plugins and enabled subscriptions, verifies zero delivery requests and preserved local outbox events.

The PR records the complete host/guard results and per-profile image identity counts. The full gate retains command logs, `checks.json` and `capture-identity.json` under `reports/trim/final/`. No changed image is silently accepted.

## Baseline test oracle corrections

The unchanged Classic baseline exposed a stale Continue pixel assertion: its existing card focus starts at y=65, inside the old all-white y=64..66 probe. The test now checks the actual y=62..64 white gap and positively checks the retained outline at y=65. The same base captures satisfy all other Continue checks. Only its pixel probe changes; firmware drawing and captured pixels remain unchanged. The original failure is retained in baseline evidence, and all previously unrun Classic scenarios are collected separately.

The original X4 collection-caption oracle also used the retired scaled SMALL_FONT_ID, while the base UI already uses the native 13px WidgetCount face. The old `books-caption.reference` stays byte-for-byte intact. A new test-only `books-caption-native.reference` supplies the correct independent unclipped glyph sample for X4 assertions; no GUI frame changes. All original base-oracle failures remain in the evidence, and previously unrun scenarios are executed without retrying failed programs. Boundary rejection fixtures remain unchanged.

Classic's final Recommended fixture selects a focused frame, whose title ink begins at x=62; the touch fixture begins at x=63. Its test now uses exact profile-specific ink origins, preserving the existing cover/caption checks. All checks pass on the same base bytes. This is the third stale positive oracle corrected during full-suite verification; product drawing is unchanged.

## Maintainer-only hardware verification

On X3/C3 X4, X4 Pro and X4 Classic, boot an SD card with existing plugins and each retired saved theme. Expect BookSync Home/reader and Lyra fallback without resets; open/exit/sleep reading and confirm plugin outbox capture remains local. Start File Transfer, request every retired URL (including an SD file with the same name) and expect 404; verify `/settings`, `/api/settings`, normal file downloads and WebDAV still work. Exercise Minimal, Minimal Stats (X3) and Dashboard sleep screens with book covers: calibrated artwork and cover framing must match the base. No EPUB/cache format changes or cache resets are needed. No device flashing or serial access was performed for this PR.
