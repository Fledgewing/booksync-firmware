// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
class GfxRenderer;
class MappedInputManager;
#include "booksync/interface/Delivery.h"
namespace booksync {
enum class FullRefreshReason : uint8_t { FirstSync, Repair, QuickUnavailable };
bool offerFullRefresh(GfxRenderer&, MappedInputManager&, DeliveryTicket, FullRefreshReason);
bool takeFullRefreshApproval(DeliveryTicket&);
bool showLibraryRefresh(GfxRenderer&, MappedInputManager&);
}
