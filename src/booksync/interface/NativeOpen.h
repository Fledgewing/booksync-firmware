// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "booksync/interface/Delivery.h"
#include "booksync/interface/Identity.h"
namespace booksync {
enum class NativeOpenState : uint8_t { None, Pending, Resolved, Opened, Missing, Failed };
struct NativeOpenResult {
  BookKey book{};
  DeliveryTicket owner{};
  uint64_t sequence = 0;
  NativeOpenState state = NativeOpenState::None;
};
static_assert(sizeof(NativeOpenResult) <= 256);
}  // namespace booksync
