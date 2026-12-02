// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "LifecycleJournal.h"
#include "SourcePaths.h"
namespace booksync::storage {
struct LocalReadingValue {
  uint64_t at = 0;
  uint32_t page = 0, pages = 0, seconds = 0;
  bool stats = false;
  uint64_t revision = 0;
};
// Optional latest native observation for worker projections. Not a reader
// position file and never replayed into one. One reused bounded codec per owner.
class LocalReading {
 public:
  bool load(ScopeView, const SourceIdentity&, LocalReadingValue&);
  bool save(ScopeView, const SourceIdentity&, LocalReadingValue);

 private:
  SourcePaths paths_;
  std::array<char, 512> scratch_{};
  bool read(LifecycleJournal&, ScopeView, const SourceIdentity&, JournalEntry&);
};
}  // namespace booksync::storage
