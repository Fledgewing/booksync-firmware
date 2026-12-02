// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "SettingsControlScenario.h"
#include "booksync/interface/FontAssets.h"
#include "booksync/system/FontAssetsScreen.h"
namespace fontAssetsScenario {
using namespace booksync;
using settingsControlScenario::capture;
using settingsControlScenario::require;
inline bool press(unsigned i) {
  if (mappedInputManager.hasTouch()) {
    int x = 0, y = 0;
    require(fontAssetControlCenter(i, x, y), "font target");
    settingsControlScenario::injectTap(x, y);
    return true;
  }
  require(activityManager.requestUpdateAndWait() == RequestUpdateResult::Rendered, "button focus fence");
  if (fontAssetFocus() != i) {
    mappedInputManager.simulatorInjectRelease(mappedInputManager.menuButton(MappedInputManager::Button::Down));
    return false;
  }
  mappedInputManager.simulatorInjectRelease(MappedInputManager::Button::Confirm);
  return true;
}
inline bool tick() {
  const auto* out = std::getenv("BOOKSYNC_C4_FONTS");
  if (!out) return false;
  static unsigned frame = 0, stage = 0, wait = 0;
  static uint64_t retiredEpoch = 0;
  static bool reopened = false, cancelledWarm = false, errorCaptured = false, listCaptured = false;
  static uint8_t beforeFamily = 0;
  mappedInputManager.simulatorClearInputFrame();
  auto key = [](MappedInputManager::Button b) { mappedInputManager.simulatorInjectRelease(b); };
  auto f = frame++;
  if (f == 0) {
    settingsControlScenario::seedFixture();
    showHome(renderer, mappedInputManager, HalDisplay::FULL_REFRESH);
  }
  if (f == 8) showHomeSettings(renderer, mappedInputManager);
  if (f == 12 || f == 16) key(mappedInputManager.menuButton(MappedInputManager::Button::Down));
  if (f == 20) key(MappedInputManager::Button::Confirm);
  if (f < 28) return true;
  if (wait) {
    --wait;
    return true;
  }
  if (stage == 0) {
    unsigned i = 6;
    if (mappedInputManager.hasTouch()) {
      int x = 0, y = 0;
      require(settingsControlCenter(i, x, y), "hub fonts target");
      settingsControlScenario::injectTap(x, y);
    } else {
      if (settingsControlFocus() != i) {
        key(mappedInputManager.menuButton(MappedInputManager::Button::Down));
        wait = 3;
        return true;
      }
      key(MappedInputManager::Button::Confirm);
    }
    stage = 1;
    wait = 8;
    return true;
  }
  if (stage == 1) {
    require(fontAssetScene() == uint8_t(FontAssetScene::List), "font list");
    if (reopened) {
      require(homeLibrary().fontAssetsView().epoch > retiredEpoch, "font epoch survives screen replacement");
      require(homeLibrary().fontAssetAction({retiredEpoch, 1, FontAssetAction::Apply, 0}) == CommandStatus::Unavailable,
              "old font request rejected after reentry");
      key(MappedInputManager::Button::Back);
      stage = 6;
      wait = 6;
      return true;
    }
    const auto& fixture = homeLibrary().fontAssetsView();
    require(fixture.count == 2 && fixture.rows[0].selected && !std::strcmp(fixture.rows[1].name.data(), "Card serif") &&
                fixture.rows[1].key == 2,
            "installed card serif fixture and selected built-in serif");
    if (!cancelledWarm) {
      beforeFamily = SETTINGS.fontFamily;
      stage = 9;
      return true;
    }
    if (!listCaptured) {
      capture(out, "font-assets");
      listCaptured = true;
    }
    failNextFontAssetLoad();
    if (press(homeLibrary().fontAssetsView().count)) {
      stage = 2;
    }
    return true;
  }
  if (stage == 9) {
    unsigned row = beforeFamily == CrossPointSettings::BITTER ? 1 : 0;
    if (press(row)) {
      stage = 10;
      wait = 2;
    }
    return true;
  }
  if (stage == 10) {
    if (press(homeLibrary().fontAssetsView().count)) stage = 7;
    return true;
  }
  if (stage == 7) {
    capture(out, "font-loading-cancel");
    require(fontAssetScene() == uint8_t(FontAssetScene::Loading), "cancel has a visible pending load");
    key(MappedInputManager::Button::Back);
    stage = 8;
    wait = 6;
    return true;
  }
  if (stage == 8) {
    require(!activityManager.isCurrentActivityNamed("BookSync fonts"), "loading cancel returns to parent");
    require(SETTINGS.fontFamily == beforeFamily, "cancel beat deferred font save");
    cancelledWarm = true;
    stage = 0;
    return true;
  }
  if (stage == 2) {
    capture(out, "font-loading");
    require(fontAssetScene() == uint8_t(FontAssetScene::Loading), "deferred font loading");
    stage = 3;
    wait = 6;
    return true;
  }
  if (stage == 3) {
    require(fontAssetScene() == uint8_t(FontAssetScene::Error), "font error");
    require(SETTINGS.sdFontFamilyName[0] == 0, "built-in fallback");
    if (!errorCaptured) {
      capture(out, "font-error");
      errorCaptured = true;
    }
    if (press(1)) {
      stage = 4;
      wait = 6;
    }
    return true;
  }
  if (stage == 4) {
    require(fontAssetScene() == uint8_t(FontAssetScene::List), "choose another font");
    retiredEpoch = homeLibrary().fontAssetsView().epoch;
    key(MappedInputManager::Button::Back);
    stage = 5;
    wait = 6;
    return true;
  }
  require(!activityManager.isCurrentActivityNamed("BookSync fonts"), "font Back");
  require(!homeLibrary().fontAssetsView().open, "font service retired");
  if (stage == 5) {
    reopened = true;
    stage = 0;
    wait = 3;
    return true;
  }
  LOG_INF("C4", "Font assets PASS: real Library catalog, deferred load, fallback, retry and Back");
  std::fflush(nullptr);
  std::_Exit(0);
}
}  // namespace fontAssetsScenario
