// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstdint>
#include <memory>
class GfxRenderer;
class MappedInputManager;
class Activity;
namespace booksync {
std::unique_ptr<Activity> createSettingsSecurityGate(GfxRenderer&, MappedInputManager&);
void showSettingsSecurity(GfxRenderer&, MappedInputManager&);
#ifdef SIMULATOR
bool settingsSecurityControlCenter(uint8_t, int&, int&);
uint8_t settingsSecurityScene();
uint8_t settingsSecurityFocus();
uint8_t settingsSecurityEntered();
#endif
}  // namespace booksync
