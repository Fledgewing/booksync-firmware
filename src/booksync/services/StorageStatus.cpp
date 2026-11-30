// SPDX-License-Identifier: GPL-3.0-or-later
#include "StorageStatus.h"
namespace booksync {
StorageStatus projectStorageStatus(StorageCard card, uint64_t total, uint64_t used) {
  StorageStatus out;
  out.card = card;
  if (card == StorageCard::Ready && total && used <= total) {
    out.totalBytes = total;
    out.freeBytes = total - used;
    out.spaceKnown = true;
  }
  return out;
}
}  // namespace booksync
