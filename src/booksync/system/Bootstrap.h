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
// Centre of a drawn Settings menu row (by entry index); false when off-page.
bool homeSettingsRowCenter(uint8_t index, int& x, int& y);
enum class HomeSceneLayout { WidgetGrid, Device };
// Component specimens retain their grid; device-flow fixtures opt into the
// same native layout used by showHome(). Neither path changes saved settings.
void showHomeScene(GfxRenderer& renderer, MappedInputManager& input, Library& library, bool edit = false,
                   HomeSceneLayout layout = HomeSceneLayout::WidgetGrid);
#endif
}  // namespace booksync
