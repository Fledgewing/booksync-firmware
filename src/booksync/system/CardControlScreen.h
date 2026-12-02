// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstdint>
class GfxRenderer;
class MappedInputManager;
namespace booksync {
void showCardControls(GfxRenderer&, MappedInputManager&);
// Card failure before preferences/account initialization; Back retains the native error escape.
bool showStartupCardControls(GfxRenderer&, MappedInputManager&);
#ifdef SIMULATOR
bool cardStartupRecovered();
bool cardControlCenter(uint8_t, int&, int&);
uint8_t cardControlScene();
uint8_t cardControlFocus();
void simulateCardReturnHold(bool);
void simulateCardHealth(uint8_t);
void simulateCardHost(uint8_t);
void simulateCardStartFailure(bool);
void simulateCardDrainHold(bool);
#endif
}  // namespace booksync
