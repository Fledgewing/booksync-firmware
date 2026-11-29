// SPDX-License-Identifier: GPL-3.0-or-later
#include "NativeHistory.h"
namespace booksync {
bool NativeHistory::start() { return records_.start(); }
HistoryStep NativeHistory::next(void* context, ReadingVisit& visit) {
  auto& self = *static_cast<NativeHistory*>(context);
  storage::JournalEntry entry;
  const auto result = self.records_.next(entry, self.bytes_.data(), self.bytes_.size());
  if (result == storage::JournalResult::NotFound) return HistoryStep::End;
  if (result != storage::JournalResult::Ok) return HistoryStep::Error;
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
