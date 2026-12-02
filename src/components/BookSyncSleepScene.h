// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "BookSyncPresentation.h"
#include "booksync/interface/Sleep.h"

// F42 extension of the shared presentation kit. Caller supplies only frozen
// values and translated copy. No settings, Library, storage or network reads.
namespace BookSyncPresentation {
// Paint after cached artwork, before the panel refresh. Returns reserved cover
// height for Bar; call with paint=false to obtain that height before drawing art.
int sleepExtras(GfxRenderer& renderer, const booksync::SleepExtras& extras, bool paint = true);
void sleepMissing(const GfxRenderer& renderer, const char* title, const char* hint);
}  // namespace BookSyncPresentation
