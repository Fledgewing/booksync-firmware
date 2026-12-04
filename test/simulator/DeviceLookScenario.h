// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <filesystem>

#include "../host/catalog_surface/SceneFixture.h"
#include "HomeParityScenario.h"
#include "PanelCapture.h"
#include "booksync/services/Layout.h"
#include "booksync/system/Bootstrap.h"
#include "booksync/system/CatalogScreen.h"
#include "booksync/system/SettingsControlScreen.h"
// Small offline visual preview only. No mockup comparison or capture audit.
namespace deviceLookScenario {
inline FILE* geometry = nullptr;
inline unsigned footerInk = 0;
inline void ink(Rect, const char* text, bool) {
  ++footerInk;
  if (geometry) std::fprintf(geometry, "%s\n", text);
}
class Fixture final : public booksync::Library {
  booksync::HomePage page{};
  unsigned specimen = 0;

 public:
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
    if (!geometry) std::_Exit(2);
    BookSyncPresentation::setGeometrySink(ink);
    activityManager.requestUpdateAndWait();
    RenderLock lock;
    BookSyncPresentation::setGeometrySink(nullptr);
    std::fclose(geometry);
    geometry = nullptr;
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
    booksync::showHomeScene(renderer, mappedInputManager, fixture);
  }
  if (frame == 40) capture("home");
  if (frame == 45) {
#if BOOKSYNC_WIDGET_C3
    catalog.configureScene(0);
    booksync::showCatalogScene(renderer, mappedInputManager, catalog);
#else
    fixture.configure(1);
    booksync::showHomeScene(renderer, mappedInputManager, fixture);
#endif
  }
  if (frame == 85) capture("library");
  if (frame == 90) booksync::showHomeSettings(renderer, mappedInputManager);
  if (frame == 130) capture("settings");
  if (frame == 135) booksync::showDeviceSettings(renderer, mappedInputManager);
  if (frame == 175) {
    capture("device-settings");
    std::fflush(nullptr);
    std::_Exit(0);
  }
  return true;
}
}  // namespace deviceLookScenario
