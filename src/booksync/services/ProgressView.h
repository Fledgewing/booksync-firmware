// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "booksync/interface/Models.h"
#include "booksync/storage/LocalReading.h"
#include "booksync/storage/PositionStore.h"
namespace booksync {
using CompletionReader = bool (*)(std::string_view);
using ReadingResolver = bool (*)(storage::ScopeView, std::string_view, storage::SourceIdentity&);
void bindCompletionReader(CompletionReader, ReadingResolver = nullptr);
// Worker-owned reusable 16-KiB view workspace. No storage work from paint.
class ProgressView {
 public:
  void apply(storage::ScopeView, const storage::SourceIdentity&, std::string_view path, BookRow&, uint64_t localAt = 0);

 private:
  storage::LocalReading local_;
  storage::SourcePaths paths_;
  std::array<char, storage::PositionStore::MaxBytes> scratch_{};
  storage::PositionRecord record_{};
};
}  // namespace booksync
