// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <memory>
#if defined(ARDUINO_ARCH_ESP32) && FREEINK_FB_PSRAM && !defined(SIMULATOR)
#include <Memory.h>
#endif

#include "HistorySource.h"
#include "booksync/interface/PersonalWidgets.h"
#include "booksync/storage/Index.h"
#include "widgets/BookList.h"
#include "widgets/Collections.h"
namespace booksync {
struct PersonalCard;
enum class Invalidation { Files, Capture, Generation, Account };
// Worker materializes one visible window; renderer gets only a copied value.
// Caller excludes rendering during mutation (the existing RenderLock contract).
class ProgressView;
class ReadModel {
 public:
  explicit ReadModel(storage::Index& index) : index_(index), lifetime_(++nextLifetime_) {}
  void progressView(ProgressView* view, storage::ScopeView scope) {
    progress_ = view;
    progressScope_ = scope;
  }
  bool materialize(WindowRequest request);
  // Worker-owned capacity snapshot. Three scalars extend the existing Home
  // workspace by at most 24 bytes; no allocation or storage call during paint.
  void setLocalStorage(uint64_t total, uint64_t used) {
    storageKnown_ = total && used <= total;
    storageTotal_ = storageKnown_ ? total : 0;
    storageFree_ = storageKnown_ ? total - used : 0;
  }
  void setContinue(const BookRow& row, bool available, const PersonalCard* resolved = nullptr,
                   std::string_view path = {});
  void copyWindow(LibraryWindow& out) const { out = window_; }
  const LibraryWindow& windowValue() const { return window_; }
  void setBookListScratch(BookListProjection* scratch) { bookListScratch_ = scratch; }
  void setLibraryWidgetSource(const LibraryWidgetInput* input, ReadingScope scope) {
    libraryInput_ = input;
    collectionScope_ = scope;
  }
  void setListsWidgetSource(ListsWidgetSource source, ReadingScope scope) {
    listsSource_ = source;
    collectionScope_ = scope;
  }
  bool savedListScope(ListKey key, std::array<char, 64>& out) const {
    out.fill(0);
    if (!listsSource_.peek || !listsSource_.membership) return false;
    const auto meta = listsSource_.peek(listsSource_.context);
    const auto indexed = index_.provenance();
    if (!index_.ready() || meta.provenance.owner != indexed.owner ||
        meta.provenance.accountEpoch != indexed.accountEpoch)
      return false;
    if (meta.state != PersonalState::Ready || key.provenance != meta.provenance ||
        (meta.provenance.owner &&
         (meta.provenance.owner != collectionScope_.owner || meta.provenance.accountEpoch != collectionScope_.epoch)))
      return false;
    if (!listsSource_.membership(listsSource_.context, key, out) || !out[0] || out.back() ||
        !(listsSource_.peek(listsSource_.context) == meta)) {
      out.fill(0);
      return false;
    }
    return true;
  }
  bool materializeSavedLists(SavedListsRequest request, SavedListsPage& out) {
    const bool result = projectSavedListsPage(listsSource_, collectionScope_, request, out);
    publishChanged();
    out.publication = sequence_;
    return result;
  }
  // Borrowed frozen selection, retired before its owner is released. Only the
  // normalized source owner supplies membership/order/year and saved age.
  void setBookListSource(BookListSource source, ReadingScope scope, uint16_t year) {
    bookListSource_ = source;
    bookListScope_ = scope;
    bookListYear_ = year;
  }
  void setPersonalWidgetSources(const PersonalWidgetValues* discover, const PersonalWidgetValues* recommended,
                                ReadingScope scope, BookListSource discoverList = {}) {
    discoverListSource_ = discoverList;
    discoverInput_ = discover;
    recommendedInput_ = recommended;
    personalScope_ = scope;
  }
  bool materializeBatch(const WindowBatchRequest& batch);
  static bool accepts(const WindowBatchRequest& batch);
  Availability availability() const { return window_.availability; }
  LibraryWindow window() const { return window_; }
  void invalidate(Invalidation reason);
  // Query snapshots share the Library subscription, without making book windows stale.
  void notifyQueryPublication() { publishChanged(); }
  bool beginHistory(HistorySource source);
  bool historyTick(uint16_t allowance = HistoryBatch);
  bool historyBusy() const { return historyBusy_; }
  uint16_t lastHistoryWork() const { return lastHistoryWork_; }
  static constexpr uint16_t HistoryBatch = 256;
  Subscription subscribe() const { return {sequence_, lifetime_, true}; }
  bool changed(Subscription& value) const {
    if (!value.live || value.lifetime != lifetime_ || value.sequence == sequence_) return false;
    value.sequence = sequence_;
    return true;
  }
  void retire(Subscription& value) const { value.live = false; }

 private:
  uint64_t storageTotal_ = 0, storageFree_ = 0;
  bool storageKnown_ = false;
  ProgressView* progress_ = nullptr;
  storage::ScopeView progressScope_{};
  storage::Index& index_;
  LibraryWindow window_{};
  BookRow continue_{};
  std::string_view continuePath_;
  const LibraryWidgetInput* libraryInput_ = nullptr;  // Borrowed frozen F39 source, retired with account.
  ListsWidgetSource listsSource_{};
  ReadingScope collectionScope_{};
  BookListProjection* bookListScratch_ = nullptr;  // Optional X4 worker lifetime, owned by facade.
  BookListSource bookListSource_{};
  ReadingScope bookListScope_{};
  uint16_t bookListYear_ = 0;
  bool materializeList(WindowSpan&);
  bool materializePersonal(WindowSpan&);
  BookListSource discoverListSource_{};
  const PersonalWidgetValues* discoverInput_ = nullptr;
  const PersonalWidgetValues* recommendedInput_ = nullptr;
  ReadingScope personalScope_{};
  bool continueAvailable_ = false, continueProgressResolved_ = false;
  inline static uint64_t nextPublication_ = 0;
  void publishChanged() {
    sequence_ = ++nextPublication_;
    window_.publication = sequence_;
  }
  inline static uint64_t nextLifetime_ = 0;  // Main-loop serialized; never reset with Home.
  // Zero means no publication; the first global publication must notify subscribers.
  uint64_t sequence_ = 0, lifetime_ = 0;
  struct ReadingValue {
    uint64_t hash = 0, revision = 0, at = 0;
    uint32_t page = 0, pages = 0, seconds = 0;
    bool known = false, statsKnown = false;
  };
  struct HistoryWorkspace {
    std::array<ReadingValue, LibraryRows> reading{};
    storage::IndexRecord record{};
    ReadingVisit visit{};
  };
  // One fallible, reused workspace only for a native history walk. Empty
  // saved Home projections retain no scan/path/history codec buffers.
#if defined(ARDUINO_ARCH_ESP32) && FREEINK_FB_PSRAM && !defined(SIMULATOR)
  HeapObject<HistoryWorkspace> historyScratch_;
#else
  std::unique_ptr<HistoryWorkspace> historyScratch_;
#endif
  HistorySource history_{};
  Provenance historyProvenance_{};
  uint64_t historyRevision_ = 0;
  uint16_t lastHistoryWork_ = 0;
  bool historyBusy_ = false, historyEnded_ = false;
};
}  // namespace booksync
