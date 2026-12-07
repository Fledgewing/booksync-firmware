#pragma once

#include "Upgrade.h"
#include "activities/ActivityManager.h"
#include "booksync/interface/Library.h"

namespace booksync {
// Neutral retained-runtime bridge. Main loop only; uses ActivityManager ownership.
Library& homeLibrary();
void showUpgradeReview(GfxRenderer&, MappedInputManager&);
void showHomeSettings(GfxRenderer& renderer, MappedInputManager& input);
std::unique_ptr<Activity> createHomeEditor(GfxRenderer& renderer, MappedInputManager& input);
void showHome(GfxRenderer& renderer, MappedInputManager& input, HalDisplay::RefreshMode refresh);
#ifdef SIMULATOR
bool selectHomeReminderEntryScene();
// Scenario-only counter; caller holds RenderLock.
uint32_t homeScenePaints();
bool noticeControlCenter(uint8_t index, int& x, int& y);
// Compact widget specimens retain their approved component coordinates. Device
// scenarios opt into the live Home layout used by production showHome().
void showHomeScene(GfxRenderer& renderer, MappedInputManager& input, Library& library, bool edit = false,
                   bool deviceLayout = false);
#endif
}  // namespace booksync
