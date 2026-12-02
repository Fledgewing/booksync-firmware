// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstdint>

#include "booksync/interface/SettingsControls.h"
class GfxRenderer;
class MappedInputManager;
namespace booksync {
void showDeviceSettings(GfxRenderer&, MappedInputManager&, SettingsControlEntry = SettingsControlEntry::Hub);
#ifdef SIMULATOR
bool settingsControlCenter(uint8_t, int&, int&);
uint8_t settingsControlScene();
uint8_t settingsControlFocus();
#endif
}  // namespace booksync
