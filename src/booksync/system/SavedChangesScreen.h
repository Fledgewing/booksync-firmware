// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "booksync/ui/saved_changes/Controller.h"
class GfxRenderer;
class MappedInputManager;
namespace booksync {
void showSavedChanges(GfxRenderer&, MappedInputManager&, Library&, SavedChangesScene = SavedChangesScene::Status);
#ifdef SIMULATOR
uint32_t savedChangesPaints();
bool savedChangesControlCenter(uint8_t, int&, int&);
SavedChangesScene savedChangesScene();
#endif
}  // namespace booksync
