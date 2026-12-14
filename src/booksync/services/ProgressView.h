// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <memory>

#include "booksync/interface/Models.h"
#include "booksync/storage/LocalReading.h"
#include "booksync/storage/PositionStore.h"
namespace booksync {
using CompletionReader = bool (*)(std::string_view);
using ReadingResolver = bool (*)(storage::ScopeView, std::string_view, storage::SourceIdentity&);
void bindCompletionReader(CompletionReader, ReadingResolver = nullptr);
// Worker-owned reusable position workspace, sized only for an existing record.
// No storage work or allocation from paint.
class ProgressView {
 public:
  void apply(storage::ScopeView, const storage::SourceIdentity&, std::string_view path, BookRow&, uint64_t localAt = 0);

 private:
  storage::LocalReading local_;
  storage::SourcePaths paths_;
  std::unique_ptr<char[]> scratch_;
  size_t capacity_ = 0;
  storage::PositionRecord record_{};
};
}  // namespace booksync
