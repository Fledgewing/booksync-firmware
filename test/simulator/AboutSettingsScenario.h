// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <HalScreenCalibration.h>
#include <Memory.h>

#include <cstdlib>

#include "CrossPointState.h"
#include "SettingsControlScenario.h"
#include "SettingsList.h"
#include "activities/settings/SettingsActivity.h"
#include "booksync/system/AboutScreen.h"
#include "booksync/ui/settings/About.h"
namespace aboutSettingsScenario {
using namespace booksync;
inline bool layoutTick() {
  const auto* directory = std::getenv("BOOKSYNC_ABOUT_LAYOUT");
  if (!directory) return false;
  using settingsControlScenario::require;
  static unsigned frame = 0, phase = 0, page = 0, wait = 0;
  mappedInputManager.simulatorClearInputFrame();
  if (frame++ == 0) {
    showHome(renderer, mappedInputManager, HalDisplay::FULL_REFRESH);
    wait = 8;
    return true;
  }
  if (wait) {
    --wait;
    return true;
  }
  const auto key = [](MappedInputManager::Button b) { mappedInputManager.simulatorInjectRelease(b); };
  const auto click = [&](uint8_t index) {
    require(activityManager.requestUpdateAndWait() == RequestUpdateResult::Rendered, "landscape fence");
    if (mappedInputManager.hasTouch()) {
      int x = 0, y = 0;
      require(aboutControlCenter(index, x, y), "landscape target");
      settingsControlScenario::injectTap(x, y);
    } else {
      if (aboutFocus() != index) {
        key(mappedInputManager.menuButton(MappedInputManager::Button::Down));
        return false;
      }
      key(MappedInputManager::Button::Confirm);
    }
    return true;
  };
  switch (phase) {
    case 0: {
      RenderLock lock;
      renderer.setOrientation(GfxRenderer::LandscapeClockwise);
    }
      APP_STATE.openEpubPath.clear();
      showAbout(renderer, mappedInputManager);
      ++phase;
      break;
    case 1: {
      require(activityManager.requestUpdateAndWait() == RequestUpdateResult::Rendered, "landscape page fence");
      require(aboutPageCount() <= 8, "short viewport fits compact diagnostic rows");
      require(aboutPage() == page, "landscape page navigation");
      char name[48];
      std::snprintf(name, sizeof(name), "about-landscape-page-%u", page + 1);
      settingsControlScenario::capture(directory, name);
      const auto f = BookSyncPresentation::settingsFrame(renderer, mappedInputManager.hasTouch(), gpio.deviceIsX3());
      for (uint8_t i = 0; i < 4; ++i) {
        int x = 0, y = 0;
        require(aboutControlCenter(i, x, y) && y < f.footer().y, "landscape controls above footer");
      }
      if (++page == aboutPageCount())
        phase = 3;
      else
        phase = 2;
      break;
    }
    case 2:
      if (!click(1)) return true;
      phase = 1;
      break;
    case 3:
      if (!click(2)) return true;
      ++phase;
      break;
    case 4:
      settingsControlScenario::capture(directory, "about-landscape-scope");
      if (!click(1)) return true;
      ++phase;
      break;
    case 5:
      settingsControlScenario::capture(directory, "about-landscape-confirm");
      if (!click(0)) return true;
      ++phase;
      break;
    case 6:
      require(aboutScene() == uint8_t(AboutScene::Details), "landscape privacy cancellation");
      require(!Storage.exists("/crossink-support.json"), "landscape Cancel does not export");
      LOG_INF("BSABOUT", "About layout PASS: all diagnostics, landscape controls and privacy");
      std::fflush(nullptr);
      std::_Exit(0);
  }
  wait = 5;
  return true;
}
inline bool tick() {
  if (layoutTick()) return true;
  const auto* directory = std::getenv("BOOKSYNC_ABOUT_SETTINGS");
  if (!directory) return false;
  using settingsControlScenario::require;
  static unsigned frame = 0, phase = 0, wait = 0, page = 0;
  static bool releaseNativeBack = false;
  mappedInputManager.simulatorClearInputFrame();
  if (releaseNativeBack) {
    mappedInputManager.simulatorInjectRelease(MappedInputManager::Button::Back);
    releaseNativeBack = false;
  }
  const auto key = [&](MappedInputManager::Button b) {
    if (b == MappedInputManager::Button::Back && activityManager.isCurrentActivityNamed("Settings")) {
      mappedInputManager.simulatorInjectPress(b);
      releaseNativeBack = true;
    } else
      mappedInputManager.simulatorInjectRelease(b);
  };
  const auto click = [&](uint8_t index, bool about) {
    require(activityManager.requestUpdateAndWait() == RequestUpdateResult::Rendered, "control geometry fence");
    if (mappedInputManager.hasTouch()) {
      int x = 0, y = 0;
      require(about ? aboutControlCenter(index, x, y) : settingsControlCenter(index, x, y), "owned target exists");
      settingsControlScenario::injectTap(x, y);
    } else {
      const auto current = about ? aboutFocus() : settingsControlFocus();
      if (current != index) {
        key(mappedInputManager.menuButton(MappedInputManager::Button::Down));
        return false;
      }
      key(MappedInputManager::Button::Confirm);
    }
    return true;
  };
  if (frame++ == 0) {
    APP_STATE.openEpubPath.clear();
    SETTINGS.menuNavigation = CrossPointSettings::MENU_NAV_DIRECTIONAL;
    showHome(renderer, mappedInputManager, HalDisplay::FULL_REFRESH);
    wait = 8;
    return true;
  }
  if (wait) {
    --wait;
    return true;
  }
  const auto capture = [&](const char* name) { settingsControlScenario::capture(directory, name); };
  static unsigned observedPhase = 999;
  const bool entered = observedPhase != phase;
  observedPhase = phase;
  switch (phase) {
    case 0:
      showDeviceSettings(renderer, mappedInputManager);
      ++phase;
      break;
    case 1:
      require(activityManager.isCurrentActivityNamed("BookSync device settings"), "hub entry");
      capture("hub");
      if (!click(10, false)) return true;
      ++phase;
      break;
    case 2:
      require(activityManager.isCurrentActivityNamed("BookSync About"), "hub About route");
      capture("about-page-1");
      require(aboutPage() == 0, "initial About page");
      page = 1;
      phase = aboutPageCount() == 1 ? 5 : 3;
      break;
    case 3:
      if (!click(1, true)) return true;
      ++phase;
      break;
    case 4: {
      require(aboutPage() == page, "Next pages to every field");
      char name[32];
      std::snprintf(name, sizeof(name), "about-page-%u", page + 1);
      capture(name);
      if (++page < aboutPageCount())
        phase = 3;
      else
        ++phase;
      break;
    }
    case 5:
      if (!click(2, true)) return true;
      ++phase;
      break;
    case 6:
      require(aboutScene() == uint8_t(AboutScene::Scope), "scope before export");
      if (entered) {
        capture("about-scope-device");
        require(!Storage.exists("/crossink-support.json"), "opening scope does not export");
        require(aboutFocus() == 0, "scope defaults to Cancel");
      }
      if (!click(1, true)) return true;
      ++phase;
      break;
    case 7:
      require(aboutScene() == uint8_t(AboutScene::Confirm), "privacy confirmation");
      if (entered) {
        capture("about-confirm-device");
        require(aboutFocus() == 0, "privacy confirmation defaults to Cancel");
      }
      require(!Storage.exists("/crossink-support.json"), "confirmation has not exported");
      if (!click(0, true)) return true;
      ++phase;
      break;
    case 8:
      require(aboutScene() == uint8_t(AboutScene::Details), "Cancel returns to About");
      require(!Storage.exists("/crossink-support.json"), "Cancel writes no export");
      if (!click(2, true)) return true;
      ++phase;
      break;
    case 9:
      if (!click(1, true)) return true;
      ++phase;
      break;
    case 10:
      if (!click(1, true)) return true;
      ++phase;
      break;
    case 11:
      require(aboutScene() == uint8_t(AboutScene::ExportResult), "export completed through retained writer");
      require(Storage.exists("/crossink-support.json"), "retained export file");
      capture("about-export-saved");
      if (!click(0, true)) return true;
      ++phase;
      break;
    case 12:
      key(MappedInputManager::Button::Back);
      ++phase;
      break;
    case 13:
      require(activityManager.isCurrentActivityNamed("BookSync device settings"), "About returns to hub");
      if (!click(9, false)) return true;
      ++phase;
      break;
    case 14:
      require(settingsControlScene() == uint8_t(ControlScene::Calibration), "direct calibration row");
      // These are real uncalibrated simulator defaults, not zero-valued specimen data.
      require((HalScreenCalibration::defaults().edges == std::array<uint8_t, 4>{{9, 3, 3, 3}}),
              "uncalibrated simulator defaults are 9/3/3/3");
      require(renderer.getViewableInsets() == HalScreenCalibration::defaults(), "fresh SD uses default calibration");
      require(homeLibrary().settingsControlView().saved.edges == renderer.getViewableInsets().edges,
              "direct calibration displays the real device values");
      capture("calibration-direct");
      key(MappedInputManager::Button::Back);
      ++phase;
      break;
    case 15:
      require(settingsControlScene() == uint8_t(ControlScene::Hub), "direct calibration Back returns hub");
      // On every profile exercise the retained native catalog's About entry.
      // X3 does not expose its escape, but its simulator can test the shared route.
      activityManager.replaceActivity(makeUniqueNoThrow<SettingsActivity>(renderer, mappedInputManager));
      ++phase;
      break;
    case 16:
      require(activityManager.isCurrentActivityNamed("Settings"), "retained catalog");
      key(MappedInputManager::Button::Confirm);
      ++phase;
      break;
    case 17:
      key(MappedInputManager::Button::Confirm);
      ++phase;
      break;
    case 18:
      key(MappedInputManager::Button::Confirm);
      ++phase;
      page = 0;
      break;
    case 19:
      if (page++ < buildSystemSettingsParentList(getSettingsList()).size()) {
        key(mappedInputManager.menuButton(MappedInputManager::Button::Down));
        break;
      }
      key(MappedInputManager::Button::Confirm);
      ++phase;
      break;
    case 20:
      require(activityManager.isCurrentActivityNamed("BookSync About"), "native About row routes owned screen");
      capture("about-from-native");
      key(MappedInputManager::Button::Back);
      ++phase;
      break;
    case 21:
      require(activityManager.isCurrentActivityNamed("Settings"), "About returns to native caller");
      key(MappedInputManager::Button::Back);
      page = 0;
      ++phase;
      break;
    case 22:
      if (page++ < 3) {
        key(mappedInputManager.menuButton(MappedInputManager::Button::Left));
        break;
      }
      page = 0;
      ++phase;
      break;
    case 23: {
      const auto rows = buildGroupedDisplaySettingsList(getSettingsList());
      unsigned calibration = 0;
      while (calibration < rows.size() && rows[calibration].action != SettingAction::ScreenCalibration) ++calibration;
      require(calibration < rows.size(), "native calibration row retained");
      if (page++ <= calibration) {
        key(mappedInputManager.menuButton(MappedInputManager::Button::Down));
        break;
      }
      key(MappedInputManager::Button::Confirm);
      ++phase;
      break;
    }
    case 24:
      require(activityManager.isCurrentActivityNamed("BookSync device settings"),
              "native calibration opens owned screen");
      require(settingsControlScene() == uint8_t(ControlScene::Calibration), "native calibration destination");
      key(MappedInputManager::Button::Back);
      ++phase;
      break;
    case 25:
      require(activityManager.isCurrentActivityNamed("Settings"), "native calibration Back restores caller");
      APP_STATE.openEpubPath = "/Books/Synthetic.epub";
      showAbout(renderer, mappedInputManager);
      ++phase;
      break;
    case 26:
      if (!click(2, true)) return true;
      ++phase;
      break;
    case 27:
      if (entered) capture("about-scope-book");
      if (!click(2, true)) return true;
      ++phase;
      break;
    case 28:
      require(aboutScene() == uint8_t(AboutScene::Confirm), "book scope still requires privacy confirmation");
      if (entered) {
        capture("about-confirm-book");
        require(aboutFocus() == 0, "book confirmation defaults Cancel");
      }
      if (!click(0, true)) return true;
      ++phase;
      break;
    case 29:
      require(aboutScene() == uint8_t(AboutScene::Details), "book export Cancel preserves About");
      LOG_INF("BSABOUT", "About settings PASS: paging, native routing, calibration, privacy Cancel/confirm and export");
      std::fflush(nullptr);
      std::_Exit(0);
  }
  wait = 5;
  return true;
}
}  // namespace aboutSettingsScenario
