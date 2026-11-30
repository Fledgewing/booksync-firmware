// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstdint>
class GfxRenderer;
class MappedInputManager;
namespace booksync {
void showFontAssets(GfxRenderer&, MappedInputManager&);
#ifdef SIMULATOR
bool fontAssetControlCenter(uint8_t, int&, int&);
uint8_t fontAssetScene();
uint8_t fontAssetFocus();
void failNextFontAssetLoad();
#endif
}  // namespace booksync
