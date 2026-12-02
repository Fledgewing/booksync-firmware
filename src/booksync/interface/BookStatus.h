// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "Delivery.h"
#include "Models.h"
namespace booksync {
// Persisted F20 values: append only, never renumber existing statuses.
enum class ReadingStatus : uint8_t { Unknown, Unread, Reading, Finished, OnHold, Abandoned, Rereading, WantToRead };
enum class BookStatusAction : uint8_t { Set, Undo, Release };
enum class BookStatusOutcome : uint8_t { None, Saved, Undone, Released, Stale, Error, Blocked };
struct BookStatusRequest {
  DeliveryTicket owner{};
  BookKey book{};
  uint64_t foreground = 0, operation = 0, token = 0;
  BookStatusAction action = BookStatusAction::Set;
  ReadingStatus desired = ReadingStatus::Unknown;
};
struct BookStatusResult {
  DeliveryTicket owner{};
  BookKey book{};
  uint64_t foreground = 0, operation = 0, token = 0, revision = 0;
  ReadingStatus status = ReadingStatus::Unknown;
  BookStatusOutcome outcome = BookStatusOutcome::None;
  bool held = false, canUndo = false;
};
static_assert(sizeof(BookStatusRequest) <= 256);
static_assert(sizeof(BookStatusResult) <= 256);
}  // namespace booksync
