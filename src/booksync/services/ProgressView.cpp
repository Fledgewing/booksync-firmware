// SPDX-License-Identifier: GPL-3.0-or-later
#include "ProgressView.h"

#include <Logging.h>
#include <Memory.h>

#include <algorithm>

#include "PositionPolicy.h"
namespace booksync {
namespace {
CompletionReader completion = nullptr;
ReadingResolver resolve = nullptr;
}  // namespace
void bindCompletionReader(CompletionReader value, ReadingResolver resolver) {
  completion = value;
  resolve = resolver;
}
void ProgressView::apply(storage::ScopeView scope, const storage::SourceIdentity& source, std::string_view path,
                         BookRow& row, uint64_t localAt) {
  row.progressKnown = false;
  row.progressPercent = 0;
  if (completion) row.finished = completion(path);
  auto actual = source;
  if (!storage::valid(actual) && (!resolve || !resolve(scope, path, actual))) return;
  row.book = actual.book.bytes;
  row.edition = actual.edition.bytes;
  row.revision = actual.revision.bytes;
  row.identityKnown = true;
  storage::LocalReadingValue local;
  if (local_.load(scope, actual, local) && local.at >= localAt) {
    localAt = local.at;
    row.page = local.page;
    row.pages = local.pages;
    row.seconds = local.seconds;
    row.readingKnown = true;
    row.statsKnown = local.stats;
  }
  row.progressKnown = false;
  if (!paths_.set(scope, actual, ".position")) return;
  storage::PositionStore store(paths_.paths());
  const size_t bytes = store.workspaceSize();
  if (!bytes) return;
  if (bytes > capacity_) {
    // Borrowed record views are consumed within apply; no old buffer survives
    // a larger record. Reuse the high-water allocation on subsequent rows.
    const size_t capacity =
        std::max(bytes, std::min(storage::PositionStore::MaxBytes, capacity_ ? capacity_ * 2 : size_t(512)));
    record_ = {};
    scratch_.reset();
    capacity_ = 0;
    scratch_ = makeUniqueNoThrow<char[]>(capacity);
    if (!scratch_) {
      LOG_ERR("BSP", "Progress display workspace unavailable; retaining local display");
      return;
    }
    capacity_ = capacity;
  }
  if (store.load(scope, actual, record_, scratch_.get(), capacity_) != storage::PositionLoad::Ready) return;
  if (PositionPolicy::newerDisplay(record_, localAt, row.readingKnown)) {
    row.progressKnown = true;
    row.progressPercent = uint8_t(record_.remote.percentage * 100 + 0.000001);
  }
}
}  // namespace booksync
