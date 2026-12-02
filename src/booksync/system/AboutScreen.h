// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstdint>
class GfxRenderer;
class MappedInputManager;
namespace booksync {
void showAbout(GfxRenderer&, MappedInputManager&);
#ifdef SIMULATOR
bool aboutControlCenter(uint8_t, int&, int&);
uint8_t aboutScene();
uint8_t aboutFocus();
uint8_t aboutPage();
uint8_t aboutPageCount();
#endif
}  // namespace booksync
