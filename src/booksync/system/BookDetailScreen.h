// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <memory>

#include "booksync/interface/Library.h"
#ifdef SIMULATOR
#include "booksync/ui/BookDetail.h"
#endif
class Activity;
class GfxRenderer;
class MappedInputManager;
namespace booksync {
std::unique_ptr<Activity> createBookDetailScreen(GfxRenderer&, MappedInputManager&, Library&, BookKey);
#ifdef SIMULATOR
BookDetailSurface* detailScenarioController();
uint32_t detailScenarioPaints();
void detailScenarioChoose(uint8_t);
void detailScenarioGeometry(const char*);
#endif
}  // namespace booksync
