// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "booksync/interface/StorageStatus.h"
namespace booksync {
// Pure projection: an unavailable/invalid size is never presented as zero free.
StorageStatus projectStorageStatus(StorageCard, uint64_t total, uint64_t used);
}  // namespace booksync
