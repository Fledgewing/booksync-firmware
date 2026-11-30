// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <SDL.h>

#include <filesystem>

#include "booksync/services/OfflineLibrary.h"
#include "booksync/system/CatalogScreen.h"
extern GfxRenderer renderer;
extern MappedInputManager mappedInputManager;
namespace liveCatalogScenario {
inline bool active = false;
inline bool tick() {
  if (!active) return false;
  using namespace booksync;
  mappedInputManager.simulatorClearInputFrame();
  static unsigned frame = 0, scene = 0;
  ++frame;
  if (frame == 1) {
    if (!scene)
      showCatalogScene(renderer, mappedInputManager, offlineLibrary());
    else {
      RenderLock lock;
      auto* c = catalogSceneController();
      if (!c || c->catalogPanel() != CatalogSurface::Panel::Dashboard) std::_Exit(21);
      c->selectCatalogControl(scene == 1 ? 11 : scene == 2 ? 12 : scene == 3 ? 13 : 0);
      mappedInputManager.simulatorInjectRelease(MappedInputManager::Button::Confirm);
    }
  }
  if (frame >= 20 && frame < 10000) {
    auto* c = catalogSceneController();
    if (!c || c->catalogState() == CatalogSurface::State::Loading) return true;
    if (c->catalogState() == CatalogSurface::State::Error || c->catalogState() == CatalogSurface::State::Unsupported)
      std::_Exit(22);
    if (!scene && c->catalogCoverCount() && frame < (std::getenv("BOOKSYNC_REALISTIC_COVERS") ? 1400 : 250)) {
      bool ready = std::getenv("BOOKSYNC_ALL_COVERS_PRESENT");
      for (uint8_t i = 0; ready && i < c->catalogCoverCount(); ++i) ready = bool(c->catalogCover(i).id);
      if (!ready) return true;
    }
    if (scene == 4 && (c->catalogPanel() != CatalogSurface::Panel::Books || c->catalogRoot() != CatalogRoot::All))
      std::_Exit(30);
    if (scene == 2 && c->catalogResult().membershipComplete) std::_Exit(23);
    if (!scene) {
      const auto books = std::strtoul(std::getenv("BOOKSYNC_EXPECT_BOOKS"), nullptr, 10);
      const auto& shelves = c->catalogCovers();
      if (shelves.windowCount != 2 || shelves.count != 2 * std::min<unsigned long>(4, books) || !shelves.publication ||
          shelves.windows[0].total != books || shelves.windows[1].total != books)
        std::_Exit(29);
    }
    if (activityManager.requestUpdateAndWait() != RequestUpdateResult::Rendered) std::_Exit(24);
    {
      RenderLock lock;
      const char* names[] = {"library", "authors", "series-group-context", "on-card", "all-books"};
      const auto dir = std::filesystem::path(std::getenv("BOOKSYNC_LIVE_CATALOG_CAPTURES"));
      std::filesystem::create_directories(dir);
      const auto path = dir / (std::string(names[scene]) + ".pgm");
      FILE* file = std::fopen(path.c_str(), "wb");
      if (!file) std::_Exit(25);
      const int width = renderer.getScreenWidth(), height = renderer.getScreenHeight();
      std::fprintf(file, "P5\n%d %d\n255\n", width, height);
      if (std::getenv("BOOKSYNC_REALISTIC_COVERS")) {
        // Read the actual HAL gray compositor via SDL, not the restored 1-bit
        // working framebuffer. Host-only row scratch; never built for ESP32.
        display.presentIfNeeded();
        SDL_Renderer* output = nullptr;
        // SDL2-compat may reserve ID 1 for its HiDPI helper window.
        for (uint32_t id = 1; id < 32; ++id)
          if (auto* window = SDL_GetWindowFromID(id))
            if (auto* candidate = SDL_GetRenderer(window)) output = candidate;
        int w = 0, h = 0;
        const auto result = output ? SDL_GetRendererOutputSize(output, &w, &h) : -1;
        if (result || w != width - 4 || h != height - 4) {
          LOG_ERR("BSC", "SDL capture unavailable: renderer=%u viewport=%dx%d expected=%dx%d", bool(output), w, h,
                  width - 4, height - 4);
          std::_Exit(43);
        }
        std::array<uint32_t, 1024> row{};
        unsigned grayPixels = 0;
        for (int y = 0; y < height; ++y) {
          if (y >= 2 && y < height - 2) {
            SDL_Rect rect{0, y - 2, w, 1};
            if (SDL_RenderReadPixels(output, &rect, SDL_PIXELFORMAT_ARGB8888, row.data(), w * 4)) std::_Exit(44);
          }
          for (int x = 0; x < width; ++x) {
            const uint8_t value = x < 2 || x >= width - 2 || y < 2 || y >= height - 2 ? 255 : row[x - 2] & 255;
            if (value > 0 && value < 255) ++grayPixels;
            std::fputc(value, file);
          }
        }
        if (!scene && !grayPixels) std::_Exit(45);
        LOG_INF("BSC", "SDL native panel capture %s: %u gray pixels at 1x", names[scene], grayPixels);
      } else {
        for (int y = 0; y < height; ++y)
          for (int x = 0; x < width; ++x) std::fputc(renderer.isPixelBlack(x, y) ? 0 : 255, file);
      }
      std::fclose(file);
      if (!writeCatalogGeometry((dir / (std::string(names[scene]) + ".geometry.json")).c_str())) std::_Exit(26);
      std::filesystem::copy_file(std::getenv("BOOKSYNC_KIT_GEOMETRY"), dir / (std::string(names[scene]) + ".kit.txt"),
                                 std::filesystem::copy_options::overwrite_existing);
    }
    mappedInputManager.simulatorInjectRelease(MappedInputManager::Button::Back);
    frame = 10000;
  }
  if (frame == 10005) {
    const auto* c = catalogSceneController();
    if (scene && (!c || c->catalogPanel() != CatalogSurface::Panel::Dashboard)) std::_Exit(27);
    if (!scene && c && c->catalogLive()) std::_Exit(28);
    if (scene && std::getenv("BOOKSYNC_ALL_COVERS_PRESENT")) {
      static uint32_t waitingSince = 0;
      bool ready = c->catalogCoverCount() == 8;
      for (uint8_t i = 0; ready && i < c->catalogCoverCount(); ++i) ready = bool(c->catalogCover(i).id);
      if (ready)
        ready = activityManager.requestUpdateAndWait() == RequestUpdateResult::Rendered &&
                catalogSceneGrayCovers() == c->catalogCoverCount();
      if (!ready) {
        if (!waitingSince) waitingSince = millis();
        if (uint32_t(millis() - waitingSince) > 90000) {
          unsigned readyRefs = 0;
          for (uint8_t i = 0; i < c->catalogCoverCount(); ++i) readyRefs += bool(c->catalogCover(i).id);
          LOG_ERR("BSC", "Gray Back timeout: scene=%u count=%u references=%u rendered=%u dialog=%u", scene,
                  c->catalogCoverCount(), readyRefs, catalogSceneGrayCovers(), unsigned(c->catalogDialog()));
          std::_Exit(46);
        }
        frame = 10004;
        return true;
      }
      waitingSince = 0;
      LOG_INF("BSC", "Live catalog gray Back PASS: %u", scene);
    }
    LOG_INF("BSC", "Live catalog Back PASS: %u", scene);
    // The first dashboard Back closes it; reopen the same real facade.
    if (!scene) showCatalogScene(renderer, mappedInputManager, offlineLibrary());
    if (++scene == 5) {
      LOG_INF("BSC", "BookSync live catalog PASS: synced totals, partial Series, five Back routes");
      std::fflush(nullptr);
      std::_Exit(0);
    }
    frame = 0;
  }
  return true;
}
}  // namespace liveCatalogScenario
