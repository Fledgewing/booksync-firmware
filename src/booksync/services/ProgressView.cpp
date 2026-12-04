// SPDX-License-Identifier: GPL-3.0-or-later
#include "ProgressView.h"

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
  if (store.load(scope, actual, record_, scratch_.data(), scratch_.size()) != storage::PositionLoad::Ready) return;
  if (PositionPolicy::newerDisplay(record_, localAt, row.readingKnown)) {
    row.progressKnown = true;
    row.progressPercent = uint8_t(record_.remote.percentage * 100 + 0.000001);
  }
}
}  // namespace booksync
