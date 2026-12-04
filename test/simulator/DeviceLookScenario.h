// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "HomeParityScenario.h"
#include "booksync/system/SettingsControlScreen.h"
// Small offline visual preview only. No mockup comparison or capture audit.
namespace deviceLookScenario {
inline bool tick() {
#if !BOOKSYNC_WIDGET_C3
  const char* directory = std::getenv("BOOKSYNC_DEVICE_LOOK");
  if (!directory) return false;
  static homeParityScenario::Fixture fixture;
  static unsigned frame = 0;
  ++frame;
  auto capture = [&](const char* name) {
    activityManager.requestUpdateAndWait();
    RenderLock lock;
    std::filesystem::create_directories(directory);
    const auto path = std::filesystem::path(directory) / (std::string(name) + ".pgm");
    FILE* file = std::fopen(path.c_str(), "wb");
    if (!file) std::_Exit(1);
    panelCapture::write(file, renderer);
    std::fclose(file);
  };
  if (frame == 1) {
    fixture.configure(0);
    booksync::showHomeScene(renderer, mappedInputManager, fixture);
  }
  if (frame == 40) capture("home");
  if (frame == 45) {
    fixture.configure(1);
    booksync::showHomeScene(renderer, mappedInputManager, fixture);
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
#else
  return false;
#endif
}
}  // namespace deviceLookScenario
