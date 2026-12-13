// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <memory>

#include "booksync/interface/Library.h"
#ifdef SIMULATOR
#include "booksync/ui/Catalog.h"
#endif
class Activity;
class GfxRenderer;
class MappedInputManager;
namespace booksync {
std::unique_ptr<Activity> createCatalogScreen(GfxRenderer&, MappedInputManager&, Library&, CatalogRoute entry = {});
#ifdef SIMULATOR
CatalogSurface* catalogSceneController();
void catalogSceneEnterSeries(uint8_t group);
void showCatalogScene(GfxRenderer&, MappedInputManager&, Library&);
uint32_t catalogScenePaints();
uint8_t catalogSceneGrayCovers();
bool catalogScenarioTapRetry();
bool catalogScenarioControlTarget(unsigned index, int& x, int& y);
bool catalogScenarioPageTarget(bool next, int& x, int& y);
bool catalogScenarioBackTarget(int& x, int& y);
bool writeCatalogGeometry(const char* path);
#endif
}  // namespace booksync
