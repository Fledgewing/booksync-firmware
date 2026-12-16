# CrossPoint Reader — Durable Context

Keep this file focused on repo-specific gotchas that are worth reusing in future sessions.

## FreeInk SDK

Refer to https://freeink.org/llms.txt for guidance.

## Simulator

- Simulator patches belong in the adjacent `crossink-simulator` repo.
- The valid local simulator env in this repo is `simulator`, and `pio run -e simulator` currently builds cleanly.
- The simulator `PNGdec` stub in `crossink-simulator/src/PNGdec.h` needs to mirror the real API shape used by app code, including `hasAlpha()` and `getTransparentColor()`, even though decode still fails intentionally.
- Known simulator limits:
  - No image rendering: `platformio.ini` ignores `hal`, `PNGdec`, and `JPEGDEC`, so image decoders are intentionally absent.
  - JPEGDEC stub always fails; `JPEGDEC fallback: open failed (err=-1)` is expected in simulator.
  - The pinned BookSync simulator HAL waits inside `HalGPIO::startDeepSleep()` and re-execs on a button wake; SDL_QUIT returns. The low-level `esp_deep_sleep_start()` stub alone is a no-op. Test the HAL lifecycle, not that stub.
  - `HalStorage` uses POSIX file access under `./fs_` and allows multiple readers, unlike real hardware.

## Real Hardware / Storage

- SdFat on hardware allows only one open reader per file path at a time. If a fallback needs to reopen the same file, close the first handle before reopening.

## Rendering / Reader Pipeline

- `lib/Epub/Epub/Page.cpp`: images must render only in `GfxRenderer::BW`; grayscale passes are text anti-aliasing passes only.
- Kindle EPUBs may contain paired high-res and old-Kindle fallback images. `ChapterHtmlSlimParser` should skip `<img>` nodes with `data-AmznRemoved-M8` to avoid duplicate stacked images.
- After image/layout pipeline changes that affect cached EPUB output, clear the affected `.crosspoint/epub_<hash>/` cache if behavior looks stale.

## UI Consistency

- Use FreeInkUI SDK components and input routing for list-style screens where possible. Row rendering, touch targets,
  hit testing, and pagination should share the same FreeInkUI list configuration instead of custom touch scaling.

## Heap Baselines (X4 hardware, SD card font)

- A normal resume-into-partial reading session runs at ~85-90KB free / ~49KB maxAlloc by
  the first watermark crossing (Epub metadata + x-locations + resident glyph caches).
  Do not read mid-range heap numbers as session degradation without checking the scenario.
- SD-font section builds cost ~38-50KB at cold start; the 4-style advance-table prewarm
  (~30KB incl. 16KB contiguous scratch) dominates and is skipped below 80KB free.

## Misc Repo Gotchas

- Pioarduino’s ESP-IDF linker-path parser removes every `-L`, including that
  sequence inside paths such as `wt-par-LIB`. Use paths without uppercase `-L`, or
  repair only an isolated core’s `espidf.py` to use `fragment.replace("-L", "", 1)`;
  do not mutate a shared toolchain.

- POSIX TZ signs are inverted from ISO 8601 in `TimeStore::applyTimezone()`: `"UTC-1"` means UTC+1.
- `LyraTheme::drawHeader()` does not call `BaseTheme::drawHeader()`, so header changes in the base theme must be duplicated in Lyra if needed.

## BookSync transport

- Wait for the scoped tailnet server before admitting new HTTP/trust owners; the preflight and first TCP connect share one startup window. Keep public endpoints independent of unrelated tailnet state.
- Canceled refresh preparation must reach joined settlement even when its screen is hidden or cannot allocate. Cleanup must not depend on presenting UI.

- Home Settings replaces Home and releases its local Library owner. A prepared query directory must finish/close its disposable cache before publishing readiness, or returning Home immediately rebuilds it. Cold metadata preparation also supplies the native linked-book count; avoid a competing full-index pass.

- BookSync's legacy sync TLS policy verifies ISRG roots plus a host-scoped trusted anchor. The generic CrossInk downloader's insecure setting is not that policy.
- `tools/e2e/kit.py` captures `Admin`/`Device` default server addresses at import. Isolated fixtures must pass `base=` explicitly to both; changing `kit.SERVER` alone does not redirect their calls.

- Firmware link policy retains the three-argument `DownloadJobs` constructor by
  its exact symbol. Preserve that overload when extending execution modes.

