// SPDX-License-Identifier: GPL-3.0-or-later
#include "NativeHistory.h"

#include <Logging.h>
#include <Memory.h>
namespace booksync {
bool NativeHistory::start() {
  bytes_.reset();
  if (!records_.start()) return false;
  if (!records_.mayHaveRecords()) return true;
  // Up to 5.5 KiB per active history walk: never a task-stack buffer and not
  // resident in an empty/offline Home. Reused until the stream ends.
  bytes_ = makeUniqueNoThrow<char[]>(ScratchBytes);
  if (!bytes_) LOG_ERR("BSI", "Native history workspace allocation failed: %u bytes", unsigned(ScratchBytes));
  return bool(bytes_);
}
HistoryStep NativeHistory::next(void* context, ReadingVisit& visit) {
  auto& self = *static_cast<NativeHistory*>(context);
  visit = {};  // The previous borrowed path ends before scratch can retire.
  if (!self.bytes_ && !self.records_.mayHaveRecords()) return HistoryStep::End;
  if (!self.bytes_) return HistoryStep::Error;
  storage::JournalEntry entry;
  const auto result = self.records_.next(entry, self.bytes_.get(), ScratchBytes);
  if (result != storage::JournalResult::Ok) {
    self.bytes_.reset();
    return result == storage::JournalResult::NotFound ? HistoryStep::End : HistoryStep::Error;
  }
  if (entry.document != "native-source") return HistoryStep::Skip;
  reader::OpenCapture opened;
  if (!reader::Capture::decodeOpen(entry.payload, opened)) return HistoryStep::Error;
  if (opened.inspection) return HistoryStep::Skip;
  bool closed = false;
  if (entry.checkpoint.empty()) return HistoryStep::Skip;
  if (!reader::Capture::decode(entry.checkpoint, visit.sample, closed)) return HistoryStep::Error;
  visit.source = opened.bound ? opened.binding.source : storage::SourceIdentity{};
  visit.path = opened.path;
  visit.revision = entry.id;
  return HistoryStep::Record;
}
}  // namespace booksync
