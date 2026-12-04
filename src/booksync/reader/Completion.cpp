// SPDX-License-Identifier: GPL-3.0-or-later
#include "Completion.h"

#include <Logging.h>
#include <Memory.h>
#include <strings.h>

#include <cstdio>
#include <functional>

#include "PreparedCapture.h"
#include "activities/reader/BookReadingStats.h"
#include "activities/reader/BookStatsTracking.h"
#include "activities/reader/GlobalReadingStats.h"
#include "booksync/reader/Capture.h"
#include "booksync/services/Finish.h"
namespace booksync::reader {
namespace {
// Cache identity is native path hashing, never protocol or canonical authority.
// Caller has already verified the exact closed F08 source before incoming work.
std::string cacheFor(std::string_view path) {
  const std::string file(path);
  const auto dot = path.rfind('.');
  if (dot == path.npos) return {};
  const char* ext = file.c_str() + dot;
  const char* kind = !strcasecmp(ext, ".epub")                               ? "epub"
                     : !strcasecmp(ext, ".txt")                              ? "txt"
                     : !strcasecmp(ext, ".xtc") || !strcasecmp(ext, ".xtch") ? "xtc"
                                                                             : nullptr;
  if (!kind) return {};
  uint64_t hash = std::hash<std::string>{}(file);
  if (kind == std::string_view("epub")) {
    const auto legacy = std::string("/.crosspoint/epub_") + std::to_string(hash);
    hash = 14695981039346656037ULL;
    for (uint8_t c : path) hash = (hash ^ c) * 1099511628211ULL;
    const auto current = std::string("/.crosspoint/epub_") + std::to_string(hash);
    if (!Storage.exists(current.c_str()) && Storage.exists(legacy.c_str())) return legacy;
    return current;
  }
  char out[64];
  std::snprintf(out, sizeof(out), "/.crosspoint/%s_%llu", kind, static_cast<unsigned long long>(hash));
  return out;
}
struct Native final : CompletionNative {
  bool book(const CompletionPlan& plan) override {
    const std::string cache(plan.cache);
    auto value = BookReadingStats::load(cache);
    if (value.counterId.bytes != plan.bookCounter ||
        (value.isCompleted != plan.before && value.isCompleted != plan.completed))
      return false;
    value.isCompleted = plan.completed;
    if (plan.completed) {
      value.estimatedTimeLeftSeconds = 0;
      if (!value.finishedDateManual && plan.year) value.finishedDate = {plan.year, plan.month, plan.day};
    }
    return value.save(cache);
  }
  bool totals(const CompletionPlan& plan) override {
    auto value = GlobalReadingStats::load();
    if (GlobalReadingStats::recoveryRequired() || value.counterId.bytes != plan.globalCounter ||
        (value.completedBooks != plan.beforeCount && value.completedBooks != plan.afterCount))
      return false;
    value.completedBooks = plan.afterCount;
    return value.save();
  }
};
struct Work {
  Native native;
  std::array<char, IncomingFinish::MaxBytes> scratch{};
  IncomingFinish finish{
      {"/.booksync/local-completion", "/.booksync/local-completion.tmp", "/.booksync/local-completion.bak"},
      native,
      scratch.data(),
      scratch.size()};
};
// One cold completion/recovery workspace (<512 bytes) cannot live on the task stack.
// Owned only for the serialized operation; no allocation on reading/page loops.
std::unique_ptr<Work> workspace() {
  auto work = makeUniqueNoThrow<Work>();
  if (!work) LOG_ERR("BSF", "Completion workspace unavailable (%u bytes)", unsigned(sizeof(Work)));
  return work;
}
}  // namespace
bool recoverCompletion() {
  GlobalReadingStats::completionRecovery = recoverCompletion;
  auto work = workspace();
  return work && work->finish.recover();
}
bool setCompleted(const std::string& cache, BookReadingStats& book, GlobalReadingStats& totals, bool completed,
                  bool track, bool incoming) {
  auto work = workspace();
  if (!work || !work->finish.recover()) return false;
  if (!Storage.exists("/.booksync") && !Storage.mkdir("/.booksync")) {
    LOG_ERR("BSF", "Completion journal directory unavailable");
    return false;
  }
  GlobalReadingStats diskTotals;
  if (GlobalReadingStats::loadStored(diskTotals)) {
    if (diskTotals.counterId.bytes != totals.counterId.bytes) return false;
    totals.completedBooks = diskTotals.completedBooks;
  } else if (GlobalReadingStats::recoveryRequired())
    return false;
  BookReadingStats diskBook;
  if (BookReadingStats::loadStored(cache, diskBook)) {
    if (diskBook.counterId.bytes != book.counterId.bytes) return false;
    book.isCompleted = diskBook.isCompleted;
  } else if (BookReadingStats::hasStoredFiles(cache)) {
    LOG_ERR("BSF", "Unreadable book statistics retained; completion deferred");
    return false;
  }
  // Persist the current native observation first; completion itself remains at
  // its old value until the write-ahead intent is durable. Never save position.
  if ((incoming && book.isCompleted) || book.isCompleted == completed) return true;
  if (GlobalReadingStats::recoveryRequired() || !book.save(cache) || !totals.save()) return false;
  CompletionPlan plan;
  plan.cache = cache;
  plan.bookCounter = book.counterId.bytes;
  plan.globalCounter = totals.counterId.bytes;
  plan.before = book.isCompleted;
  plan.completed = completed;
  plan.beforeCount = plan.afterCount = totals.completedBooks;
  if (track) {
    if (completed && plan.afterCount != UINT32_MAX)
      ++plan.afterCount;
    else if (!completed && plan.afterCount)
      --plan.afterCount;
  }
  if (completed && track && !book.finishedDateManual) {
    ReadingStatsDateTime now;
    if (getCurrentLocalReadingStatsDateTime(now)) {
      plan.year = now.date.year;
      plan.month = now.date.month;
      plan.day = now.date.day;
    }
  }
  if (!work->finish.apply(plan)) return false;
  book = BookReadingStats::load(cache);
  totals = GlobalReadingStats::load();
  if (!incoming && captureChanged) captureChanged();
  return true;
}
bool receiveCompletion(std::string_view path) {
  if (!recoverCompletion()) return false;
  const auto cache = cacheFor(path);
  if (cache.empty()) return false;
  if ((!Storage.exists("/.crosspoint") && !Storage.mkdir("/.crosspoint")) ||
      (!Storage.exists(cache.c_str()) && !Storage.mkdir(cache.c_str()))) {
    LOG_ERR("BSF", "Incoming completion cache unavailable");
    return false;
  }
  auto book = BookReadingStats::load(cache);
  auto totals = GlobalReadingStats::load();
  return setCompleted(cache, book, totals, true, BookStatsTracking::isEnabled(cache), true);
}
bool resolveReadingSource(storage::ScopeView scope, std::string_view path, storage::SourceIdentity& source) {
  auto prepared = makeUniqueNoThrow<PreparedCapture>(scope, path);
  OpenCapture opened;
  if (!prepared) {
    LOG_ERR("BSC", "Current-book binding workspace unavailable");
    return false;
  }
  if (!prepared->load(opened)) return false;
  source = opened.binding.source;
  return true;
}
bool bookCompleted(std::string_view path) {
  const auto cache = cacheFor(path);
  return !cache.empty() && BookReadingStats::peekCompleted(cache);
}
}  // namespace booksync::reader
