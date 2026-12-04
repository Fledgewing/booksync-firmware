// SPDX-License-Identifier: GPL-3.0-or-later
#include "LocalReading.h"

#include <cstring>
namespace booksync::storage {
namespace {
void put(char* p, uint64_t v, unsigned n) {
  for (unsigned i = 0; i < n; ++i) p[i] = char(v >> (8 * i));
}
uint64_t get(const char* p, unsigned n) {
  uint64_t v = 0;
  for (unsigned i = 0; i < n; ++i) v |= uint64_t(uint8_t(p[i])) << (8 * i);
  return v;
}
}  // namespace
bool LocalReading::read(LifecycleJournal& journal, ScopeView scope, const SourceIdentity& source, JournalEntry& entry) {
  return journal.recover() == JournalResult::Ok && journal.pending() == 1 &&
         journal.read(1, entry, scratch_.data(), scratch_.size()) == JournalResult::Ok &&
         entry.adapter == scope.server && entry.owner == scope.account && entry.document == "local-reading-v1" &&
         entry.payload.size() == 64 && !std::memcmp(entry.payload.data(), source.book.bytes.data(), 16) &&
         !std::memcmp(entry.payload.data() + 16, source.edition.bytes.data(), 16) &&
         !std::memcmp(entry.payload.data() + 32, source.revision.bytes.data(), 32) && entry.checkpoint.size() == 40 &&
         entry.checkpoint.substr(0, 4) == "BRL1";
}
bool LocalReading::load(ScopeView scope, const SourceIdentity& source, LocalReadingValue& value) {
  value = {};
  if (!paths_.set(scope, source, ".reading")) return false;
  LifecycleJournal journal(paths_.paths(), {16384, 1});
  JournalEntry entry;
  if (!read(journal, scope, source, entry)) return false;
  const char* p = entry.checkpoint.data();
  if (uint8_t(p[24]) > 1) return false;
  value = {get(p + 4, 8), uint32_t(get(p + 12, 4)), uint32_t(get(p + 16, 4)), uint32_t(get(p + 20, 4)), bool(p[24]),
           get(p + 32, 8)};
  return value.pages && value.page <= value.pages;
}
bool LocalReading::save(ScopeView scope, const SourceIdentity& source, LocalReadingValue value) {
  if (!value.pages || value.page > value.pages || !paths_.set(scope, source, ".reading")) return false;
  LifecycleJournal journal(paths_.paths(), {16384, 1});
  if (journal.recover() != JournalResult::Ok) return false;
  char bytes[40]{};
  std::memcpy(bytes, "BRL1", 4);
  put(bytes + 4, value.at, 8);
  put(bytes + 12, value.page, 4);
  put(bytes + 16, value.pages, 4);
  put(bytes + 20, value.seconds, 4);
  bytes[24] = value.stats;
  put(bytes + 32, value.revision, 8);
  if (journal.pending()) {
    JournalEntry entry;
    if (!read(journal, scope, source, entry)) return false;
    if (value.revision && get(entry.checkpoint.data() + 32, 8) > value.revision) return true;
    return journal.checkpoint(1, {bytes, sizeof(bytes)}) == JournalResult::Ok;
  }
  char identity[64];
  std::memcpy(identity, source.book.bytes.data(), 16);
  std::memcpy(identity + 16, source.edition.bytes.data(), 16);
  std::memcpy(identity + 32, source.revision.bytes.data(), 32);
  uint64_t id = 0;
  return journal.enqueue(
             {0, scope.server, scope.account, "local-reading-v1", {identity, sizeof(identity)}, {bytes, sizeof(bytes)}},
             id) == JournalResult::Ok;
}
}  // namespace booksync::storage
