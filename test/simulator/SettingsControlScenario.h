// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstdio>
#include <cstdlib>
#include <filesystem>

#include "activities/Activity.h"
#include "booksync/system/Bootstrap.h"
#include "booksync/system/SettingsControlRuntime.h"
#include "booksync/system/SettingsControlScreen.h"
#include "booksync/ui/settings/DeviceControls.h"
#include "components/BookSyncPresentation.h"
extern GfxRenderer renderer;
extern MappedInputManager mappedInputManager;
namespace settingsControlScenario {
using namespace booksync;
using Scene = ControlScene;
inline void require(bool ok, const char* message) {
  if (ok) return;
  LOG_ERR("C4", "Settings scenario failed: %s", message);
  std::fflush(nullptr);
  std::_Exit(71);
}
inline void capture(const char* directory, const char* name) {
  require(activityManager.requestUpdateAndWait() == RequestUpdateResult::Rendered, "render fence");
  RenderLock lock;
  std::filesystem::create_directories(directory);
  auto path = std::filesystem::path(directory) / (std::string(name) + ".pgm");
  auto* file = std::fopen(path.c_str(), "wb");
  require(file, "capture file");
  std::fprintf(file, "P5\n%d %d\n255\n", renderer.getScreenWidth(), renderer.getScreenHeight());
  for (int y = 0; y < renderer.getScreenHeight(); ++y)
    for (int x = 0; x < renderer.getScreenWidth(); ++x) std::fputc(renderer.isPixelBlack(x, y) ? 0 : 255, file);
  std::fclose(file);
}
// Isolated synthetic settings. Production defaults and persisted user files are untouched.
inline void seedFixture() {
  if (std::getenv("BOOKSYNC_C4_SETTINGS")) {
    SETTINGS.refreshFrequency = CrossPointSettings::REFRESH_10;
    SETTINGS.ruledLines = 1;
    SETTINGS.longPressBackAction = CrossPointSettings::LONG_MENU_BACK_HOME;
    SETTINGS.frontlightScheduleEnabled = 1;
    SETTINGS.frontlightScheduleStart = 19 * 60;
    SETTINGS.frontlightScheduleEnd = 22 * 60;
    ScreenInsets insets;
    insets.edges.fill(0);
    insets.cornerInsets.fill(0);
    renderer.setViewableInsets(insets);
  }
  if (std::getenv("BOOKSYNC_C4_FONTS")) {
    SETTINGS.fontFamily = CrossPointSettings::BITTER;
    SETTINGS.sdFontFamilyName[0] = 0;
  }
}
inline void injectTap(int x, int y) {
#if CROSSINK_APP_CAP_TOUCH
  mappedInputManager.simulatorInjectTouchDown(x, y);
  mappedInputManager.simulatorInjectTouchRelease(x, y);
#else
  require(false, "touch injection on button-only profile");
#endif
}
// Every state follows a real command. Only the durable-write failure is injected;
// screens, controller, Library, service and retained stores are production code.
struct Step {
  int index;
  Scene expected;
  const char* name;
  bool fail = false;
};
static constexpr Step steps[] = {
    {0, Scene::Display, "display"},
    {0, Scene::Calibration, "calibration"},
    {0, Scene::CalibrationEdit, nullptr},
    {2, Scene::CalibrationEdit, nullptr},
    {2, Scene::CalibrationEdit, nullptr},
    {-2, Scene::CalibrationEdit, "calibration-edit"},
    {3, Scene::Calibration, nullptr},
    {4, Scene::CalibrationCorners, nullptr},
    {3, Scene::CalibrationCorners, nullptr},
    {3, Scene::CalibrationCorners, nullptr},
    {1, Scene::CalibrationCorners, nullptr},
    {3, Scene::CalibrationCorners, nullptr},
    {-2, Scene::CalibrationCorners, "calibration-corners"},
    {4, Scene::Calibration, nullptr},
    {5, Scene::CalibrationReset, "calibration-reset"},
    {0, Scene::Calibration, nullptr},
    {6, Scene::CalibrationFailed, "calibration-fail", true},
    {0, Scene::Display, "calibration-retry-saved"},
    {-1, Scene::Hub, nullptr},
    {1, Scene::Lines, "rules"},
    {3, Scene::Lines, nullptr},
    {4, Scene::Hub, "rules-saved"},
    {2, Scene::Shortcuts, "shortcuts"},
    {0, Scene::ShortcutChoice, "shortcut-choice"},
    {2, Scene::ShortcutChoice, nullptr},
    {3, Scene::Shortcuts, "shortcut-saved"},
    {-1, Scene::Hub, nullptr},
};
static constexpr Step lightSteps[] = {{3, Scene::LightSchedule, "light-schedule"},
                                      {0, Scene::LightSchedule, nullptr},
                                      {0, Scene::LightClock, "light-clock"},
                                      {-1, Scene::Hub, nullptr},
                                      {3, Scene::LightSchedule, nullptr},
                                      {1, Scene::LightTime, "light-time"},
                                      {0, Scene::LightTime, nullptr},
                                      {1, Scene::LightTime, nullptr},
                                      {2, Scene::LightSchedule, nullptr},
                                      {2, Scene::LightTime, "light-end-time"},
                                      {3, Scene::LightSchedule, nullptr},
                                      {5, Scene::Hub, "schedule-cancelled"}};
inline bool tick() {
  const auto* directory = std::getenv("BOOKSYNC_C4_SETTINGS");
  if (!directory) return false;
  static unsigned frame = 0, step = 0, wait = 0;
  static bool sent = false, light = false;
  mappedInputManager.simulatorClearInputFrame();
  auto key = [](MappedInputManager::Button b) { mappedInputManager.simulatorInjectRelease(b); };
  const auto f = frame++;
  if (f == 0) {
    seedFixture();
    showHome(renderer, mappedInputManager, HalDisplay::FULL_REFRESH);
  }
  if (f == 8) showHomeSettings(renderer, mappedInputManager);
  if (f == 12 || f == 16) key(mappedInputManager.menuButton(MappedInputManager::Button::Down));
  if (f == 20) key(MappedInputManager::Button::Confirm);
  if (f < 28) return true;
  if (f == 28) {
    require(activityManager.isCurrentActivityNamed("BookSync device settings"), "Home menu settings route");
    capture(directory, "hub");
    const auto hub = BookSyncPresentation::settingsFrame(renderer, mappedInputManager.hasTouch(), gpio.deviceIsX3());
    // Every hub entry is a settings row (Updates and the native escape included).
    constexpr unsigned hubControls = 11 + CROSSINK_APP_CAP_VERIFIED_UPDATES + CROSSINK_APP_CAP_NATIVE_SETTINGS_ESCAPE;
    const int rowPitch = hub.row(0, BookSyncPresentation::kSettingsRowPixels).height;
    int previousY = -1;
    unsigned visibleRows = 0;
    bool paged = false;
    for (unsigned i = 0; i < hubControls; ++i) {
      int x = 0, y = 0;
      if (!settingsControlCenter(i, x, y)) {
        paged = true;  // Later rows live on the next hub page.
        continue;
      }
      require(!paged, "the first hub page shows rows in order without gaps");
      require(x >= hub.content().x && x < hub.content().x + hub.content().width && y < hub.footer().y,
              "every hub target stays inside content and above footer");
      require(y > previousY, "hub rows remain vertically ordered");
      if (visibleRows) require(y - previousY == rowPitch, "hub rows share the finger-sized settings row pitch");
      ++visibleRows;
      previousY = y;
    }
    require(visibleRows >= 4, "the first hub page holds every row the scenario opens");
    require(rowPitch >= hub.unit(BookSyncPresentation::kSettingsRowPixels), "hub rows are finger-sized");
    int extraX = 0, extraY = 0;
    require(!settingsControlCenter(hubControls, extraX, extraY), "hub exposes exactly every registered control");
    light = homeLibrary().settingsControlView().saved.lightSupported;
  }
  if (wait) {
    --wait;
    return true;
  }
  const unsigned regularCount = sizeof(steps) / sizeof(steps[0]);
  static constexpr Step noLightSteps[] = {{3, Scene::LightSchedule, "light-schedule"},
                                          {-2, Scene::LightSchedule, "light-clock"},
                                          {-2, Scene::LightSchedule, "light-time"},
                                          {-1, Scene::Hub, nullptr}};
  const unsigned total = regularCount + (light ? sizeof(lightSteps) / sizeof(lightSteps[0])
                                               : sizeof(noLightSteps) / sizeof(noLightSteps[0]));
  if (step >= total) {
    if (!sent) {
      key(MappedInputManager::Button::Back);
      sent = true;
      wait = 8;
      return true;
    }
    require(!activityManager.isCurrentActivityNamed("BookSync device settings"), "Back retires settings");
    require(homeLibrary().settingsControlView().epoch == 0, "retired Library view");
    LOG_INF("C4", "Settings controls PASS: live Library service, stores, failure/retry, cancel, Back");
    std::fflush(nullptr);
    std::_Exit(0);
  }
  const auto& s = step < regularCount ? steps[step]
                  : light             ? lightSteps[step - regularCount]
                                      : noLightSteps[step - regularCount];
  if (sent) {
    require(settingsControlScene() == uint8_t(s.expected), s.name ? s.name : "transition");
    if (s.name) {
      const int initial = s.expected == Scene::CalibrationEdit ? 3 : s.expected == Scene::CalibrationCorners ? 4 : -1;
      if (!mappedInputManager.hasTouch() && initial >= 0) {
        require(activityManager.requestUpdateAndWait() == RequestUpdateResult::Rendered, "editor focus fence");
        if (settingsControlFocus() != initial) {
          key(mappedInputManager.menuButton(MappedInputManager::Button::Down));
          wait = 3;
          return true;
        }
      }
      capture(directory, s.name);
      if (s.expected == Scene::Display) {
        int x = 0, y = 0;
        const bool supported = homeLibrary().settingsControlView().saved.sunlightSupported;
        const uint8_t back = supported ? 3 : 2;
        require(settingsControlCenter(back, x, y), "display Back follows supported rows");
        require(!settingsControlCenter(back + 1, x, y), "unsupported display row has no draw or hit target");
      }
    }
    sent = false;
    ++step;
    wait = 3;
    return true;
  }
  if (s.index == -2) {
    sent = true;
    wait = 3;
    return true;
  }
  if (s.index < 0)
    key(MappedInputManager::Button::Back);
  else if (mappedInputManager.hasTouch()) {
    int x = 0, y = 0;
    require(settingsControlCenter(s.index, x, y), "live touch target");
    if (s.fail) failNextSettingsControlSave();
    settingsControlScenario::injectTap(x, y);
  } else {
    if (settingsControlFocus() != s.index) {
      key(mappedInputManager.menuButton(MappedInputManager::Button::Down));
      wait = 3;
      return true;
    }
    if (s.fail) failNextSettingsControlSave();
    key(MappedInputManager::Button::Confirm);
  }
  sent = true;
  wait = 8;
  return true;
}
}  // namespace settingsControlScenario
