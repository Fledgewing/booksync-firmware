// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstdint>
namespace booksync {
enum class StorageCard : uint8_t { Unknown, Missing, Ready };
struct StorageStatus {
  uint64_t freeBytes = 0, totalBytes = 0;
  StorageCard card = StorageCard::Unknown;
  bool spaceKnown = false, needsAttention = true;
};
static_assert(sizeof(StorageStatus) <= 24);
}  // namespace booksync
