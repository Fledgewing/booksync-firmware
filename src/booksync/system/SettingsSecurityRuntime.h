// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
namespace booksync {
bool settingsSecurityLocked();
void refreshSettingsSecurity();
void relockSettingsSecurity();
bool enterSettingsSecurity(bool gate);
bool workSettingsSecurity();
void leaveSettingsSecurity();
#ifdef SIMULATOR
void failNextSettingsCodeSave();
#endif
}  // namespace booksync
