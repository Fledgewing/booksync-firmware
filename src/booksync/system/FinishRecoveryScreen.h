// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// Review-only exposure uses the existing simulator gate. Physical navigation
// stays dormant until maintainer approval and the reader integration slice.
#ifdef SIMULATOR
#include <memory>

#include "booksync/interface/Library.h"
#include "components/BookSyncPresentation.h"
class Activity;
class MappedInputManager;
namespace booksync {
Rect finishRecoverySheet(const BookSyncPresentation::Frame&);
Rect finishRecoveryControl(const BookSyncPresentation::Frame&, FinishRecoveryAction);
void drawFinishRecovery(const GfxRenderer&, const BookSyncPresentation::Frame&, const FinishRecoveryView&,
                        FinishRecoveryAction focus);
std::unique_ptr<Activity> createFinishRecovery(GfxRenderer&, MappedInputManager&, Library&);
}  // namespace booksync
#endif
