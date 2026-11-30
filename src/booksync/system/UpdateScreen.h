// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstdint>
class GfxRenderer;
class MappedInputManager;
namespace booksync {
bool showUpdates(GfxRenderer&, MappedInputManager&);
#ifdef SIMULATOR
bool updateControlCenter(uint8_t, int&, int&);
uint8_t updateFocusedChoice();
bool updateMenuVisible();
bool updateDetailsVisible();
#endif
}  // namespace booksync
