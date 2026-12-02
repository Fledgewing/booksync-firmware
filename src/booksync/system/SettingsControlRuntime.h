// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
class GfxRenderer;
namespace booksync {
bool enterSettingsControls(GfxRenderer&);
bool workSettingsControls(GfxRenderer&);
void leaveSettingsControls();
#ifdef SIMULATOR
void failNextSettingsControlSave();
#endif
}  // namespace booksync
