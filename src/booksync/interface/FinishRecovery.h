// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <array>
#include <cstdint>

namespace booksync {
enum class FinishRecoveryState : uint8_t { ResultUnknown, UndoPending, PreviousUnknown };
enum class FinishRecoveryAction : uint8_t { BackToBook, Home, Undo };
// An immutable foreground snapshot. The provider owns the scoped durable event
// and reader position; presentation never reconstructs either from a book title.
struct FinishRecoveryRequest {
  uint64_t lifetime = 0, event = 0;
  FinishRecoveryAction action = FinishRecoveryAction::BackToBook;
};
struct FinishRecoveryView {
  // Provider-issued, nonreused presentation lifetime scoped to account/book.
  // The event is the durable finish receipt. Neither is a pointer or credential.
  uint64_t lifetime = 0, event = 0;
  bool available = false;
  FinishRecoveryState state = FinishRecoveryState::ResultUnknown;
  std::array<char, 96> title{};
};
static_assert(sizeof(FinishRecoveryView) <= 128);
}  // namespace booksync
