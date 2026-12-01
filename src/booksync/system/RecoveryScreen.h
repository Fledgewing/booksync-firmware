// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "booksync/interface/Library.h"
class GfxRenderer;
class MappedInputManager;
namespace booksync {
void showRecovery(GfxRenderer&, MappedInputManager&, Library&, RecoveryScene);
#ifdef SIMULATOR
bool recoveryControlCenter(uint8_t index, int& x, int& y);
uint32_t recoveryPaints();
#endif
}  // namespace booksync
