// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "Delivery.h"
#include "Models.h"
namespace booksync {
enum class BookRemovalAction : uint8_t { Preview, Remove, Undo, Release };
enum class BookRemovalOutcome : uint8_t { None, Ready, Removed, Undone, Released, Blocked, Error, Stale };
struct BookRemovalRequest {
  DeliveryTicket owner{};
  BookKey book{};
  uint64_t foreground = 0, operation = 0, token = 0;
  BookRemovalAction action = BookRemovalAction::Preview;
};
struct BookRemovalResult {
  DeliveryTicket owner{};
  BookKey book{};
  uint64_t foreground = 0, operation = 0, token = 0, revision = 0;
  BookRemovalOutcome outcome = BookRemovalOutcome::None;
  bool canUndo = false;
};
static_assert(sizeof(BookRemovalResult) <= 256);
}  // namespace booksync
