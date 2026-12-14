// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <filesystem>

#include "../host/catalog_surface/SceneFixture.h"
#include "HomeParityScenario.h"
#include "PanelCapture.h"
#include "booksync/services/Layout.h"
#include "booksync/services/LocalLibrary.h"
#include "booksync/services/Recovery.h"
#include "booksync/system/Bootstrap.h"
#include "booksync/system/CatalogScreen.h"
#include "booksync/system/SettingsControlScreen.h"
#include "booksync/ui/WidgetHost.h"
// Small offline visual preview only. No mockup comparison or capture audit.
namespace deviceLookScenario {
inline FILE* geometry = nullptr;
inline FILE* boxes = nullptr;
inline unsigned footerInk = 0;
inline void ink(Rect r, const char* text, bool) {
  ++footerInk;
  if (geometry) std::fprintf(geometry, "%s\n", text);
  // Layout-rule checks (header, rows, footer) read label boxes from here.
  if (boxes) std::fprintf(boxes, "%d %d %d %d\t%s\n", r.x, r.y, r.width, r.height, text);
}
class Fixture final : public booksync::Library {
  booksync::HomePage page{};
  unsigned specimen = 0;
  booksync::LibraryWindow window{};
  bookListScenario::Fixture books;
  continueScenario::Fixture reading;
  uint64_t sequence = 0;

 public:
  unsigned batches = 0;
  mutable unsigned reads = 0;
  booksync::Subscription subscribe() const override { return {window.publication, 1, true}; }
  void readWindow(booksync::LibraryWindow& out) const override {
    ++reads;
    out = window;
  }
  bool requestBatch(booksync::WindowBatchRequest batch) override {
    ++batches;
    window = {};
    window.publication = ++sequence;
    window.windowCount = batch.count;
    for (uint8_t i = 0; i < batch.count; ++i) {
      booksync::WindowBatchRequest single{};
      single.count = 1;
      single.windows[0] = batch.windows[i];
      const booksync::LibraryWindow* source;
      if (batch.windows[i].source == booksync::WindowSource::Continue) {
        reading.requestBatch(single);
        source = &reading.data;
        window.resume = source->resume;
      } else {
        // C3 asks for paged rows (Browse may request only one), not a
        // complete preview projection. Use the same book data via its row port.
        books.requestWindow(single.windows[0]);
        source = &books.data;
      }
      auto& span = window.windows[i];
      span = source->windows[0];
      span.first = window.count;
      for (unsigned n = 0; n < span.count; ++n) {
        if (window.count >= booksync::LibraryRows) std::_Exit(4);
        window.rows[window.count] = source->rows[source->windows[0].first + n];
        window.fileAvailability[window.count++] = source->fileAvailability[source->windows[0].first + n];
      }
    }
    return true;
  }

