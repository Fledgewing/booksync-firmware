// SPDX-License-Identifier: GPL-3.0-or-later
#include "Bridge.h"

#include <Logging.h>
#include <Memory.h>
#include <TrustedTime.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <optional>

#include "ChapterCapture.h"
#include "PreparedCapture.h"
#include "activities/RenderLock.h"
#include "activities/reader/NativeReaderObserver.h"
#include "activities/reader/ReadingSessionJournal.h"
namespace booksync::reader {
namespace {
constexpr storage::PublishPaths Paths{"/.booksync/reader.journal", "/.booksync/reader.journal.tmp",
                                      "/.booksync/reader.journal.bak"};
storage::LifecycleJournal journal(Paths);
storage::PageJournal pageHistory("/.booksync/pages");
PageCaptureQueue pageQueue;  // Pending accepted intervals must outlive reader activities.
bool pagesReady = false;
bool ready = false;
Bridge* active = nullptr;
std::array<char, 129> selectedServer{}, selectedAccount{};
CaptureEntropy entropy = nullptr;
void* entropyContext = nullptr;
bool prepare() {
  // The worker may have recovered this producer before the first reader opens.
  // Hook installation belongs to reader preparation, independently of recovery.
  native_reader_observer::identity = Bridge::issueNativeIdentity;
  native_reader_observer::creationTime = Bridge::nativeCreationTime;
  native_reader_observer::artifact = [](std::string_view kind, std::string_view book, const char* path, bool deleted) {
    std::optional<RenderLock> lock;
    if (!RenderLock::heldByCurrentTask()) lock.emplace();
    const auto result = Bridge::artifact(kind, book, path, deleted);
    if (result != storage::JournalResult::Ok) LOG_ERR("BSC", "Native artifact not captured: %u", unsigned(result));
  };
  if (ready) {
    if (journal.verify() == storage::JournalResult::Ok) return true;
    ready = false;
  }
  if (!Storage.exists("/.booksync") && !Storage.mkdir("/.booksync")) {
    LOG_ERR("BSC", "Cannot create local capture directory");
    return false;
  }
  ready = journal.recover() == storage::JournalResult::Ok;
  return ready;
}

}  // namespace
void setCaptureContext(storage::ScopeView scope, CaptureEntropy issuer, void* context) {
  selectedServer.fill(0);
  selectedAccount.fill(0);
  entropy = nullptr;
  entropyContext = nullptr;
  if (scope.server.empty() || scope.server.size() >= selectedServer.size() || scope.account.empty() ||
      scope.account.size() >= selectedAccount.size())
    return;
  std::memcpy(selectedServer.data(), scope.server.data(), scope.server.size());
  std::memcpy(selectedAccount.data(), scope.account.data(), scope.account.size());
  entropy = issuer;
  entropyContext = context;
}
storage::LifecycleJournal* capturedJournal() {
  ready = journal.recover() == storage::JournalResult::Ok;
  return ready ? &journal : nullptr;
}
Bridge::Bridge() : capture_(journal), pages_(pageQueue) {}
Bridge::~Bridge() {
  if (active == this) active = nullptr;
}
uint32_t Bridge::nativeCreationTime(std::string_view kind, std::string_view path) {
  if (!active || kind != "bookmarks" || path != active->path_ || !active->capture_.hasBoundSource() ||
      trustedtime::clockStatus() == trustedtime::ClockSource::Unknown)
    return 0;
  const auto now = std::time(nullptr);
  return now >= 946684800LL && uint64_t(now) <= UINT32_MAX ? uint32_t(now) : 0;
}
bool Bridge::issueNativeIdentity(std::string_view kind, std::string_view path, uint8_t* output, size_t size) {
  if (!active || path != active->path_ || !output || size != 16 || !entropy ||
      (kind != "highlights" && kind != "bookmarks"))
    return false;
  std::optional<RenderLock> lock;
  if (!RenderLock::heldByCurrentTask()) lock.emplace();
  std::array<uint8_t, 16> id{};
  if (!entropy(id.data(), id.size(), entropyContext)) return false;
  id[6] = (id[6] & 15) | 64;
  id[8] = (id[8] & 63) | 128;
  const auto result =
      active->capture_.identity(kind == "highlights" ? IdentityKind::Highlight : IdentityKind::Bookmark, id);
  if (result != storage::JournalResult::Ok) return false;
  std::memcpy(output, id.data(), id.size());
  return true;
}
void Bridge::open(std::string_view path, uint16_t format) {
  if (nativeOpeningObserved) nativeOpeningObserved(path);
  if (capture_.id()) return;
  chapterCapture().begin(0, format);
  if (!prepare()) return;
  path_ = path;
  active = this;
  if (!pagesReady) pagesReady = pageHistory.recover() == storage::JournalResult::Ok;
  pageBegin_ = pagesReady ? pageHistory.count() : 0;
  auto prepared =
      makeUniqueNoThrow<PreparedCapture>(storage::ScopeView{selectedServer.data(), selectedAccount.data()}, path);
  OpenCapture opened;
  const bool bound = prepared && prepared->load(opened) && opened.format == format;
  const auto result = bound ? capture_.open(path, format, opened.binding) : capture_.open(path, format);
  chapterCapture().begin(capture_.id(), format);
  if (result != storage::JournalResult::Ok) LOG_ERR("BSC", "Local book capture unavailable: %u", unsigned(result));
}
namespace {
uint64_t pageEpoch(const ReadingStatsDateTime& local, uint8_t offset) {
  if (!local.isValid() || offset > 104) return 0;
  const int64_t epoch = 946684800LL + int64_t(readingStatsDayIndex(local.date)) * 86400 + local.hour * 3600 +
                        local.minute * 60 + local.second - (int(offset) - 48) * 900;
  return epoch >= 946684800LL ? uint64_t(epoch) : 0;
}
}  // namespace
void Bridge::startPage(const ReadingStatsDateTime& local, uint8_t offset, uint32_t spine, uint32_t page, uint32_t pages,
                       uint32_t fraction, uint32_t scale) {
  pageOffset_ = offset;
  pages_.start({capture_.id(), pageEpoch(local, offset), 0, 0, spine, page, pages, 0, fraction, scale, 0});
}
void Bridge::acceptPage(const ReadingStatsDateTime& end, uint8_t offset, uint32_t seconds) {
  pages_.accept(offset == pageOffset_ ? pageEpoch(end, offset) : 0, seconds);
}
void Bridge::observeSession(const ReadingSessionJournal::Record& record) {
  if (!capture_.id()) return;
  // Native finalization may release its own stats lock before calling us.
  // Borrow the record only while paint and its deferred native interval are excluded.
  std::optional<RenderLock> lock;
  if (!RenderLock::heldByCurrentTask()) lock.emplace();
  SessionObservation observation;
  memcpy(observation.id.data(), record.id, 32);
  memcpy(observation.document.data(), record.document, 32);
  observation.startedAt = record.startedAt;
  observation.endedAt = record.endedAt;
  observation.seconds = record.seconds;
  observation.utcOffsetMinutes = record.utcOffsetMinutes;
  capture_.session(observation);
}
void Bridge::observe(Sample sample, const std::string& cache, bool closed, bool refreshNative) {
  // Most loops do no work. Read raw slots only when live page/stats change or
  // closing, after the caller has excluded paint with RenderLock.
  if (pages_.hasWork()) {
    if (!pagesReady) pagesReady = pageHistory.recover() == storage::JournalResult::Ok;
    if (pagesReady && pages_.flush(pageHistory) != storage::JournalResult::Ok)
      LOG_ERR("BSC", "Page history pending; native saves continue independently");
  }
  if (!capture_.id()) return;
  sample.pageBegin = pageBegin_;
  sample.pageEnd = pagesReady ? pageHistory.count() : pageBegin_;
  sample.observedAt = capture_.lastSample().observedAt;
  sample.openingTotalSeconds = capture_.lastSample().openingTotalSeconds;
  sample.openingCounter = capture_.lastSample().openingCounter;
  sample.rawProgress = capture_.lastSample().rawProgress;
  sample.primaryBytes = capture_.lastSample().primaryBytes;
  sample.backupBytes = capture_.lastSample().backupBytes;
  const bool captureClosed = closed && !pages_.hasWork();
  if (!refreshNative && capture_.unchanged(sample, captureClosed)) return;
  // Time annotates an existing native change; it must never cause another
  // capture write just because the foreground loop advanced by one second.
  sample.observedAt = 0;
  if (trustedtime::clockStatus() != trustedtime::ClockSource::Unknown) {
    const auto now = std::time(nullptr);
    if (now > 0) sample.observedAt = uint64_t(now);
  }
  for (unsigned slot = 0; slot < 2; ++slot) {
    char path[128];
    const auto n = snprintf(path, sizeof(path), "%s/progress.bin%s", cache.c_str(), slot ? ".bak" : "");
    if (n < 0 || static_cast<size_t>(n) >= sizeof(path)) {
      LOG_ERR("BSC", "Native progress path exceeds capture bound");
      return;
    }
    auto file = Storage.open(path, O_RDONLY);
    uint8_t length = 0;
    if (file && file.fileSize() <= 20) {
      const auto n = file.fileSize();
      if (file.read(sample.rawProgress.data() + slot * 20, n) == static_cast<int>(n)) length = n;
    }
    file.close();
    if (slot)
      sample.backupBytes = length;
    else
      sample.primaryBytes = length;
  }
  capture_.update(sample, captureClosed);
}
storage::JournalResult Bridge::artifact(std::string_view kind, std::string_view book, const char* path, bool deleted) {
  if (!prepare()) return storage::JournalResult::RecoveryRequired;
  Capture capture(journal);
  return capture.artifact(kind, book, path, deleted);
}

}  // namespace booksync::reader
