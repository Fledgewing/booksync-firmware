// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <Memory.h>

#include "Queries.h"
namespace booksync {
// Optional S3/native catalog projection. The C3 continues using its bounded,
// already-indexed BookList providers. No credentials or transfer inventory live here.
class QueryDirectory {
 public:
  static constexpr uint32_t MaximumBooks = 12000;
  explicit QueryDirectory(storage::ProjectionStore&);
  ~QueryDirectory();
  bool tick();
  bool ready() const { return complete_ && published_ && provenance_ == store_.index().provenance(); }
  bool failed() const { return failed_; }
  bool busy() const;
  uint32_t done() const { return done_; }
  uint32_t total() const { return store_.index().count(); }
  bool nativeCountKnown() const { return nativeCountKnown_ && ready(); }
  uint32_t nativeBooks() const { return nativeBooks_; }
  uint32_t lastSliceMs() const { return lastSliceMs_; }
  using Test =
      bool (*)(void*, uint8_t);  // 0=matches, 1=omit facet, 2+option=option match, 64+option=selected, 255=valid plan.
  QueryResult* plan(const QueryRequest&, QueryRecord&, void*, Test);
  uint32_t fullPlans() const { return fullPlans_; }  // Gather+sort passes; memo hits do not count.

 private:
  struct Row {
    uint32_t title = 0, series = 0, seriesKey = 0, added = 0, last = 0;
    std::array<uint32_t, 8> authors{};
    uint8_t authorCount = 0;
    CatalogReading reading = CatalogReading::Unknown;
    bool truncated = false, hasLocalPath = false;
  };
  struct Entry {
    uint32_t ordinal = 0, label = 0, key = 0, books = 0;
    uint8_t option = 0;
    bool missing = false, selected = false;
  };
  QueryKind sortKind_ = QueryKind::Books;
  QueryFacet sortField_ = QueryFacet::Author;
  QuerySort sortMode_ = QuerySort::Order;
  QueryGroup sortGroup_ = QueryGroup::None;
  bool sortDescending_ = false, sortPresence_ = false, sortGroupPrefix_ = false;
  uint16_t sortPrefixSkip_ = 0;
  const char* sortText(const Row&) const;
  void prepareSortPrefixes(uint32_t);
  struct Scratch;
  struct Order;
  // Plain Authors/Series lists depend only on this directory's rows, which are
  // fixed for its lifetime. Keep their sorted groups so a reopen skips the
  // full gather and sort (the stored browse files are no longer built).
  struct GroupMemo {
    HeapByteBuffer entries;
    QueryResultInfo info{};
    uint32_t length = 0;
    QuerySort sort = QuerySort::Order;
    bool descending = false, ready = false;
  };
  std::array<GroupMemo, 2> groupMemos_{};
  uint32_t fullPlans_ = 0;
  GroupMemo* groupMemo(const QueryRequest&);
  storage::ProjectionStore& store_;
  HeapByteBuffer rows_, strings_, entries_;
#if defined(ARDUINO_ARCH_ESP32) && FREEINK_FB_PSRAM && !defined(SIMULATOR)
  HeapObject<Scratch> scratch_;
#else
  std::unique_ptr<Scratch> scratch_;
#endif
  Provenance provenance_{};
  uint32_t done_ = 0, used_ = 1, stringCapacity_ = 0, authorEntries_ = 0, nativeBooks_ = 0;
  bool complete_ = false, published_ = false, failed_ = false, nativeRows_ = false, nativeCountKnown_ = false;
  Row& row(uint32_t n) { return reinterpret_cast<Row*>(rows_.get())[n]; }
  const Row& row(uint32_t n) const { return reinterpret_cast<const Row*>(rows_.get())[n]; }
  const char* text(uint32_t at) const { return reinterpret_cast<const char*>(strings_.get()) + at; }
  uint32_t save(const char*, size_t);
  bool collect(uint32_t, const CatalogMetadata&, const storage::IndexRecord&);
  bool workTick();
  uint32_t sliceCount_ = 0, maxSliceMs_ = 0, lastSliceMs_ = 0, reportedDone_ = 0;
  bool reportedReady_ = false, reportedPersistence_ = false, restored_ = false, planDisabled_ = false;
  bool prepareCache();
  bool transferCache(bool write);
  bool validateCache();
  void finishBuild();
  void decode(uint32_t, QueryRecord&) const;
  uint32_t gather(const QueryRequest&, QueryRecord&, void*, Test);
  void sortSelection(const QueryRequest&, uint32_t&);
  const char* selectionLabel(const Entry&) const;
  __attribute__((noinline)) bool before(const Entry&, const Entry&) const;
  QueryResult* page(const QueryRequest&, QueryRecord&, void*, Test, uint32_t);
  static bool collectRow(void*, uint32_t, const CatalogMetadata&, const storage::IndexRecord&);
};
}  // namespace booksync