  booksync::Capabilities capabilities() const override { return {}; }
  booksync::Snapshot snapshot() const override { return {}; }
  booksync::CommandStatus submit(booksync::Intent) override { return booksync::CommandStatus::Unavailable; }
  booksync::HomePage homePage() const override { return page; }
  bool requestHomePage(uint8_t index) override {
    booksync::Layout layout;
    // Real C3 layout has a text-only page and the same native-size shell.
    return layout.project(layout.defaults(BOOKSYNC_WIDGET_C3 ? "x3" : "x4"), BOOKSYNC_WIDGET_C3 ? "x3" : "x4",
                          BOOKSYNC_WIDGET_C3 ? 0 : (index + specimen) % 3, page);
  }
  void configure(unsigned scene) {
    specimen = scene;
    requestHomePage(0);
  }
};
inline bool tick() {
  const char* directory = std::getenv("BOOKSYNC_DEVICE_LOOK");
  if (!directory) return false;
#if BOOKSYNC_WIDGET_C3
  static Fixture fixture;
  static catalogFixture::SceneLibrary catalog;
#else
  static homeParityScenario::Fixture fixture;
#endif
  static unsigned frame = 0;
  ++frame;
  auto capture = [&](const char* name) {
    std::filesystem::create_directories(directory);
    const auto labels = std::filesystem::path(directory) / (std::string(name) + ".txt");
    geometry = std::fopen(labels.c_str(), "w");
    boxes = std::fopen((std::filesystem::path(directory) / (std::string(name) + ".boxes")).c_str(), "w");
    if (!geometry || !boxes) std::_Exit(2);
    BookSyncPresentation::setGeometrySink(ink);
    activityManager.requestUpdateAndWait();
    RenderLock lock;
    BookSyncPresentation::setGeometrySink(nullptr);
    std::fclose(geometry);
    std::fclose(boxes);
    geometry = nullptr;
    boxes = nullptr;
    std::filesystem::create_directories(directory);
    const auto path = std::filesystem::path(directory) / (std::string(name) + ".pgm");
    FILE* file = std::fopen(path.c_str(), "wb");
    if (!file) std::_Exit(1);
    panelCapture::write(file, renderer);
    std::fclose(file);
  };
  if (frame == 1) {
    // Exercise the owner's footer capability regression using production drawing,
    // including a deliberately button-style frame on the touch profile.
    {
      RenderLock lock;
      auto f = BookSyncPresentation::frame(renderer, false, gpio.deviceIsX3());
      footerInk = 0;
      BookSyncPresentation::setGeometrySink(ink);
      BookSyncPresentation::footer(renderer, f, "", tr(STR_BACK));
      BookSyncPresentation::setGeometrySink(nullptr);
      if (bool(footerInk) == bool(CROSSINK_APP_CAP_TOUCH)) std::_Exit(3);
    }
    fixture.configure(0);
    booksync::showHomeScene(renderer, mappedInputManager, fixture, false, booksync::HomeSceneLayout::Device);
  }
  if (frame == 40) {
#if BOOKSYNC_WIDGET_C3
    // Exercise the shipping C3 loader, including its publication/row budget.
    // This is not a direct paint-only fixture: it must issue and load a batch.
    static booksync::WidgetHost host(fixture);
    host.enter(0);
    host.pollWidgets();
    if (!host.page().textOnly || host.page().count != 3 || !fixture.batches || !fixture.reads) std::_Exit(5);
    for (unsigned i = 0; i < host.page().count; ++i) {
      const auto view = host.view(i);
      if (view.viewState != booksync::WidgetState::Known || !view.rows || !view.count || !view.rows[0].title[0])
        std::_Exit(6);
    }
    LOG_INF("BSD", "C3 widget data PASS: Continue, Shelf, Browse loaded through WidgetHost");
#endif
    if (!std::getenv("BOOKSYNC_DEVICE_LOOK_REPORT")) capture("home");
#if !BOOKSYNC_WIDGET_C3
    // A sync parks Home's widget owner (NetworkPhase park()); the Pro keeps
    // painting Home meanwhile, which must say so rather than show no cards.
    if (!std::getenv("BOOKSYNC_DEVICE_LOOK_REPORT")) {
      {
        RenderLock lock;
        activityManager.parkNetworkCaches();
      }
      capture("home-syncing");
      RenderLock lock;
      activityManager.restoreNetworkCaches();
    }
#endif
  }
  if (frame == 45) {
#if BOOKSYNC_WIDGET_C3
    catalog.configureScene(0);
    booksync::showCatalogScene(renderer, mappedInputManager, catalog);
#else
    fixture.configure(1);
    booksync::showHomeScene(renderer, mappedInputManager, fixture, false, booksync::HomeSceneLayout::Device);
#endif
  }
  if (frame == 85 && !std::getenv("BOOKSYNC_DEVICE_LOOK_REPORT")) capture("library");
  if (frame == 90) {
    // Bind the real recovery service with an in-memory ledger, so the menu
    // exercises the same published report count as normal firmware.
    static booksync::Recovery recovery({nullptr, [](void*, booksync::RecoveryLedger& ledger) {
                                          ledger = {};
                                          ledger.welcomed = true;
                                          if (std::getenv("BOOKSYNC_DEVICE_LOOK_REPORT")) ledger.reports[0].id = 1;
                                          return true;
                                        }});
    if (!recovery.boot(false, 1, 0, true, false)) std::_Exit(7);
    booksync::bindRecovery(&recovery);
    booksync::showHomeSettings(renderer, mappedInputManager);
  }
  if (frame == 130) {
    capture(std::getenv("BOOKSYNC_DEVICE_LOOK_REPORT") ? "settings-restart-report" : "settings");
    if (std::getenv("BOOKSYNC_DEVICE_LOOK_REPORT")) {
      std::fflush(nullptr);
      std::_Exit(0);
    }
  }
  if (frame == 135) booksync::showDeviceSettings(renderer, mappedInputManager);
  if (frame == 175) {
    capture("device-settings");
    std::fflush(nullptr);
    std::_Exit(0);
  }
  return true;
}
}  // namespace deviceLookScenario
