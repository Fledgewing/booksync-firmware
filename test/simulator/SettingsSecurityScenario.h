// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <AppCapabilities.h>
#include <I18n.h>

#include <cstring>

#include "SettingsControlScenario.h"
#include "booksync/system/SettingsSecurityRuntime.h"
#include "booksync/system/SettingsSecurityScreen.h"
#include "components/BookSyncPresentation.h"
namespace settingsSecurityScenario {
using namespace booksync;
using settingsControlScenario::capture;
using settingsControlScenario::require;
using Scene = SecurityScene;
struct Step {
  int control;
  Scene expected;
  const char* capture;
  bool fail = false;
};
// Synthetic code, entered through live input; never captured as plaintext.
static constexpr Step setup[] = {{0, Scene::Choose, "pin-new"},
                                 {2, Scene::Choose, nullptr},
                                 {3, Scene::Choose, nullptr},
                                 {4, Scene::Choose, nullptr},
                                 {5, Scene::Choose, nullptr},
                                 {0, Scene::Repeat, "pin-repeat"},
                                 {2, Scene::Repeat, nullptr},
                                 {3, Scene::Repeat, nullptr},
                                 {4, Scene::Repeat, nullptr},
                                 {5, Scene::Repeat, nullptr},
                                 {0, Scene::Settings, "pin-settings-on"},
                                 {14, Scene::Remove, "pin-remove"},
                                 {0, Scene::Settings, nullptr},
                                 {0, Scene::Choose, nullptr},
                                 {2, Scene::Choose, nullptr},
                                 {2, Scene::Choose, nullptr},
                                 {2, Scene::Choose, nullptr},
                                 {2, Scene::Choose, nullptr},
                                 {0, Scene::Repeat, nullptr},
                                 {3, Scene::Repeat, nullptr},
                                 {3, Scene::Repeat, nullptr},
                                 {3, Scene::Repeat, nullptr},
                                 {3, Scene::Repeat, nullptr},
                                 {0, Scene::Mismatch, "pin-mismatch"},
                                 {0, Scene::Choose, nullptr},
                                 {4, Scene::Choose, nullptr},
                                 {4, Scene::Choose, nullptr},
                                 {4, Scene::Choose, nullptr},
                                 {4, Scene::Choose, nullptr},
                                 {0, Scene::Repeat, nullptr},
                                 {4, Scene::Repeat, nullptr},
                                 {4, Scene::Repeat, nullptr},
                                 {4, Scene::Repeat, nullptr},
                                 {4, Scene::Repeat, nullptr},
                                 {0, Scene::SaveFailed, "pin-save-failed", true},
                                 {1, Scene::Settings, nullptr}};
static constexpr Step unlock[] = {
    {12, Scene::Unlock, nullptr}, {12, Scene::Unlock, nullptr},   {12, Scene::Unlock, nullptr},
    {12, Scene::Unlock, nullptr}, {0, Scene::Wrong, "pin-wrong"}, {15, Scene::Forgot, "pin-forgot"},
    {0, Scene::Unlock, nullptr},  {2, Scene::Unlock, nullptr},    {3, Scene::Unlock, nullptr},
    {4, Scene::Unlock, nullptr},  {5, Scene::Unlock, nullptr}};
inline bool pressControl(unsigned index) {
  auto key = [](MappedInputManager::Button b) { mappedInputManager.simulatorInjectRelease(b); };
  if (index == 15) {
    static bool holding = false;
    static unsigned long started = 0;
#if CROSSINK_APP_CAP_TOUCH
    const auto back = BookSyncPresentation::frame(renderer, true, false).back();
#endif
    if (!holding) {
#if CROSSINK_APP_CAP_TOUCH
      mappedInputManager.simulatorInjectTouchDown(back.x + back.width / 2, back.y + back.height / 2);
#else
      mappedInputManager.simulatorInjectPress(MappedInputManager::Button::Back);
#endif
      started = millis();
      holding = true;
      return false;
    }
    if (millis() - started < 850) return false;
#if CROSSINK_APP_CAP_TOUCH
    mappedInputManager.simulatorInjectTouchRelease(back.x + back.width / 2, back.y + back.height / 2);
#else
    mappedInputManager.simulatorInjectRelease(MappedInputManager::Button::Back);
#endif
    holding = false;
    return true;
  }
  if (mappedInputManager.hasTouch()) {
    int x = 0, y = 0;
    require(settingsSecurityControlCenter(index, x, y), "security target");
    settingsControlScenario::injectTap(x, y);
    return true;
  }
  require(activityManager.requestUpdateAndWait() == RequestUpdateResult::Rendered, "button focus fence");
  const auto scene = SecurityScene(settingsSecurityScene());
  if (index >= 2 && index <= 12 &&
      (scene == SecurityScene::Choose || scene == SecurityScene::Repeat || scene == SecurityScene::Unlock)) {
    if (index == 11) {
      key(MappedInputManager::Button::Back);
      return true;
    }
    const unsigned digit = index == 12 ? 0 : index - 1;
    if (settingsSecurityDigit() != digit) {
      key(mappedInputManager.menuButton(MappedInputManager::Button::Down));
      return false;
    }
    key(MappedInputManager::Button::Confirm);
    return true;
  }
  if (settingsSecurityFocus() != index) {
    key(mappedInputManager.menuButton(MappedInputManager::Button::Down));
    return false;
  }
  key(MappedInputManager::Button::Confirm);
  return true;
}
inline bool tick() {
  const auto* out = std::getenv("BOOKSYNC_C4_SECURITY");
  if (!out) return false;
  static unsigned frame = 0, stage = 0, step = 0, wait = 0;
  static bool sent = false;
  mappedInputManager.simulatorClearInputFrame();
  auto key = [](MappedInputManager::Button b) { mappedInputManager.simulatorInjectRelease(b); };
  const auto f = frame++;
  if (f == 0) showHome(renderer, mappedInputManager, HalDisplay::FULL_REFRESH);
  if (wait) {
    --wait;
    return true;
  }
  auto hubSecurity = []() {
    unsigned index = 4;
    if (mappedInputManager.hasTouch()) {
      int x = 0, y = 0;
      require(settingsControlCenter(index, x, y), "hub code target");
      settingsControlScenario::injectTap(x, y);
      return true;
    }
    if (settingsControlFocus() != index) {
      mappedInputManager.simulatorInjectRelease(mappedInputManager.menuButton(MappedInputManager::Button::Down));
      return false;
    }
    mappedInputManager.simulatorInjectRelease(MappedInputManager::Button::Confirm);
    return true;
  };
  if (stage == 0) {
    if (f < 8) return true;
    showHomeSettings(renderer, mappedInputManager);
    stage = 1;
    step = 0;
    wait = 6;
    return true;
  }
  if (stage == 1 || stage == 5) {
    if (step < 2) {
      key(mappedInputManager.menuButton(MappedInputManager::Button::Down));
      ++step;
      wait = 4;
      return true;
    }
    key(MappedInputManager::Button::Confirm);
    stage = stage == 1 ? 2 : 6;
    step = 0;
    wait = 10;
    return true;
  }
  if (stage == 2) {
    require(activityManager.isCurrentActivityNamed("BookSync device settings"), "unlocked settings entry");
    if (!hubSecurity()) {
      wait = 4;
      return true;
    }
    stage = 3;
    wait = 8;
    return true;
  }
  if (stage == 3 || stage == 6) {
    const auto* steps = stage == 3 ? setup : unlock;
    const unsigned count = stage == 3 ? sizeof(setup) / sizeof(setup[0]) : sizeof(unlock) / sizeof(unlock[0]);
    if (step == 0 && !sent) {
      capture(out, stage == 3 ? "pin-settings" : "pin-unlock");
    }
    if (step >= count) {
      stage = stage == 3 ? 4 : 7;
      step = 0;
      sent = false;
      return true;
    }
    const auto& action = steps[step];
    if (sent) {
      require(settingsSecurityScene() == uint8_t(action.expected),
              action.capture ? action.capture : "security transition");
      if (action.capture) capture(out, action.capture);
      if (action.expected == Scene::Forgot) {
        int x = 0, y = 0;
        require(settingsSecurityControlCenter(0, x, y), "recovery retains Back");
        require(!settingsSecurityControlCenter(1, x, y), "physical recovery text has no action target");
        const auto frame = BookSyncPresentation::frame(renderer, mappedInputManager.hasTouch(), gpio.deviceIsX3());
#if CROSSINK_APP_CAP_SETTINGS_CODE_USB_RECOVERY
        const auto* body = tr(STR_C4_PIN_RECOVERY_USB_BODY);
        require(std::strstr(body, "On this reader you can also use USB drive mode."), "Pro USB recovery note");
#else
        const auto* body = tr(STR_C4_PIN_RECOVERY_STEPS_BODY);
        require(!std::strstr(body, "USB"), "button profiles omit USB recovery note");
#endif
        require(!std::strstr(body, "See recovery options"), "recovery body contains steps, not the old intro");
        const auto layout = BookSyncPresentation::flow(renderer, frame, tr(STR_C4_PIN_FORGOT_TITLE), body);
        const auto back = frame.actions(layout.rowsY, 1).buttons[0];
        require(settingsSecurityControlCenter(0, x, y) && x == back.x + back.width / 2 && y == back.y + back.height / 2,
                "Back follows recovery body in the measured action position");
        require(
            layout.bodyY + BookSyncPresentation::paragraphHeight(renderer, frame, frame.content().width, body) < back.y,
            "recovery text stays above Back");
      }
      ++step;
      sent = false;
      wait = 3;
      return true;
    }
    if (action.fail) failNextSettingsCodeSave();
    sent = pressControl(action.control);
    wait = sent ? 8 : 4;
    return true;
  }
  if (stage == 4) {
    // Close code screen -> hub -> Home menu -> Home. The Home loop relocks.
    if (step < 3) {
      key(MappedInputManager::Button::Back);
      ++step;
      wait = 8;
      return true;
    }
    require(settingsSecurityLocked(), "Home relocks settings");
    showHomeSettings(renderer, mappedInputManager);
    stage = 5;
    step = 0;
    wait = 8;
    return true;
  }
  if (stage == 7) {
    if (!sent) {
      sent = pressControl(0);
      wait = 8;
      return true;
    }
    require(activityManager.isCurrentActivityNamed("BookSync device settings"),
            "old code survived failed change and unlocks gate");
    if (!hubSecurity()) {
      wait = 4;
      return true;
    }
    stage = 8;
    step = 0;
    wait = 8;
    return true;
  }
  if (stage == 8) {
    const unsigned controls[] = {14, 1, 1};
    if (step < 3) {
      if (pressControl(controls[step])) ++step;
      wait = 8;
      return true;
    }
    require(!settingsSecurityLocked(), "successful removal persisted");
    LOG_INF("C4", "Settings security PASS: live keypad, retained record, mismatch/failure, gate, removal, Back");
    std::fflush(nullptr);
    std::_Exit(0);
  }
  return true;
}
}  // namespace settingsSecurityScenario
