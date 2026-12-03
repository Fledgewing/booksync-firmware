// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <Arduino.h>
#include <Logging.h>

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <thread>

#include "../host/catalog_surface/SceneFixture.h"
#include "activities/Activity.h"
#include "booksync/system/CatalogScreen.h"
#include "booksync/system/NetworkPhase.h"
#include "booksync/system/Worker.h"
extern GfxRenderer renderer;
extern MappedInputManager mappedInputManager;
namespace networkInputScenario {
inline std::atomic<bool> started{false}, exited{false};
inline void wait(void*) {
  started.store(true);
  while (booksync::networkAdmission().permitted()) std::this_thread::sleep_for(std::chrono::milliseconds(1));
  exited.store(true);
}
inline bool tick() {
  const char* mode = std::getenv("BOOKSYNC_NETWORK_INPUT");
  if (!mode) return false;
  const bool next = std::strcmp(mode, "next") == 0;
  static catalogFixture::SceneLibrary library;
  static unsigned frame = 0, began = 0;
  static uint8_t initialFocus = 0;
  static bool parked = false, dispatchedWhileLive = false;
  mappedInputManager.simulatorClearInputFrame();
  ++frame;
  if (frame > 15 &&
      (mappedInputManager.hasInjectedRelease(MappedInputManager::Button::Back) ||
       mappedInputManager.hasInjectedRelease(mappedInputManager.menuButton(MappedInputManager::Button::Down)))) {
    LOG_ERR("BST", "Network input FAIL: replay leaked into a later dispatch");
    std::fflush(nullptr);
    std::_Exit(8);
  }
  if (frame == 1) booksync::showCatalogScene(renderer, mappedInputManager, library);
  if (frame == 10) {
    if (!activityManager.isCurrentActivityNamed("Library")) std::_Exit(5);
    initialFocus = booksync::catalogSceneController()->catalogFocus();
    auto& admission = booksync::networkAdmission();
    admission.setReading(false);
    if (admission.begin(TAILNET_JOB_CATALOG) != booksync::AdmissionResult::Admitted ||
        !booksync::startNetworkWorker(wait, nullptr))
      std::_Exit(2);
    parked = !booksync::networkDisplayReady();
    began = millis();
  }
  if (frame == 15) {
    if (!started.load() || exited.load()) std::_Exit(3);
    if (next &&
        (!booksync::catalogSceneController() || booksync::catalogSceneController()->catalogFocus() != initialFocus))
      std::_Exit(7);
    mappedInputManager.simulatorInjectRelease(next ? mappedInputManager.menuButton(MappedInputManager::Button::Down)
                                                   : MappedInputManager::Button::Back);
  }
  auto* catalog = booksync::catalogSceneController();
  const bool dispatched =
      next ? catalog && catalog->catalogFocus() != initialFocus : !activityManager.isCurrentActivityNamed("Library");
  if (frame > 15 && next && dispatched && !parked && !exited.load()) {
    // S3 keeps its framebuffer: navigation must work during the wait without
    // canceling useful background work. End only this test's synthetic wait.
    dispatchedWhileLive = true;
    booksync::networkAdmission().finish();
  }
  if (frame > 15 && dispatched && exited.load() && booksync::networkDisplayReady() &&
      !booksync::networkAdmission().busy()) {
    if (next && !parked && !dispatchedWhileLive) std::_Exit(6);
    LOG_INF("BST", "Network input PASS: parked=%u key=%s navigation live; worker safely drained", parked, mode);
    std::fflush(nullptr);
    std::_Exit(0);
  }
  if (began && uint32_t(millis() - began) > 5000) {
    LOG_ERR("BST", "Network input FAIL: Back ignored while worker waits (parked=%u exited=%u)", parked, exited.load());
    std::fflush(nullptr);
    std::_Exit(4);
  }
  return true;
}
}  // namespace networkInputScenario
