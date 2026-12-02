// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "SettingsControlScenario.h"
#include "booksync/interface/CardControls.h"
#include "booksync/system/CardControlScreen.h"
namespace cardControlScenario {
using namespace booksync;
using settingsControlScenario::capture;
using settingsControlScenario::require;
inline bool cardPress(unsigned i) {
  if (mappedInputManager.hasTouch()) {
    int x = 0, y = 0;
    require(cardControlCenter(i, x, y), "card target");
    settingsControlScenario::injectTap(x, y);
    return true;
  }
  require(activityManager.requestUpdateAndWait() == RequestUpdateResult::Rendered, "button focus fence");
  if (cardControlFocus() != i) {
    mappedInputManager.simulatorInjectRelease(mappedInputManager.menuButton(MappedInputManager::Button::Down));
    return false;
  }
  mappedInputManager.simulatorInjectRelease(MappedInputManager::Button::Confirm);
  return true;
}
inline bool hubPress() {
  unsigned i = 5;
  if (mappedInputManager.hasTouch()) {
    int x = 0, y = 0;
    require(settingsControlCenter(i, x, y), "hub card target");
    settingsControlScenario::injectTap(x, y);
    return true;
  }
  require(activityManager.requestUpdateAndWait() == RequestUpdateResult::Rendered, "hub focus fence");
  if (settingsControlFocus() != i) {
    mappedInputManager.simulatorInjectRelease(mappedInputManager.menuButton(MappedInputManager::Button::Down));
    return false;
  }
  mappedInputManager.simulatorInjectRelease(MappedInputManager::Button::Confirm);
  return true;
}
inline bool tick() {
  const auto* out = std::getenv("BOOKSYNC_C4_CARD");
  if (!out) return false;
  static unsigned frame = 0, stage = 0, wait = 0;
  static bool sent = false, checkedExtra = false, readOnlyCaptured = false, usbConfirmCaptured = false;
  mappedInputManager.simulatorClearInputFrame();
  auto key = [](MappedInputManager::Button b) { mappedInputManager.simulatorInjectRelease(b); };
  auto f = frame++;
  if (wait) {
    --wait;
    return true;
  }
  if (stage == 0) {
    showHome(renderer, mappedInputManager, HalDisplay::FULL_REFRESH);
    stage = 1;
    wait = 8;
    return true;
  }
  if (stage == 1) {
    showHomeSettings(renderer, mappedInputManager);
    stage = 2;
    wait = 5;
    return true;
  }
  if (stage == 2 || stage == 3) {
    key(mappedInputManager.menuButton(MappedInputManager::Button::Down));
    ++stage;
    wait = 3;
    return true;
  }
  if (stage == 4) {
    key(MappedInputManager::Button::Confirm);
    stage = 5;
    wait = 8;
    return true;
  }
  if (stage == 5 && sent) {
    simulateCardHealth(0);
    if (hubPress()) {
      stage = 23;
      wait = 8;
    }
    return true;
  }
  if (stage == 23) {
    if (cardPress(1)) {
      stage = 24;
      wait = 8;
    }
    return true;
  }
  if (stage == 24) {
    require(cardControlScene() == uint8_t(CardScene::Failed), "USB start failure");
    capture(out, "usb-failure");
    if (cardPress(0)) {
      stage = 30;
      wait = 8;
    }
    return true;
  }
  if (stage == 5) {
    simulateCardHealth(1);
    if (hubPress()) {
      stage = 6;
      wait = 8;
    }
    return true;
  }
  if (stage == 6) {
    require(cardControlScene() == uint8_t(CardScene::Missing), "missing card");
    capture(out, "sd-missing");
    key(MappedInputManager::Button::Back);
    stage = 7;
    wait = 5;
    return true;
  }
  if (stage == 7) {
    simulateCardHealth(2);
    if (hubPress()) {
      stage = 8;
      wait = 8;
    }
    return true;
  }
  if (stage == 8) {
    require(cardControlScene() == uint8_t(CardScene::ReadOnly), "readonly card");
    if (!readOnlyCaptured) {
      capture(out, "sd-readonly");
      readOnlyCaptured = true;
    }
    if (cardPress(1)) {
      stage = 9;
      wait = 5;
    }
    return true;
  }
  if (stage == 9) {
    require(cardControlScene() == uint8_t(CardScene::Help), "storage help");
    capture(out, "storage-help");
    key(MappedInputManager::Button::Back);
    stage = 10;
    wait = 5;
    return true;
  }
  if (stage == 10) {
    key(MappedInputManager::Button::Back);
    stage = 11;
    wait = 5;
    return true;
  }
  if (stage == 11) {
    simulateCardHealth(3);
    if (hubPress()) {
      stage = 12;
      wait = 8;
    }
    return true;
  }
  if (stage == 12) {
    require(cardControlScene() == uint8_t(CardScene::Full), "full card");
    capture(out, "sd-full");
    key(MappedInputManager::Button::Back);
    stage = 13;
    wait = 5;
    return true;
  }
  if (stage == 31) {
    require(cardControlScene() == uint8_t(CardScene::Checking), "pending storage check");
    capture(out, "card-checking");
    key(MappedInputManager::Button::Back);
    stage = 32;
    wait = 5;
    return true;
  }
  if (stage == 32) {
    checkedExtra = true;
    stage = 13;
    return true;
  }
  if (stage == 13) {
    if (!checkedExtra) {
      simulateCardHealth(4);
      if (hubPress()) {
        stage = 31;
        wait = 8;
      }
      return true;
    }
    simulateCardHealth(0);
    if (hubPress()) {
      stage = 14;
      wait = 8;
    }
    return true;
  }
  if (stage == 14) {
    if (!homeLibrary().cardControlView().usb) {
      require(cardControlScene() == uint8_t(CardScene::Available), "USB unsupported device");
      for (auto name :
           {"usb-confirm", "usb-prepare", "usb-wait", "usb-active", "usb-disconnect", "usb-failure", "usb-return"})
        capture(out, name);
      key(MappedInputManager::Button::Back);
      stage = 30;
      wait = 5;
      return true;
    }
    require(cardControlScene() == uint8_t(CardScene::Confirm), "USB confirmation");
    if (!usbConfirmCaptured) {
      // Snapshot initial Cancel focus before cardPress moves to Start transfer.
      capture(out, "usb-confirm");
      require(mappedInputManager.hasTouch() || cardControlFocus() == 0, "USB confirmation initially focuses Cancel");
      usbConfirmCaptured = true;
    }
    simulateCardDrainHold(true);
    if (cardPress(1)) {
      stage = 15;
      wait = 5;
    }
    return true;
  }
  if (stage == 15) {
    require(cardControlScene() == uint8_t(CardScene::Preparing), "USB waits for readers");
    capture(out, "usb-prepare");
    simulateCardDrainHold(false);
    stage = 16;
    wait = 8;
    return true;
  }
  if (stage == 16) {
    require(cardControlScene() == uint8_t(CardScene::Waiting), "USB wait host");
    capture(out, "usb-wait");
    simulateCardHost(uint8_t(CardHost::Active));
    stage = 17;
    wait = 6;
    return true;
  }
  if (stage == 17) {
    require(cardControlScene() == uint8_t(CardScene::Active), "USB active");
    capture(out, "usb-active");
    key(MappedInputManager::Button::Back);
    stage = 18;
    wait = 5;
    return true;
  }
  if (stage == 18) {
    require(cardControlScene() == uint8_t(CardScene::Disconnect), "USB Back confirmation");
    capture(out, "usb-disconnect");
    if (cardPress(0)) {
      stage = 19;
      wait = 5;
    }
    return true;
  }
  if (stage == 19) {
    require(cardControlScene() == uint8_t(CardScene::Active), "keep connected");
    key(MappedInputManager::Button::Back);
    stage = 20;
    wait = 5;
    return true;
  }
  if (stage == 20) {
    simulateCardReturnHold(true);
    if (cardPress(1)) {
      stage = 21;
      wait = 5;
    }
    return true;
  }
  if (stage == 21) {
    require(cardControlScene() == uint8_t(CardScene::Returning), "USB flush return");
    capture(out, "usb-return");
    simulateCardReturnHold(false);
    stage = 22;
    wait = 8;
    return true;
  }
  if (stage == 22) {
    require(!activityManager.isCurrentActivityNamed("BookSync card"), "USB Home after return");
    simulateCardStartFailure(true);
    simulateCardHost(uint8_t(CardHost::Waiting));
    stage = 1;
    sent = true;
    return true;
  }
  if (stage == 30) {
    require(!activityManager.isCurrentActivityNamed("BookSync card"), "Back retires card");
    LOG_INF("C4", "Card controls PASS: real Library ownership, drain, host, errors and Back");
    std::fflush(nullptr);
    std::_Exit(0);
  }
  return true;
}
}  // namespace cardControlScenario
