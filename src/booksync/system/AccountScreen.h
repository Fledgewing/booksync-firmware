// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <memory>

#include "booksync/interface/Library.h"
class Activity;
class GfxRenderer;
class MappedInputManager;
namespace booksync {
// Explicit setup/settings navigation seam. Never invoked by an auth worker.
std::unique_ptr<Activity> createAccountSignIn(GfxRenderer&, MappedInputManager&, Library&);
void showLogins(GfxRenderer&, MappedInputManager&, Library&);
void showAccountForm(GfxRenderer&, MappedInputManager&, Library&);
void showServiceChoice(GfxRenderer&, MappedInputManager&, Library&);
// Main-loop caller holds RenderLock. A visible account form must paint this
// exact Busy revision before network admission may park the C3 framebuffer.
// Headless account work has no foreground frame to wait for.
bool accountFormWorkFrameReady(uint64_t form, uint64_t revision);
#ifdef SIMULATOR
bool loginsControlCenter(uint8_t, int&, int&);
uint32_t loginsPaints();
bool loginsControlInk(uint8_t);
uint8_t loginsPage();
uint8_t loginsFocus();
void loginsReviewState(const char*);
bool serviceChoiceControlCenter(uint8_t index, int& x, int& y);
bool accountFormControlCenter(uint8_t index, int& x, int& y);
uint32_t serviceChoicePaints();
uint32_t accountFormPaints();
#endif
}  // namespace booksync
