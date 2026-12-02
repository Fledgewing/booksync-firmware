// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <fstream>
#include <iterator>

#include "CardControlScenario.h"
namespace cardStartupScenario {
using namespace booksync;
using settingsControlScenario::capture;
using settingsControlScenario::require;
inline bool tick() {
  const auto* boot = std::getenv("BOOKSYNC_C4_CARD_BOOT");
  const auto* power = std::getenv("BOOKSYNC_C4_POWER_OFF");
  const auto* out = boot ? boot : power;
  if (!out) return false;
  static unsigned stage = 0, wait = 0;
  static std::string before;
  auto settingsPath = []() {
    return std::filesystem::path(std::getenv("CROSSPOINT_SIM_SD")) / ".crosspoint/crossink-settings.json";
  };
  auto readSettings = [&]() {
    std::ifstream file(settingsPath(), std::ios::binary);
    require(bool(file), "settings snapshot open");
    std::string data((std::istreambuf_iterator<char>(file)), {});
    file.close();
    return data;
  };
  mappedInputManager.simulatorClearInputFrame();
  if (wait) {
    --wait;
    return true;
  }
  if (stage == 0) {
    require(SETTINGS.saveToFile(), "seed retained settings");
    before = readSettings();
    simulateCardHealth(1);
    require(showStartupCardControls(renderer, mappedInputManager), "production startup card route");
    stage = 1;
    wait = 8;
    return true;
  }
  if (stage == 1) {
    require(cardControlScene() == uint8_t(CardScene::Missing), "startup card missing");
    capture(out, "sd-missing-startup");
    if (power) {
      if (cardControlScenario::cardPress(1)) {
        stage = 9;
        wait = 20;
      }
      return true;
    }
    mappedInputManager.simulatorInjectRelease(MappedInputManager::Button::Back);
    stage = 2;
    wait = 8;
    return true;
  }
  if (stage == 2) {
    require(activityManager.isCurrentActivityNamed("FullScreenMessage"), "Back retains startup native escape");
    require(readSettings() == before, "Back preserved settings");
    require(showStartupCardControls(renderer, mappedInputManager), "reopen startup card");
    stage = 3;
    wait = 8;
    return true;
  }
  if (stage == 3) {
    simulateCardHealth(0);
    if (cardControlScenario::cardPress(0)) {
      stage = 4;
      wait = 8;
    }
    return true;
  }
  if (stage == 4) {
    require(cardStartupRecovered(), "checked mount requests safe restart");
    require(!activityManager.isCurrentActivityNamed("BookSync card"), "recovered startup returns through boot");
    require(readSettings() == before, "mount recovery never saves defaults");
    LOG_INF("C4", "Card startup PASS: live recovery route, Back, checked retry and retained preferences");
    std::fflush(nullptr);
    std::_Exit(0);
  }
  require(false, "power-off root did not consume the intent");
  return true;
}
}  // namespace cardStartupScenario
