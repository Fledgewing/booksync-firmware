// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <memory>
#if defined(ARDUINO_ARCH_ESP32) && FREEINK_FB_PSRAM && !defined(SIMULATOR)
#include <Memory.h>
#endif

#include "booksync/interface/Queries.h"
namespace booksync {
using QueryFields = uint32_t;
enum class QueryField : uint8_t {
  Title,
  Author,
  Series,
  Tags,
  Status,
  WantToRead,
  Device,
  Pages,
  Rating,
  Added,
  Last,
  SeriesPosition,
  Match,
  Scope,
  SeriesIdentity
};
constexpr QueryFields queryField(QueryField field) { return 1u << unsigned(field); }
constexpr QueryFields QueryAllFields = (1u << 15) - 1;
struct QueryRecord {
  BookRow book{};
  uint32_t lengthPages = 0;  // Bibliographic length, independent of native rendered pages.
  std::array<std::array<char, 96>, 8> authors{}, series{}, tags{};
  std::array<std::array<char, 64>, 8> scopes{}, seriesKeys{};
  std::array<double, 8> seriesPositions{};
  std::array<uint32_t, 8> seriesRanks{};
  std::array<bool, 8> seriesPositionsKnown{};
  std::array<char, 40> added{}, last{};
  uint8_t authorCount = 0, seriesCount = 0, tagCount = 0, scopeCount = 0;
  QueryShow status = QueryShow::Unknown;
  QueryTruth onDevice = QueryTruth::Unknown;
  double rating = 0, seriesPosition = 0, match = 0;
  bool wantToRead = false, pagesKnown = false, ratingKnown = false, seriesPositionKnown = false, matchKnown = false;
  void clear() {
    book = {};
    lengthPages = 0;
    authors.fill({});
    series.fill({});
    tags.fill({});
    scopes.fill({});
    seriesKeys.fill({});
    seriesPositions.fill(0);
    seriesRanks.fill(0);
    seriesPositionsKnown.fill(false);
    added.fill(0);
    last.fill(0);
    authorCount = seriesCount = tagCount = scopeCount = 0;
    status = QueryShow::Unknown;
    onDevice = QueryTruth::Unknown;
    rating = seriesPosition = match = 0;
    wantToRead = pagesKnown = ratingKnown = seriesPositionKnown = matchKnown = false;
  }
};
struct QueryState {
  Provenance provenance{};
  uint32_t count = 0;
  QueryFields fields = 0;  // A set bit promises COMPLETE metadata, including secondary memberships.
  bool ready = false;
  bool primarySeries = false;  // Only explicit primary-series browsing may use this incomplete evidence.
};
// state() is a cheap in-memory snapshot; read() is worker-only I/O.
// Final validity is separate from a row's predicate match; a failed semantic
// check must never become a reusable partial selection on the next page.
constexpr uint8_t QueryPlanValidity = 255;
using QueryPlanTest = bool (*)(void*, uint8_t);
struct QuerySource {
  void* context = nullptr;
  QueryState (*state)(void*) = nullptr;
  bool (*read)(void*, BookKey, QueryRecord&) = nullptr;
  bool (*lease)(void*, bool) = nullptr;  // Scoped to one serialized worker tick.
  Availability (*group)(void*, QueryGroup, uint32_t, QueryEntry&, QueryRecord&, uint32_t&) = nullptr;
  const QueryResult* (*plan)(void*, const QueryRequest&, QueryRecord&, void*, QueryPlanTest) = nullptr;
};
// Worker-only, externally serialized with generation/capture writers. No I/O in
// copyResult. Fixed query workspace; source/HAL handle lifetimes remain external.
// Sorting uses bounded
// repeated passes; each tick reads at most Batch records, including deep paging.
class Queries {
 public:
  static constexpr uint16_t Batch = 16;
  explicit Queries(QuerySource source) : source_(source) {}
  bool start(const QueryRequest& request);
  // Reuse the existing worker request storage, avoiding a multi-KiB stack copy.
  bool startSavedScope(const QueryRequest& request, const std::array<char, 64>& scope) {
    request_ = request;
    request_.scope = scope;
    return start(request_);
  }
  bool tick(uint16_t allowance = Batch);
  void cancel();
  void invalidate() { finish(Availability::Unavailable); }
  bool busy() const { return busy_; }
  uint16_t lastWork() const { return lastWork_; }
  // Reuse the worker's own request storage for the next request: fill it in
  // place, then start(stagedRequest()). No multi-KiB stack or heap copy.
  QueryRequest& stagedRequest() { return request_; }
  // Any page with QueryResultInfo plus `entries` (QueryResult, CompactQueryResult).
  // A settled selection larger than the page is reported Unavailable.
  template <class Result>
  void copyResult(Result& result) const {
    if (busy_) {
      result.clear();
      result.provenance = state_.provenance;
      result.requestId = request_.requestId;
      result.pending = true;
    } else {
      result.clear();
      result_.copyTo(result);
      if (result.count > result.entries.size()) {
        result.clear();
        result.availability = Availability::Unavailable;
        return;
      }
      for (uint16_t i = 0; i < result.count; ++i) result.entries[i] = selected_[i].value;
      if (result.availability == Availability::Ready) {
        const auto now = source_.state(source_.context);
        if (!now.ready || now.provenance != result.provenance || now.fields != state_.fields ||
            now.count != state_.count) {
          result.clear();
          result.requestId = request_.requestId;
          result.availability = Availability::Unavailable;
        }
      }
    }
  }

