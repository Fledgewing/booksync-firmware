// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <memory>

#include "HistorySource.h"
#include "booksync/storage/NativeArchive.h"
namespace booksync {
// Read-only F09 source; same serialized main-loop storage owner as capture.
class NativeHistory {
 public:
  bool start();
  HistorySource source() { return {next, this}; }

 private:
  storage::NativeRecords records_;
  // Fixed worst-case F07 record (three identities, payload and checkpoint),
  // reused across all visits. Stack unsuitable; no full history retained.
  static constexpr size_t ScratchBytes = 3 * storage::LifecycleJournal::MaxIdentity +
                                         storage::LifecycleJournal::MaxPayload +
                                         storage::LifecycleJournal::MaxCheckpoint;
  std::unique_ptr<char[]> bytes_;
  static HistoryStep next(void*, ReadingVisit&);
};
}  // namespace booksync
