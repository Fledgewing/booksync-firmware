// SPDX-License-Identifier: GPL-3.0-or-later
// Included in the existing reader-friend harness; never a production UI path.
// Preview every approved specimen through native drawing. Recommended and
// optional-extra rows are renderer previews until Library has their producers.
static bool sleepScenesTick() {
  const char* output = std::getenv("BOOKSYNC_SLEEP_CAPTURES");
  if (!output) return false;
  RenderLock lock;
  const auto capture = [output](const char* name) {
    const auto path = std::filesystem::path(output) / (std::string(name) + ".pgm");
    FILE* image = std::fopen(path.c_str(), "wb");
    if (!image) std::_Exit(2);
    const int width = renderer.getScreenWidth(), height = renderer.getScreenHeight();
    std::fprintf(image, "P5\n%d %d\n255\n", width, height);
    for (int y = 0; y < height; ++y)
      for (int x = 0; x < width; ++x) std::fputc(renderer.isPixelBlack(x, y) ? 0 : 255, image);
    std::fclose(image);
  };
  SETTINGS.pluginsEnabled = 0;
  SETTINGS.sleepScreen = CrossPointSettings::COVER;
  SETTINGS.sleepScreenCoverMode = CrossPointSettings::FIT;
  SETTINGS.sleepScreenCoverFilter = CrossPointSettings::BLACK_AND_WHITE;
  SETTINGS.quickResumeSleepScreen = CrossPointSettings::QUICK_RESUME_NEVER;
  renderer.setOrientation(GfxRenderer::Portrait);
  SleepActivity screen(renderer, mappedInputManager, false, "/Books/Synthetic.epub");
#if CROSSINK_APP_CAP_BOOKSYNC_SLEEP
  for (const char* scene :
       {"current", "recommended", "missing", "fallback", "bar", "two-line", "top", "bottom", "left", "right"}) {
    renderer.clearScreen();
    if (!std::strcmp(scene, "fallback")) {
      screen.renderDefaultSleepScreen();
    } else if (!std::strcmp(scene, "missing")) {
      BookSyncPresentation::sleepMissing(renderer, tr(STR_BOOKSYNC_SLEEP_COVERS_NOT_READY),
                                         tr(STR_BOOKSYNC_SLEEP_NEXT_SYNC));
    } else {
      booksync::SleepExtras extras;
      const bool bar = !std::strcmp(scene, "bar"), two = !std::strcmp(scene, "two-line");
      if (bar || two)
        extras.style = booksync::SleepExtraStyle::Bar;
      else if (!std::strcmp(scene, "top"))
        extras.style = booksync::SleepExtraStyle::Top;
      else if (!std::strcmp(scene, "bottom"))
        extras.style = booksync::SleepExtraStyle::Bottom;
      else if (!std::strcmp(scene, "left"))
        extras.style = booksync::SleepExtraStyle::Left;
      else if (!std::strcmp(scene, "right"))
        extras.style = booksync::SleepExtraStyle::Right;
      std::snprintf(extras.text.data(), extras.text.size(), "%s",
                    bar   ? "Please return to the reading room"
                    : two ? "Please return this reader to the reading room after use…"
                          : "A little more quiet");
      extras.batteryKnown = true;
      extras.batteryPercent = 82;
      auto file = Storage.open((std::string("/art-") + scene + ".bmp").c_str(), O_RDONLY);
      Bitmap bitmap(file);
      SleepActivity fixture(renderer, mappedInputManager, std::string("/Books/Synthetic.epub"), extras);
      if (!file || bitmap.parseHeaders() != BmpReaderError::Ok || !fixture.renderBitmapSleepScreen(bitmap))
        std::_Exit(3);
      file.close();
      if (renderer.getOrientation() != GfxRenderer::Portrait) std::_Exit(4);
    }
    capture(scene);
  }
#else
  screen.renderDefaultSleepScreen();
  capture("x3");
  booksync::SleepExtras extras;
  extras.style = booksync::SleepExtraStyle::Bar;
  extras.batteryKnown = true;
  extras.batteryPercent = 82;
  if (BookSyncPresentation::sleepExtras(renderer, extras) != 0) std::_Exit(5);
#endif
  // Actual Cover entry with a missing cache must fall back without creating it.
#if CROSSINK_APP_CAP_BOOKSYNC_SLEEP
  screen.onEnter();
  capture("current-missing");
  if (!screen.hasMonochromeFrame()) std::_Exit(6);
  Epub cached("/Books/Synthetic.epub", "/.crosspoint");
  Storage.mkdir(cached.getCachePath().c_str());
  const auto cachedPath = cached.getCoverBmpPath();
  auto source = Storage.open("/entry-current.bmp", O_RDONLY);
  auto destination = Storage.open(cachedPath.c_str(), O_WRONLY | O_CREAT | O_TRUNC);
  if (!source || !destination) std::_Exit(7);
  uint8_t chunk[128];
  while (source.available()) {
    const int n = source.read(chunk, sizeof(chunk));
    if (n <= 0 || destination.write(chunk, n) != size_t(n)) std::_Exit(8);
  }
  source.close();
  destination.close();
  screen.onEnter();
  capture("current-entry");
  auto broken = Storage.open(cachedPath.c_str(), O_WRONLY | O_TRUNC);
  if (!broken || broken.write("bad", 3) != 3) std::_Exit(9);
  broken.close();
  screen.onEnter();
  capture("current-corrupt");
  Storage.remove(cachedPath.c_str());
#endif
  LOG_INF("SLEEPTEST", "BookSync sleep scenes PASS: no controls or focus, orientation restored, X3 native");
  std::fflush(nullptr);
  std::_Exit(0);
}