 private:
  struct Ranked {
    QueryEntry value{};
    std::array<char, 96> order{};
    double number = 0;
    uint32_t sourceRank = 0;
    bool known = true;
  };
  // Published rows already live in selected_ until the next request. Keep only
  // their settlement metadata here, rather than another maximum-sized page.
  struct Publication {
    Provenance provenance{};
    uint64_t publication = 0, requestId = 0;
    uint32_t matchedBooks = 0, optionTotal = 0, bytes = 0;
    uint16_t count = 0;
    Availability availability = Availability::NotSaved;
    std::array<uint32_t, 9> statuses{};
    std::array<uint32_t, 3> deviceCounts{};
    bool statusCountsKnown = false, deviceCountsKnown = false;
    bool hasMore = false, membershipComplete = true;
    void clear() { *this = {}; }
    void copyTo(QueryResultInfo& result) const {
      result.provenance = provenance;
      result.publication = publication;
      result.requestId = requestId;
      result.matchedBooks = matchedBooks;
      result.optionTotal = optionTotal;
      result.bytes = bytes;
      result.count = count;
      result.availability = availability;
      result.statuses = statuses;
      result.deviceCounts = deviceCounts;
      result.statusCountsKnown = statusCountsKnown;
      result.deviceCountsKnown = deviceCountsKnown;
      result.hasMore = hasMore;
      result.membershipComplete = membershipComplete;
    }
  };
  QuerySource source_{};
  QueryState state_{};
  QueryRequest request_{};
  Publication result_{};
  QueryRecord row_{};
  // Ranked rows scale with the admitted page, not the maximum public result.
  std::unique_ptr<Ranked[]> selected_;
  uint16_t selectedCapacity_ = 0;
  Ranked candidate_{}, cursor_{};
  std::array<char, 96> labelCursor_{}, nextLabel_{};
  uint32_t labelBooks_ = 0;
  uint8_t scalarOption_ = 0;
  bool labelFound_ = false, discovering_ = true;
  uint32_t ordinal_ = 0, skipped_ = 0;
  uint16_t selectedCount_ = 0, lastWork_ = 0;
  bool busy_ = false, cursorSet_ = false, firstPass_ = true, extra_ = false;
  bool direct_ = false, directGroups_ = false, planInvalid_ = false;
  uint32_t groupTotal_ = 0;
  inline static uint64_t publication_ = 0;
  QueryFields required() const;
  bool matches(bool omitFacet = false) const;
  bool inScope() const;
  bool facetOptionMatches(uint8_t) const;
  bool facetOptionSelected(uint8_t) const;
  void seedLabel();
  void advanceLabel();
  bool validRow() const;
  void clearCandidate();
  void rank();
  int compare(const Ranked&, const Ranked&) const;
  void insert();
  void projectLabels();
  void finishPass();
  bool tickLeased(uint16_t allowance);
  bool tryPlan();
  void finish(Availability);
  void publishResult(Availability);
};
static_assert(sizeof(Queries) <= 32 * 1024);
}  // namespace booksync

#include "booksync/storage/ProjectionStore.h"
namespace booksync {
// The persisted source cannot prove complete secondary-series/tag/status
// metadata. It advertises only fields actually present; Queries rejects other
// predicates before scanning, including search which needs complete series.
class ProgressView;
class QueryDirectory;
class StoredQuerySource {
 public:
  explicit StoredQuerySource(storage::Index& index) : index_(index) {}
  explicit StoredQuerySource(storage::ProjectionStore& store) : index_(store.index()), catalog_(&store) {}
  void progressView(ProgressView* view, storage::ScopeView scope = {}) {
    progress_ = view;
    progressScope_ = scope;
  }
  void directory(QueryDirectory* directory) { directory_ = directory; }
  QuerySource source() { return {this, state, read, lease, group, plan}; }

 private:
  QueryDirectory* directory_ = nullptr;
  ProgressView* progress_ = nullptr;
  storage::ScopeView progressScope_{};
  storage::Index& index_;
  storage::ProjectionStore* catalog_ = nullptr;
  // Local-only queries never decode a remote catalog row. One fallible remote
  // owner is reused across the entire scan, never allocated per record.
#if defined(ARDUINO_ARCH_ESP32) && FREEINK_FB_PSRAM && !defined(SIMULATOR)
  HeapObject<CatalogMetadata> catalogRow_;
#else
  std::unique_ptr<CatalogMetadata> catalogRow_;
#endif
  storage::IndexRecord localRecord_{};
  static QueryState state(void*);
  static bool read(void*, BookKey, QueryRecord&);
  static bool lease(void*, bool);
  static const QueryResult* plan(void*, const QueryRequest&, QueryRecord&, void*, QueryPlanTest);
  static Availability group(void*, QueryGroup, uint32_t, QueryEntry&, QueryRecord&, uint32_t&);
};
static_assert(sizeof(StoredQuerySource) <= 16 * 1024);
}  // namespace booksync
