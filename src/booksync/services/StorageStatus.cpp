// SPDX-License-Identifier: GPL-3.0-or-later
#include "StorageStatus.h"
namespace booksync {
StorageStatus projectStorageStatus(StorageCard card, uint64_t total, uint64_t used) {
  StorageStatus out;
  out.card = card;
  // A mounted volume can have a known total even if its free-space query fails.
  if (card != StorageCard::Missing) out.totalBytes = total;
  if (card == StorageCard::Ready && total && used <= total) {
    out.freeBytes = total - used;
    out.spaceKnown = true;
    // Ten percent free or less is nearly full. Division avoids overflow on
    // large volumes; full/missing/unreadable storage also needs attention.
    out.needsAttention = out.freeBytes <= total / 10;
  }
  return out;
}
}  // namespace booksync
