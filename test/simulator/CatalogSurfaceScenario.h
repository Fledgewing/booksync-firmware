// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <Logging.h>
#include <SDL.h>

#include <cstdio>
#include <cstdlib>
#include <filesystem>

#include "../host/catalog_surface/SceneFixture.h"
#include "activities/Activity.h"
#include "booksync/system/CatalogScreen.h"
#include "components/BookSyncPresentation.h"
#include "components/UITheme.h"
extern GfxRenderer renderer;
extern MappedInputManager mappedInputManager;
namespace catalogSurfaceScenario {
inline bool connectingFixture() {
  const char* value = std::getenv("BOOKSYNC_SYNC_FAILURE");
  return value && std::strcmp(value, "connecting") == 0;
}
inline BookSyncPresentation::Frame catalogFrame() {
  auto frame = BookSyncPresentation::frame(renderer, mappedInputManager.hasTouch(), false);
  frame.surface = true;
  frame.footerPixels = 48;
  frame.navigationFooter = true;
  return frame;
}
inline bool tick() {
  const auto* output = std::getenv("BOOKSYNC_CATALOG_CAPTURES");
  if (!output) return false;
  mappedInputManager.simulatorClearInputFrame();
  static catalogFixture::SceneLibrary library;
  static unsigned frame = 0, scene = 0;
  static booksync::CatalogSurface::Dialog capturedDialog;
  static booksync::CatalogSurface::Panel capturedPanel;
  static uint32_t capturedOffset;
  ++frame;
  if (connectingFixture() && frame > 25) {
    if (frame == 26) mappedInputManager.simulatorInjectRelease(MappedInputManager::Button::Back);
    if (frame == 30) {
      if (booksync::catalogSceneController()) std::_Exit(14);
      LOG_INF("BSC", "BookSync tunnel status PASS: Back remains live");
      std::fflush(nullptr);
      std::_Exit(0);
    }
    return true;
  }
  if (frame == 1) {
    if (std::getenv("BOOKSYNC_COPY_MEMORY")) scene = 23;
    library.configureScene(scene);
    if (scene == 23 && std::getenv("BOOKSYNC_COPY_MEMORY")) library.status.error = booksync::DownloadError::Memory;
    if (const char* failure = std::getenv("BOOKSYNC_SYNC_FAILURE"))
      library.summary.syncIssue = std::strcmp(failure, "connecting") == 0 ? booksync::SyncIssue::ConnectingTunnel
                                  : std::strcmp(failure, "busy") == 0     ? booksync::SyncIssue::ServerBusy
                                                                          : booksync::SyncIssue::Unreachable;
    if (std::getenv("BOOKSYNC_SYNC_FAILURE"))
      library.summary.checkedAgeMinutes = std::getenv("BOOKSYNC_UNKNOWN_CATALOG_AGE") ? UINT32_MAX : 360;
    booksync::showCatalogScene(renderer, mappedInputManager, library);
  }
  if (frame == 5) {
    RenderLock lock;
    auto* controller = booksync::catalogSceneController();
    if (!controller) std::_Exit(1);
    catalogFixture::arrange(*controller, library);
  }
  // Fixture arrangement bypasses input; publish its geometry before tapping.
  if ((scene == 6 || scene == 10) && frame == 7 &&
      activityManager.requestUpdateAndWait() != RequestUpdateResult::Rendered)
    std::_Exit(7);
  // Exercise the actual profile input route for the group header, then Back.
  if (scene == 6 && frame == 8) {
    bool touch = false;
#if CROSSINK_APP_CAP_TOUCH
    touch = mappedInputManager.hasTouch();
    if (touch) {
      // Tap wherever the group header is drawn, from its published hit box.
      auto* controller = booksync::catalogSceneController();
      int x = 0, y = 0;
      if (!booksync::catalogScenarioControlTarget(controller->catalogVisibleRows() + 3, x, y)) {
        LOG_ERR("BSC", "Group header hit box missing");
        std::fflush(nullptr);
        std::_Exit(5);
      }
      mappedInputManager.simulatorInjectTouchDown(x, y);
      mappedInputManager.simulatorInjectTouchRelease(x, y);
    }
#endif
    if (!touch) {
      RenderLock lock;
      auto* controller = booksync::catalogSceneController();
      controller->selectCatalogControl(controller->catalogVisibleRows() + 3);
      mappedInputManager.simulatorInjectRelease(MappedInputManager::Button::Confirm);
    }
  }
  if (scene == 6 && frame == 11) {
    RenderLock lock;
    auto* controller = booksync::catalogSceneController();
    if (controller->catalogPanel() != booksync::CatalogSurface::Panel::Books || !library.wanted.filter.authors.count) {
      LOG_ERR("BSC", "Group header route failed: panel=%u authors=%u", unsigned(controller->catalogPanel()),
              unsigned(library.wanted.filter.authors.count));
      std::fflush(nullptr);
      std::_Exit(5);
    }
#if CROSSINK_APP_CAP_TOUCH
    if (mappedInputManager.hasTouch()) {
      int bx = 0, by = 0;
      if (!booksync::catalogScenarioBackTarget(bx, by)) {
        LOG_ERR("BSC", "Back capsule hit box missing");
        std::fflush(nullptr);
        std::_Exit(5);
      }
      mappedInputManager.simulatorInjectTouchDown(bx, by);
      mappedInputManager.simulatorInjectTouchRelease(bx, by);
    } else
#endif
      mappedInputManager.simulatorInjectRelease(MappedInputManager::Button::Back);
  }
  if (scene == 6 && frame == 14) {
    RenderLock lock;
    auto* controller = booksync::catalogSceneController();
    if (controller->catalogPanel() != booksync::CatalogSurface::Panel::Groups ||
        controller->catalogFocus() != controller->catalogVisibleRows() + 3) {
      LOG_ERR("BSC", "Group return failed: panel=%u focus=%u rows=%u", unsigned(controller->catalogPanel()),
              unsigned(controller->catalogFocus()), unsigned(controller->catalogVisibleRows()));
      std::fflush(nullptr);
      std::_Exit(6);
    }
    controller->selectCatalogControl(0);
  }
  // Page forwards/backwards through the kit footer using its rendered hit regions.
  if (scene == 10 && (frame == 8 || frame == 11)) {
    const bool next = frame == 8;
    auto* controller = booksync::catalogSceneController();
    if (!controller || (!next && controller->catalogOffset() != 5)) {
      LOG_ERR("BSC", "Footer route failed: scene=%u next=%u offset=%u", scene, unsigned(next),
              controller ? unsigned(controller->catalogOffset()) : 999u);
      std::fflush(nullptr);
      std::_Exit(8);
    }
#if CROSSINK_APP_CAP_TOUCH
    if (mappedInputManager.hasTouch()) {
      int x = 0, y = 0;
      {
        RenderLock lock;
        if (!booksync::catalogScenarioPageTarget(next, x, y)) std::_Exit(8);
      }
      mappedInputManager.simulatorInjectTouchDown(x, y);
      mappedInputManager.simulatorInjectTouchRelease(x, y);
    } else
#endif
    {
      RenderLock lock;
      controller->selectCatalogControl(controller->catalogVisibleRows() + (next ? 2 : 1));
      mappedInputManager.simulatorInjectRelease(MappedInputManager::Button::Confirm);
    }
  }
  if (scene == 10 && frame == 14) {
    RenderLock lock;
    auto* controller = booksync::catalogSceneController();
    if (!controller || controller->catalogOffset() ||
        controller->catalogPanel() != booksync::CatalogSurface::Panel::Books)
      std::_Exit(9);
    controller->selectCatalogControl(0);
  }
  if (std::getenv("BOOKSYNC_SYNC_FAILURE") && !connectingFixture()) {
    if (frame == 7) booksync::catalogSceneController()->selectCatalogControl(13);
    if (frame == 8 || frame == 10) mappedInputManager.simulatorInjectRelease(MappedInputManager::Button::Right);
    if (frame == 9 || frame == 11) {
      if (booksync::catalogSceneController()->catalogFocus() != 14) std::_Exit(11);
      if (frame == 11 && std::getenv("BOOKSYNC_SYNC_TAP_RETRY")) {
        booksync::catalogSceneController()->selectCatalogControl(0);
        if (!booksync::catalogScenarioTapRetry()) std::_Exit(13);
      } else
        mappedInputManager.simulatorInjectRelease(frame == 9 ? MappedInputManager::Button::Left
                                                             : MappedInputManager::Button::Confirm);
    }
    if (frame == 10 && booksync::catalogSceneController()->catalogFocus() != 13) std::_Exit(12);
    if (frame == 14) {
      if (library.syncCalls != 1) std::_Exit(10);
      if (!std::getenv("BOOKSYNC_SYNC_RETRY_FOCUS")) booksync::catalogSceneController()->selectCatalogControl(0);
    }
  }
  // Exercise Back through the actual input loop for every captured state.
  if (frame == 26) {
    mappedInputManager.simulatorInjectRelease(MappedInputManager::Button::Back);
    return true;
  }
  if (frame == 29) {
    RenderLock lock;
    const auto* controller = booksync::catalogSceneController();
    using Panel = booksync::CatalogSurface::Panel;
    using Dialog = booksync::CatalogSurface::Dialog;
    if (capturedDialog != Dialog::None) {
      if (!controller || controller->catalogDialog() != Dialog::None || controller->catalogPanel() != capturedPanel ||
          controller->catalogOffset() != capturedOffset || controller->catalogFocus() != 1)
        std::_Exit(10);
    } else if (capturedPanel == Panel::Dashboard) {
      if (controller && controller->catalogLive()) std::_Exit(11);
    } else {
      const bool scoped = scene == 10 || scene == 12 || scene == 13 || scene == 14 || scene == 16;
      if (!controller || controller->catalogPanel() != (scoped ? Panel::Sources : Panel::Dashboard) ||
          controller->catalogOffset())
        std::_Exit(12);
    }
    LOG_INF("BSC", "Catalog Back PASS: %s", catalogFixture::names[scene]);
    if (std::getenv("BOOKSYNC_COPY_MEMORY")) {
      LOG_INF("BSC", "BookSync copy memory PASS: translated error and native Back");
      std::fflush(nullptr);
      std::_Exit(0);
    }
    frame = 0;
    if (std::getenv("BOOKSYNC_CATALOG_PLACEHOLDERS")) {
      LOG_INF("BSC", "BookSync titled placeholders and Untitled fallback PASS");
      std::fflush(nullptr);
      std::_Exit(0);
    }
    if (++scene == std::size(catalogFixture::names)) {
      LOG_INF("BSC", "BookSync F36a PASS: 30 approved states + 2 empty/count cases; Back PASS for every state");
      std::fflush(nullptr);
      std::_Exit(0);
    }
    return true;
  }
  if (frame != 25) return true;
  const auto reads = library.reads;
  if (activityManager.requestUpdateAndWait() != RequestUpdateResult::Rendered) std::_Exit(2);
  {
    RenderLock lock;
    if (library.reads != reads || library.connects) {
      LOG_ERR("BSC", "Catalog paint performed Library work or automatic connection");
      std::_Exit(3);
    }
    std::filesystem::create_directories(output);
    const auto path = std::filesystem::path(output) / (std::string(catalogFixture::names[scene]) + ".pgm");
    FILE* file = std::fopen(path.c_str(), "wb");
    if (!file) std::_Exit(4);
    std::fprintf(file, "P5\n%d %d\n255\n", renderer.getScreenWidth(), renderer.getScreenHeight());
    // Capture the presented panel, including native gray overlays. The BW
    // working framebuffer has already been restored for the next refresh.
    display.presentIfNeeded();
    SDL_Renderer* panelOutput = nullptr;
    for (uint32_t id = 1; id < 32; ++id)
      if (auto* window = SDL_GetWindowFromID(id))
        if (auto* candidate = SDL_GetRenderer(window)) panelOutput = candidate;
    const int width = renderer.getScreenWidth(), height = renderer.getScreenHeight();
    int w = 0, h = 0;
    if (!panelOutput || SDL_GetRendererOutputSize(panelOutput, &w, &h) || w != width - 4 || h != height - 4 || w > 1024)
      std::_Exit(61);
    // Host-only scanline scratch; never part of the embedded firmware.
    std::array<uint32_t, 1024> scanline{};
    for (int y = 0; y < height; ++y) {
      if (y >= 2 && y < height - 2) {
        SDL_Rect row{0, y - 2, w, 1};
        if (SDL_RenderReadPixels(panelOutput, &row, SDL_PIXELFORMAT_ARGB8888, scanline.data(), w * 4)) std::_Exit(62);
      }
      for (int x = 0; x < width; ++x)
        std::fputc(x < 2 || x >= width - 2 || y < 2 || y >= height - 2 ? 255 : scanline[x - 2] & 255, file);
    }
    std::fclose(file);
    const auto geometry =
        std::filesystem::path(output) / (std::string(catalogFixture::names[scene]) + ".geometry.json");
    if (!booksync::writeCatalogGeometry(geometry.c_str())) {
      LOG_ERR("BSC", "Geometry write failed: scene=%u", scene);
      std::fflush(nullptr);
      std::_Exit(8);
    }
  }
  if (connectingFixture()) return true;
  if (std::getenv("BOOKSYNC_SYNC_FAILURE") && !connectingFixture()) {
    LOG_INF("BSC", "BookSync sync failure PASS: distinct issue, explicit Retry, saved navigation retained");
    std::fflush(nullptr);
    std::_Exit(0);
  }
  const auto* controller = booksync::catalogSceneController();
  capturedDialog = controller->catalogDialog();
  capturedPanel = controller->catalogPanel();
  capturedOffset = controller->catalogOffset();
  return true;
}
}  // namespace catalogSurfaceScenario