## BookSync presentation fonts

- After `displayDirectGrayscaleBase()`, switching the renderer to BW cancels the direct transaction. Keep both plane uploads in grayscale modes and require a completed panel activation in timing checks; a short render log alone can describe a canceled frame.

- Concurrent physical/simulator builds in one source worktree can remove each other's generated font headers. Use separate worktrees per concurrent profile; isolate toolchain cores too if their mutable framework setup overlaps.

- The retained 1-bit font converter defaults to 2/15 coverage, which thickens light glyph edges. Compact BookSync role faces use `--bw-threshold 8` and explicit DPI to map points to mockup pixels; do not change the default or regenerate retained reader/UI faces for a BookSync type adjustment.

## BookSync reader observations

- The sync worker can recover the native producer before the first reader opens.
  Install reader observation hooks independently of the producer's cached ready
  flag; recovery readiness does not prove hook registration.


## Foreground service lifetimes

- Activity pushes retain the parent without `onExit()` or re-entry on return. Retire foreground-only work explicitly before the push and restore it through `startActivityForResult()`; see the update screen's Storage/news flow.
- Keep `LanguageCache::MAX_KEYS` and `generate_language_template.py`'s `maxKeys` limit in sync. Physical HTTP SDK frames are measured in the HAL separately from application workspace frames; see `docs/booksync/sl-C3-update-service.md`.

- BookSync upgrade must seed an absent `service.choice` after restoring a sync connector; restoring credentials alone leaves the default local-only selection. Preserve every existing choice artifact, including explicit local-only and damaged/pending records.
- SDK single-touch `wasSwipe()` accepts only <=700 ms flicks. Device-first Home tracks HAL down/held/release samples for slower gestures; preserve the queued down origin before reading the latest held point.

## BookSync emulator gate

- The pinned lwIP zero-copy RX path retains Wi-Fi driver buffers in TCP out-of-order queues (cap four). With four dynamic RX buffers, copy ownership into lwIP before releasing the driver buffer; otherwise missing retransmissions can be starved despite free heap. `TailnetWifiRx.c` preserves wlanif_input's caller cleanup on NULL.
- Pro's public peer cache exceeds C3's capacity. Copied-state conversion must keep the saved server peer before LRU and shrink existing entries in place; otherwise cached startup loses its server or NVS loses its erased-page reserve. Identity records stay untouched.
- X3's current HAL panel is 792×528: its single 1-bit framebuffer is 52,272 bytes. Use runtime dimensions when budgeting or restoring it.
- Copies of the signed snapshot share one network identity. Serialize across runner versions and respect the existing isolation controller; never SIGCONT its deliberate pauses. Retain interruption receipts and rerun from a fresh copy. Initial Pro USB wake uses guest time so host suspension cannot expire setup.
- `emu012` calls runner functions directly, so wrap signed scenarios with the shared `identity_lock`; `Session` alone bypasses the runner entry point lease. Cache/hash the runner bytes actually loaded. C3 progress is sampled from memory while its pre-existing framebuffer lease pauses repaint.
- `emu012.clone` only copies state. The external runner's similarly named `clone` provisions a new identity and reads the auth-key file; retained-identity gates must never call that function.

- Verify S3 `malloc_alwaysinternal_limit` at runtime: the Pro precompiled framework used 4096 bytes despite a 1024 custom sdkconfig setting. Use `CopyWorkspace` for cold worker metadata requiring explicit PSRAM; never move stacks, DMA or ISR storage with it.

- Split Home scan/history/path workspaces must retain explicit PSRAM ownership on physical S3 profiles. X4 Pro defaults sub-4-KiB allocations to internal RAM, so extracting a small buffer from a PSRAM owner can consume packet headroom. C3 keeps the bounded internal path; frame restoration reserves a separate foreground extent instead of requiring one combined free block.

- Portable service headers need `<Memory.h>` only in the physical PSRAM variant; native/C3 smart pointers use `<memory>`. macOS has an unrelated system `Memory.h` that can hide the missing dependency on Linux; keep the poisoned-header compile regression.

- FAT paths are case-insensitive: scratch `-a` aliases published `-A`. Use distinct run prefixes for derived indexes; the native fake card has an opt-in `caseInsensitive` mode for regression coverage.

- X3 QEMU also has a blank RGB primary console. Raw screendumps must select the `panel` qdev; the default primary display is not its e-ink screen.
