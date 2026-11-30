// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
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
    if (!scene && c->catalogCoverCount() && frame < (std::getenv("BOOKSYNC_REALISTIC_COVERS") ? 1400 : 250))
      return true;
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
      std::fprintf(file, "P5\n%d %d\n255\n", renderer.getScreenWidth(), renderer.getScreenHeight());
      for (int y = 0; y < renderer.getScreenHeight(); ++y)
        for (int x = 0; x < renderer.getScreenWidth(); ++x) std::fputc(renderer.isPixelBlack(x, y) ? 0 : 255, file);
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