static bool sleepScenarioTick() {
  if (sleepScenesTick()) return true;
  const char* mode = std::getenv("BOOKSYNC_SLEEP_SCENARIO");
  if (!mode) return false;
  using namespace booksync;
  using namespace booksync::storage;
  static unsigned phase = 0, ticks = 0;
  const bool resuming = !std::strcmp(mode, "resume") || !std::strcmp(mode, "cold");
  const auto finish = [](bool ok, const char* detail) {
    if (ok)
      LOG_INF("SLEEPTEST", "BookSync sleep scenario PASS: %s", detail);
    else
      LOG_ERR("SLEEPTEST", "BookSync sleep scenario FAIL: %s", detail);
    std::fflush(nullptr);
    std::_Exit(ok ? 0 : 1);
  };
  static const uint32_t scenarioStarted = millis();
  if (++ticks > 30000 || millis() - scenarioStarted > 30000) finish(false, "reader failed to settle");
  if (!phase) {
    SETTINGS.pluginsEnabled = 0;
    // This fresh fixture owes the optional setup notice. Acknowledge it with
    // real Back input before opening its first book, so the next process boot
    // can retain the strict native Home/crash-owner assertion below.
    if (!resuming) {
      static uint32_t setupStarted = millis(), homeReady = 0;
      static bool setupBack = false;
      const bool pendingSetup = homeLibrary().recoveryNoticePending();
      if (pendingSetup && !setupBack && activityManager.isCurrentActivityNamed("Recovery")) {
        mappedInputManager.simulatorInjectRelease(MappedInputManager::Button::Back);
        setupBack = true;
      }
      if (pendingSetup || (setupBack && !activityManager.isHomeActivity())) {
        if (millis() - setupStarted > 5000) finish(false, "setup notice did not retire before reader entry");
        return true;
      }
      if (setupBack) {
        if (!homeReady) homeReady = millis();
        // Let the release that dismissed setup expire before opening a reader.
        if (millis() - homeReady < 200) return true;
        mappedInputManager.simulatorClearInputFrame();
      }
    }
    if (!std::strcmp(mode, "cold")) {
      // An unclean reader reboot intentionally lands at Home. Preserve that
      // native crash guard, then exercise an explicit saved-book reopen.
      if (!activityManager.isHomeActivity() || homeLibrary().sleepView().captured)
        finish(false, "cold boot did not preserve native Home/crash ownership");
      activityManager.goToReader("/Books/Synthetic.epub", true);
    } else if (!resuming) {
#if CROSSINK_APP_CAP_BOOKSYNC_SLEEP
      SETTINGS.sleepScreen = CrossPointSettings::COVER;
      SETTINGS.sleepScreenCoverMode = CrossPointSettings::FIT;
      SETTINGS.sleepScreenCoverFilter = CrossPointSettings::BLACK_AND_WHITE;
#else
      SETTINGS.sleepScreen = CrossPointSettings::BLANK;
#endif
      activityManager.goToReader("/Books/Synthetic.epub", true);
    }
    ++phase;
    return true;
  }
  if (!activityManager.isCurrentActivityNamed("EpubReader")) return true;
  auto& reader = *static_cast<EpubReaderActivity*>(activityManager.simulatorCurrentActivity());
  {
    RenderLock lock;
    if (!reader.section || reader.pendingRelayoutReposition) return true;
    // Complete this small synthetic chapter one native layout slice at a time.
    // Windowed rendering stops at the visible page; merely waiting for the
    // chapter to finish would deadlock the fixture's durable-anchor precondition.
    if (reader.section->isBuilding()) {
      reader.section->buildSomeMore(1);
      reader.requestUpdate();
      return true;
    }
    if (reader.section->pageCount < 2) return true;
    if (resuming) {
      auto saved = Storage.open("/sleep-expected", O_RDONLY);
      uint32_t expected[2]{};
      const bool read = saved && saved.read(expected, sizeof(expected)) == sizeof(expected);
      saved.close();
      finish(read && expected[0] == reader.currentSpineIndex && expected[1] == uint32_t(reader.section->currentPage) &&
                 !homeLibrary().sleepView().captured,
             "reboot resumes native anchor with no old sleep ownership");
    }
#if CROSSINK_APP_CAP_BOOKSYNC_SLEEP
    if (SleepCoverAssets::cachedCoverPathFor("/Books/Synthetic.epub", false).empty())
      finish(false, "current cover was not prepared before entering the reader");
#endif
    if (phase == 1) {
      reader.pageTurn(true, "sleep_fixture");
      ++phase;
      return true;
    }
    // Native persistence deliberately follows the last painted page, not a
    // queued turn. Wait for the real render/debouncer seam before sleeping.
    const uint32_t shown = (uint32_t(reader.currentSpineIndex) << 16) | uint16_t(reader.section->currentPage);
    if (reader.pageBufferStale.load() || reader.progressSaveDebouncer.lastObservedPosition() != shown) return true;
  }
  // This is the real reader hook, under its own RenderLock, before any drain.
  // Plugins are deliberately disabled: capture is independent of subscriptions.
  activityManager.prepareForSleep();
  {
    RenderLock lock;
    LifecycleJournal journal(
        {"/.booksync/reader.journal", "/.booksync/reader.journal.tmp", "/.booksync/reader.journal.bak"});
    bool ok = journal.recover() == JournalResult::Ok, found = false;
    uint64_t id = 0;
    char bytes[2048];
    JournalEntry entry;
    booksync::reader::Sample sample;
    bool closed = true;
    while (ok && journal.next("native", "local-unbound", id, id) == JournalResult::Ok) {
      ok = journal.read(id, entry, bytes, sizeof(bytes)) == JournalResult::Ok;
      if (entry.payload.substr(0, 4) == "BSO1" && booksync::reader::Capture::decode(entry.checkpoint, sample, closed))
        found |= !closed && sample.page == uint32_t(reader.section->currentPage) && sample.primaryBytes >= 20;
    }
    if (!ok || !found) finish(false, "reader observation not durable before drain");
    auto file = Storage.open("/sleep-expected", O_WRONLY | O_CREAT | O_TRUNC);
    const uint32_t expected[]{reader.currentSpineIndex, uint32_t(reader.section->currentPage)};
    const bool saved = file && file.write(expected, sizeof(expected)) == sizeof(expected) && file.sync();
    file.close();
    if (!saved) finish(false, "expected anchor could not be saved");
  }
  // The pinned HAL waits in sleep and execs on a key; it is not a no-op.
  // A real power wake must start a fresh process and retire volatile ownership.
  const bool returning = !std::strcmp(mode, "return");
  SDL_Event wake{};
  wake.type = returning ? SDL_QUIT : SDL_KEYDOWN;
  wake.key.keysym.scancode = SDL_SCANCODE_P;
  if (SDL_PushEvent(&wake) != 1) finish(false, "could not queue native wake event");
  if (!returning) setenv("BOOKSYNC_SLEEP_SCENARIO", "resume", 1);
  LOG_INF("SLEEPTEST", "BookSync sleep scenario PASS: durable capture before native sleep");
  std::fflush(nullptr);
  enterDeepSleep(false);
  finish(!homeLibrary().sleepView().captured && !reminderSceneHidden(),
         "native sleep returns without stale sleep or reminder ownership");
  return true;
}
