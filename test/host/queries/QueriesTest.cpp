// SPDX-License-Identifier: GPL-3.0-or-later
#include <Logging.h>
#include <gtest/gtest.h>

#include <cstring>
#include <new>

#include "booksync/services/Queries.h"
#include "booksync/services/QueryDirectory.h"
#include "booksync/storage/BrowseIndex.h"
#include "booksync/storage/ProjectionStore.h"
namespace {
bool denyQueryArrays = false;
size_t deniedObjectBytes = 0;
struct AllocationFaultReset {
  ~AllocationFaultReset() {
    denyQueryArrays = false;
    deniedObjectBytes = 0;
  }
};
}  // namespace
void* operator new[](size_t bytes, const std::nothrow_t&) noexcept {
  return denyQueryArrays ? nullptr : ::operator new[](bytes);
}
void* operator new(size_t bytes, const std::nothrow_t&) noexcept {
  return deniedObjectBytes && deniedObjectBytes == bytes ? nullptr : ::operator new(bytes);
}
using namespace booksync;
namespace {
struct QueryFixture : testing::Test {
  QueryRecord record{};
  QueryResult result{};
  QueryRequest request{};
  uint32_t generation = 1, books = 80, reads = 0;
  QueryFields fields = QueryAllFields;
  bool leased = false, failLeaseClose = false;
  unsigned leaseBegins = 0, leaseEnds = 0;
  bool fail = false, missingAuthors = false, primarySeries = false, missingPrimarySeries = false;
  QuerySource source() {
    return {this,
            [](void* p) {
              auto& f = *static_cast<QueryFixture*>(p);
              return QueryState{{f.generation, 1, 7, 0}, f.books, f.fields, true, f.primarySeries};
            },
            [](void* p, BookKey key, QueryRecord& row) {
              auto& f = *static_cast<QueryFixture*>(p);
              EXPECT_TRUE(f.leased);
              ++f.reads;
              if (f.fail) return false;
              row = {};
              row.book.key = key;
              std::snprintf(row.book.title.data(), row.book.title.size(), "Book %03u", key.ordinal);
              std::strcpy(row.authors[0].data(), key.ordinal % 2 ? "Writer B" : "Writer A");
              row.authorCount = f.missingAuthors && key.ordinal % 3 == 0 ? 0 : 1;
              std::strcpy(row.series[0].data(), "Primary");
              std::strcpy(row.series[1].data(), "Secondary");
              row.seriesCount = f.missingPrimarySeries ? 0 : 2;
              std::strcpy(row.seriesKeys[0].data(), "series-primary");
              std::strcpy(row.seriesKeys[1].data(), "series-secondary");
              row.seriesPositions[1] = double(80 - key.ordinal) / 2;
              row.seriesPositionsKnown[1] = true;
              std::strcpy(row.tags[0].data(), "Saved");
              row.tagCount = 1;
              row.status = key.ordinal % 2 ? QueryShow::Rereading : QueryShow::Unread;
              row.onDevice = key.ordinal % 2 ? QueryTruth::No : QueryTruth::Yes;
              row.wantToRead = key.ordinal % 3 == 0;
              row.book.pages = 900;  // Native rendered pages intentionally differ from bibliographic length.
              row.lengthPages = 100 + key.ordinal;
              row.pagesKnown = row.ratingKnown = true;
              row.rating = 4;
              std::strcpy(row.added.data(), "2026-11-01");
              std::strcpy(row.scopes[0].data(), key.ordinal % 2 ? "scope-b" : "scope-a");
              row.scopeCount = 1;
              return true;
            },
            [](void* p, bool enabled) {
              auto& f = *static_cast<QueryFixture*>(p);
              EXPECT_NE(f.leased, enabled);
              f.leased = enabled;
              if (enabled)
                ++f.leaseBegins;
              else
                ++f.leaseEnds;
              return enabled || !f.failLeaseClose;
            }};
  }
  Queries query{source()};
  void run() {
    ASSERT_TRUE(query.start(request));
    unsigned ticks = 0;
    while (query.busy()) {
      query.tick();
      EXPECT_LE(query.lastWork(), Queries::Batch);
      ASSERT_LT(++ticks, 100000u);
    }
    query.copyResult(result);
  }
};
TEST_F(QueryFixture, ReadLeaseRetiresAtEveryTickIncludingErrorAndInvalidation) {
  request.limit = 5;
  ASSERT_TRUE(query.start(request));
  query.tick();
  EXPECT_FALSE(leased);
  EXPECT_EQ(leaseBegins, 1u);
  EXPECT_EQ(leaseEnds, 1u);
  fail = true;
  query.tick();
  EXPECT_FALSE(leased);
  EXPECT_FALSE(query.busy());
  EXPECT_EQ(leaseBegins, leaseEnds);
  fail = false;
  ASSERT_TRUE(query.start(request));
  ++generation;
  query.tick();
  EXPECT_FALSE(leased);
  EXPECT_FALSE(query.busy());
  EXPECT_EQ(leaseBegins, leaseEnds);
}
TEST_F(QueryFixture, FailedLeaseCloseCannotPublishAReadyPage) {
  request.includeCounts = false;
  request.limit = 5;
  failLeaseClose = true;
  run();
  EXPECT_FALSE(leased);
  EXPECT_EQ(result.availability, Availability::Unavailable);
  EXPECT_EQ(result.count, 0u);
}
TEST_F(QueryFixture, PlainBrowseReadsOnlyItsPageAtAnyCatalogDepth) {
  books = 10020;
  request.includeCounts = false;
  request.limit = 5;
  for (bool descending : {false, true}) {
    request.filter.descending = descending;
    for (uint32_t offset : {0u, 5u, 10015u, 10020u, UINT32_MAX}) {
      request.offset = offset;
      reads = 0;
      run();
      const auto count = offset < books ? std::min(5u, books - offset) : 0u;
      ASSERT_EQ(result.availability, Availability::Ready);
      ASSERT_EQ(result.count, count);
      EXPECT_EQ(reads, count);
      EXPECT_EQ(result.matchedBooks, books);
      EXPECT_EQ(result.hasMore, offset < books && books - offset > count);
      EXPECT_FALSE(result.statusCountsKnown);
      EXPECT_FALSE(result.deviceCountsKnown);
      for (unsigned n = 0; n < count; ++n)
        EXPECT_EQ(result.entries[n].book.key.ordinal, descending ? books - 1 - offset - n : offset + n);
    }
  }
}
TEST_F(QueryFixture, BrowseWithoutFacetCountsStillEvaluatesPredicatesBeforePaging) {
  request.includeCounts = false;
  request.limit = 5;
  request.offset = 5;
  request.filter.where = QueryWhere::OnDevice;
  run();
  EXPECT_EQ(result.matchedBooks, 40u);
  ASSERT_EQ(result.count, 5u);
  for (unsigned n = 0; n < 5; ++n) EXPECT_EQ(result.entries[n].book.key.ordinal, 10 + n * 2);
  EXPECT_GT(reads, 5u);
}
TEST_F(QueryFixture, PageSizedRankingHandlesGrowthFailureWithoutReducingFullCapacity) {
  static_assert(sizeof(Queries) < 24 * 1024);
  static_assert(sizeof(StoredQuerySource) < 2048);
  AllocationFaultReset reset;
  request.limit = 3;
  run();
  ASSERT_EQ(result.count, 3u);
  denyQueryArrays = true;
  ASSERT_TRUE(query.start(request));  // Same-sized pages reuse the admitted allocation.
  query.cancel();
  request.limit = LibraryRows;
  EXPECT_FALSE(query.start(request));
  query.copyResult(result);
  EXPECT_EQ(result.availability, Availability::Unavailable);
  EXPECT_EQ(result.count, 0u);
  denyQueryArrays = false;
  run();
  EXPECT_EQ(result.count, LibraryRows);
}
TEST_F(QueryFixture, SettledPageCopiesWithoutRetainingAnotherMaximumPage) {
  // C3 must restore its framebuffer alongside a small Home query. Keeping a
  // second 24-row result in the engine needlessly consumes nearly 10 KiB.
  EXPECT_LT(sizeof(Queries), 9u * 1024u);
  request.limit = 3;
  request.requestId = 123;
  run();
  ASSERT_EQ(result.availability, Availability::Ready);
  ASSERT_EQ(result.count, 3u);
  const auto publication = result.publication;
  const auto first = result.entries[0].book.key;
  AllocationFaultReset reset;
  denyQueryArrays = true;
  result.clear();  // Caller storage is independent of the settled engine.
  result.count = LibraryRows;
  std::strcpy(result.entries.back().book.title.data(), "stale caller row");
  query.copyResult(result);
  EXPECT_EQ(result.publication, publication);
  EXPECT_EQ(result.requestId, 123u);
  EXPECT_EQ(result.bytes, sizeof(QueryResult));
  EXPECT_EQ(result.count, 3u);
  EXPECT_EQ(result.entries[0].book.key, first);
  EXPECT_EQ(result.entries.back().book.title[0], '\0');
  EXPECT_EQ(result.matchedBooks, books);
  EXPECT_TRUE(result.statusCountsKnown);
  EXPECT_TRUE(result.deviceCountsKnown);
  EXPECT_EQ(result.statuses[unsigned(QueryShow::Unread)], books / 2);
  EXPECT_EQ(result.deviceCounts[unsigned(QueryTruth::Yes)], books / 2);
  EXPECT_TRUE(result.hasMore);
  EXPECT_TRUE(result.membershipComplete);
  EXPECT_FALSE(result.pending);
  EXPECT_FALSE(query.tick());
  query.copyResult(result);
  EXPECT_EQ(result.publication, publication);
  EXPECT_EQ(result.entries[0].book.key, first);
}
TEST_F(QueryFixture, RestartAndCancellationRetireSettledRowsAndCounts) {
  request.limit = LibraryRows;
  run();
  ASSERT_EQ(result.count, LibraryRows);
  request.limit = 1;
  request.requestId = 456;
  ASSERT_TRUE(query.start(request));
  query.copyResult(result);
  EXPECT_TRUE(result.pending);
  EXPECT_EQ(result.requestId, 456u);
  EXPECT_EQ(result.count, 0u);
  EXPECT_EQ(result.entries[0].book.title[0], '\0');
  query.cancel();
  query.copyResult(result);
  EXPECT_EQ(result.availability, Availability::Unavailable);
  EXPECT_FALSE(result.pending);
  EXPECT_EQ(result.count, 0u);
  EXPECT_EQ(result.matchedBooks, 0u);
  EXPECT_FALSE(result.statusCountsKnown);
  EXPECT_FALSE(result.deviceCountsKnown);
  EXPECT_EQ(result.statuses[unsigned(QueryShow::Unread)], 0u);
  EXPECT_EQ(result.entries.back().book.title[0], '\0');
  run();
  EXPECT_EQ(result.availability, Availability::Ready);
  EXPECT_EQ(result.count, 1u);
  EXPECT_EQ(result.requestId, 456u);
}
TEST_F(QueryFixture, RealCatalogCountAndStorageBoundRemainQueryableWithBoundedTicks) {
  books = 10020;
  request.limit = 3;
  run();
  EXPECT_EQ(result.availability, Availability::Ready);
  EXPECT_EQ(result.matchedBooks, 10020u);
  EXPECT_EQ(result.count, 3);
  books = storage::Index::MaxBooks + 1;
  run();
  EXPECT_EQ(result.availability, Availability::Unsupported);
}
TEST(StoredQueryBudget, RemoteRowAllocationFailureIsExplicitAndRetryKeepsExactProjection) {
  AllocationFaultReset reset;
  card = {};
  storage::ProjectionStore store(7, 1, {"synthetic-server", "synthetic-account"});
  ASSERT_TRUE(store.begin());
  static CatalogRow row;
  row = {};
  strcpy(row.alias.data(), "7");
  strcpy(row.title.data(), "Synthetic");
  storage::IndexRecord record;
  record.title = row.title;
  ASSERT_TRUE(store.append(row, record));
  ASSERT_TRUE(store.commit());
  StoredQuerySource stored(store);
  const auto source = stored.source();
  QueryRecord output;
  deniedObjectBytes = sizeof(CatalogMetadata);
  EXPECT_FALSE(source.read(source.context, {store.index().provenance(), 0}, output));
  deniedObjectBytes = 0;
  ASSERT_TRUE(source.read(source.context, {store.index().provenance(), 0}, output));
  EXPECT_STREQ(output.book.title.data(), "Synthetic");
}
TEST_F(QueryFixture, SearchFiltersBeforePagingAndCountsWholeSelection) {
  std::strcpy(request.filter.text.data(), "BOOK writer");
  request.filter.where = QueryWhere::OnDevice;
  request.offset = 12;
  request.limit = 5;
  run();
  ASSERT_EQ(result.availability, Availability::Ready);
  EXPECT_EQ(result.matchedBooks, 40u);
  ASSERT_EQ(result.count, 5);
  EXPECT_EQ(result.entries[0].book.key.ordinal, 24u);
}
TEST_F(QueryFixture, SecondarySeriesAndScopedLists) {
  std::strcpy(request.filter.series.values[0].data(), "secondary");
  request.filter.series.count = 1;
  std::strcpy(request.scope.data(), "scope-b");
  run();
  ASSERT_EQ(result.availability, Availability::Ready);
  EXPECT_EQ(result.matchedBooks, 40u);
  request.filter.show = QueryShow::Reading;
  run();
  EXPECT_EQ(result.matchedBooks, 40u);
  request.filter.withoutSeries = true;
  run();
  EXPECT_EQ(result.matchedBooks, 0u);
}
TEST_F(QueryFixture, CountedFacetsCountEachBookOnceAndHonorScope) {
  request.kind = QueryKind::Facets;
  request.field = QueryFacet::Series;
  std::strcpy(request.scope.data(), "scope-a");
  run();
  ASSERT_EQ(result.availability, Availability::Ready);
  ASSERT_EQ(result.count, 2);
  EXPECT_STREQ(result.entries[1].label.data(), "Secondary");
  EXPECT_EQ(result.entries[1].books, 40u);
}
TEST_F(QueryFixture, GroupCountsNeedOnePassEvenWithEvictionAndEarlierPreviewReplacement) {
  books = 6;
  auto port = source();
  port.read = [](void* p, BookKey key, QueryRecord& row) {
    if (!static_cast<QueryFixture*>(p)->source().read(p, key, row)) return false;
    static constexpr const char* labels[] = {"C", "B", "A", "C", "B", "A"};
    std::strcpy(row.series[0].data(), labels[key.ordinal]);
    row.seriesPositions[0] = 10 - key.ordinal;
    row.seriesPositionsKnown[0] = true;
    return true;
  };
  Queries worker(port);
  request.kind = QueryKind::Groups;
  request.filter.group = QueryGroup::Series;
  request.limit = 1;
  for (uint32_t offset = 0; offset < 3; ++offset) {
    request.offset = offset;
    reads = 0;
    ASSERT_TRUE(worker.start(request));
    while (worker.busy()) worker.tick();
    worker.copyResult(result);
    ASSERT_EQ(result.availability, Availability::Ready);
    ASSERT_EQ(result.count, 1u);
    EXPECT_EQ(result.entries[0].label[0], 'A' + offset);
    EXPECT_EQ(result.entries[0].books, 2u);
    EXPECT_EQ(result.entries[0].book.key.ordinal, 5 - offset);
    EXPECT_EQ(result.matchedBooks, books);
    EXPECT_EQ(reads, books * (offset + 1));
  }
}
TEST_F(QueryFixture, GroupsUseFirstAuthorAndPrimarySeries) {
  request.kind = QueryKind::Groups;
  request.filter.group = QueryGroup::Author;
  run();
  ASSERT_EQ(result.count, 2);
  EXPECT_EQ(result.entries[0].books, 40u);
  request.filter.group = QueryGroup::Series;
  run();
  ASSERT_EQ(result.count, 1);
  EXPECT_STREQ(result.entries[0].label.data(), "Primary");
}
TEST_F(QueryFixture, MissingMetadataIsUnsupportedEvenForEmptyCatalog) {
  const auto errors = queryErrorLogs;
  fields &= ~queryField(QueryField::Series);
  books = 0;
  request.filter.series.count = 1;
  std::strcpy(request.filter.series.values[0].data(), "Secondary");
  run();
  EXPECT_EQ(result.availability, Availability::Unsupported);
  EXPECT_EQ(reads, 0u);
  EXPECT_EQ(result.count, 0);
  EXPECT_EQ(queryErrorLogs, errors);
}
TEST_F(QueryFixture, GenerationChangeAndReadFailureDiscardPartialResults) {
  ASSERT_TRUE(query.start(request));
  query.tick();
  ++generation;
  while (query.busy()) query.tick();
  query.copyResult(result);
  EXPECT_EQ(result.availability, Availability::Unavailable);
  EXPECT_EQ(result.count, 0);
  fail = true;
  run();
  EXPECT_EQ(result.availability, Availability::Unavailable);
}
TEST_F(QueryFixture, InvalidBudgetsAndUnsupportedSortNeverReturnPlausibleEmpty) {
  request.limit = LibraryRows + 1;
  EXPECT_FALSE(query.start(request));
  request.limit = 12;
  request.filter.sort = QuerySort::Match;
  fields &= ~queryField(QueryField::Match);
  run();
  EXPECT_EQ(result.availability, Availability::Unsupported);
}
TEST_F(QueryFixture, NumericRangesWantToReadAndStableDescendingPages) {
  request.filter.pages = {120, 140, true, true};
  request.filter.wantToRead = true;
  request.filter.sort = QuerySort::Title;
  request.filter.descending = true;
  request.limit = 3;
  run();
  ASSERT_EQ(result.count, 3);
  EXPECT_EQ(result.matchedBooks, 7u);
  EXPECT_EQ(result.entries[0].book.key.ordinal, 39u);
  request.offset = 3;
  run();
  EXPECT_EQ(result.entries[0].book.key.ordinal, 30u);
}
TEST_F(QueryFixture, UnicodePredicateReportsUnsupported) {
  std::strcpy(request.filter.text.data(), "\xc3\xa9");
  run();
  EXPECT_EQ(result.availability, Availability::Unsupported);
}
TEST_F(QueryFixture, TenThousandBooksStayBoundedAndCancelPublishesNoPartialPage) {
  books = 10000;
  run();
  EXPECT_EQ(result.matchedBooks, 10000u);
  EXPECT_EQ(result.count, 12);
  ASSERT_TRUE(query.start(request));
  query.tick();
  query.cancel();
  query.copyResult(result);
  EXPECT_EQ(result.availability, Availability::Unavailable);
  EXPECT_EQ(result.count, 0);
}
TEST_F(QueryFixture, FacetOmitsItsOwnSelectionAndKeepsZeroCountChoices) {
  request.kind = QueryKind::Facets;
  request.field = QueryFacet::Author;
  request.filter.authors.count = 1;
  std::strcpy(request.filter.authors.values[0].data(), "Missing writer");
  run();
  ASSERT_EQ(result.availability, Availability::Ready);
  EXPECT_EQ(result.matchedBooks, 0u);
  ASSERT_EQ(result.count, 3);
  EXPECT_EQ(result.entries[0].books, 40u);
  EXPECT_STREQ(result.entries[2].label.data(), "Missing writer");
  EXPECT_EQ(result.entries[2].books, 0u);
  EXPECT_TRUE(result.entries[2].selected);
}
TEST_F(QueryFixture, FacetPagingUsesNonzeroThenAlphabeticOrder) {
  request.kind = QueryKind::Facets;
  request.field = QueryFacet::Author;
  request.filter.authors.count = 1;
  std::strcpy(request.filter.authors.values[0].data(), "AAA missing");
  request.offset = 1;
  request.limit = 1;
  run();
  ASSERT_EQ(result.count, 1);
  EXPECT_STREQ(result.entries[0].label.data(), "Writer B");
  EXPECT_TRUE(result.hasMore);
  EXPECT_EQ(result.optionTotal, 3u);
  request.offset = 2;
  run();
  EXPECT_STREQ(result.entries[0].label.data(), "AAA missing");
  EXPECT_FALSE(result.hasMore);
}
TEST_F(QueryFixture, ScalarFacetsMirrorAndroidBuckets) {
  request.kind = QueryKind::Facets;
  request.field = QueryFacet::Length;
  request.filter.pages = {300, 400, true, true};
  run();
  ASSERT_EQ(result.count, 4);
  EXPECT_EQ(result.matchedBooks, 0u);
  EXPECT_EQ(result.entries[0].books, 80u);
  EXPECT_EQ(result.entries[1].books, 80u);
  EXPECT_EQ(result.entries[2].books, 0u);
  request.field = QueryFacet::Where;
  request.filter.pages = {};
  run();
  ASSERT_EQ(result.count, 3);
  EXPECT_EQ(result.entries[1].books, 40u);
  request.field = QueryFacet::Show;
  request.filter.show = QueryShow::Finished;
  run();
  ASSERT_EQ(result.count, 5);
  EXPECT_EQ(result.entries[0].books, 80u);
  EXPECT_EQ(result.entries[2].books, 40u);
  request.field = QueryFacet::Rating;
  request.filter.show = QueryShow::All;
  run();
  ASSERT_EQ(result.count, 4);
  EXPECT_EQ(result.entries[2].books, 80u);
  request.field = QueryFacet::Added;
  request.utcDay = 20784;
  run();
  EXPECT_EQ(result.count, 4);
}
TEST_F(QueryFixture, SnapshotNeverPublishesPartialCounts) {
  ASSERT_TRUE(query.start(request));
  query.tick();
  query.copyResult(result);
  EXPECT_EQ(result.availability, Availability::NotSaved);
  EXPECT_EQ(result.matchedBooks, 0u);
  EXPECT_EQ(result.count, 0);
}
TEST(StoredQueries, CommittedCatalogAndDeviceSnapshotsAdvertiseOnlyProvenMetadata) {
  card = {};
  storage::ProjectionStore store(7, 1, {"fixture-server", "fixture-account"});
  CatalogRow row{};
  storage::IndexRecord index{};
  std::strcpy(row.alias.data(), "book-key");
  std::strcpy(row.title.data(), "Saved title");
  std::strcpy(row.authors[0].data(), "Writer");
  row.authorCount = 1;
  index.title = row.title;
  ASSERT_TRUE(store.begin());
  ASSERT_TRUE(store.append(row, index));
  ASSERT_TRUE(store.commit());
  StoredQuerySource source(store);
  Queries query(source.source());
  QueryRequest request{};
  QueryResult result{};
  request.filter.authors.count = 1;
  std::strcpy(request.filter.authors.values[0].data(), "writer");
  ASSERT_TRUE(query.start(request));
  while (query.busy()) query.tick();
  query.copyResult(result);
  EXPECT_EQ(result.availability, Availability::Ready);
  EXPECT_EQ(result.matchedBooks, 1u);
  request.filter.series.count = 1;
  std::strcpy(request.filter.series.values[0].data(), "Secondary");
  ASSERT_TRUE(query.start(request));
  query.copyResult(result);
  EXPECT_EQ(result.availability, Availability::Unsupported);
  EXPECT_EQ(card.handles, 0);
}

TEST_F(QueryFixture, SecondarySeriesSortUsesContextualDecimalPositions) {
  std::strcpy(request.seriesKey.data(), "series-secondary");
  request.filter.sort = QuerySort::Series;
  request.limit = 3;
  run();
  ASSERT_EQ(result.availability, Availability::Ready);
  EXPECT_EQ(result.entries[0].book.key.ordinal, 79u);
  EXPECT_EQ(result.entries[1].book.key.ordinal, 78u);
}
TEST_F(QueryFixture, GroupPagesCountWholeGroups) {
  request.kind = QueryKind::Groups;
  request.filter.group = QueryGroup::Author;
  request.limit = 1;
  request.offset = 1;
  run();
  ASSERT_EQ(result.count, 1);
  EXPECT_STREQ(result.entries[0].label.data(), "Writer B");
  EXPECT_EQ(result.entries[0].books, 40u);
}
TEST_F(QueryFixture, CountsIncludeStatusesAndUnknownDeviceIsSeparate) {
  request.kind = QueryKind::Counts;
  run();
  EXPECT_EQ(result.matchedBooks, 80u);
  EXPECT_EQ(result.count, 0);
  EXPECT_TRUE(result.statusCountsKnown);
  EXPECT_EQ(result.statuses[unsigned(QueryShow::Rereading)], 40u);
  EXPECT_TRUE(result.deviceCountsKnown);
  EXPECT_EQ(result.deviceCounts[unsigned(QueryTruth::Yes)], 40u);
}

TEST_F(QueryFixture, EveryPageBoundaryHasCorrectCountAndMoreFlag) {
  for (unsigned limit : {1u, 5u, 12u, 24u})
    for (unsigned offset : {0u, 1u, 5u, 23u, 24u, 25u, 79u, 80u, 81u, 10000u}) {
      request.offset = offset;
      request.limit = limit;
      run();
      const auto expected = offset >= books ? 0u : std::min(limit, books - offset);
      ASSERT_EQ(result.availability, Availability::Ready);
      ASSERT_EQ(result.count, expected);
      EXPECT_EQ(result.hasMore, offset + expected < books);
      if (expected) EXPECT_EQ(result.entries[0].book.key.ordinal, offset);
    }
}
TEST_F(QueryFixture, PublishedResultRetiresOnCaptureOrAccountChange) {
  run();
  ASSERT_EQ(result.availability, Availability::Ready);
  ++generation;
  query.copyResult(result);
  EXPECT_EQ(result.availability, Availability::Unavailable);
  run();
  query.invalidate();
  query.copyResult(result);
  EXPECT_EQ(result.count, 0);
}
TEST_F(QueryFixture, ScalarFacetSelectionsUseExactAndroidRanges) {
  request.kind = QueryKind::Facets;
  request.field = QueryFacet::Rating;
  request.filter.rating = {4, 0, true, false};
  run();
  ASSERT_EQ(result.count, 4);
  EXPECT_TRUE(result.entries[2].selected);
  EXPECT_FALSE(result.entries[1].selected);
  request.field = QueryFacet::Added;
  request.filter.rating = {};
  request.utcDay = 20784;
  std::strcpy(request.filter.added.min.data(), "2026-11-20");
  run();
  ASSERT_EQ(result.count, 4);  // Nov 27, 2026 is epoch day 20784; week starts Nov 21.
  EXPECT_FALSE(result.entries[1].selected);
}

TEST_F(QueryFixture, UnknownDeviceIsNeverServerOnlyAndFacetDuplicatesCountOnce) {
  auto original = source();
  original.read = [](void* p, BookKey key, QueryRecord& row) {
    if (!static_cast<QueryFixture*>(p)->source().read(p, key, row)) return false;
    row.onDevice = QueryTruth::Unknown;
    row.tags[1] = row.tags[0];
    row.tagCount = 2;
    return true;
  };
  Queries worker(original);
  request.filter.where = QueryWhere::ServerOnly;
  ASSERT_TRUE(worker.start(request));
  while (worker.busy()) worker.tick();
  worker.copyResult(result);
  EXPECT_EQ(result.availability, Availability::Ready);
  EXPECT_EQ(result.matchedBooks, 0u);
  request.filter.where = QueryWhere::Anywhere;
  request.kind = QueryKind::Facets;
  request.field = QueryFacet::Tags;
  ASSERT_TRUE(worker.start(request));
  while (worker.busy()) worker.tick();
  worker.copyResult(result);
  ASSERT_EQ(result.count, 1);
  EXPECT_EQ(result.entries[0].books, 80u);
}
TEST_F(QueryFixture, UnusedSortAndGroupingDoNotMakeCountsUnsupported) {
  fields = 0;
  request.kind = QueryKind::Counts;
  request.filter.group = QueryGroup::Author;
  request.filter.sort = QuerySort::Match;
  run();
  EXPECT_EQ(result.availability, Availability::Ready);
  EXPECT_EQ(result.matchedBooks, 80u);
  EXPECT_FALSE(result.statusCountsKnown);
  EXPECT_FALSE(result.deviceCountsKnown);
}

TEST_F(QueryFixture, SupersededRequestsCannotPublishTheOldSelection) {
  request.requestId = 11;
  ASSERT_TRUE(query.start(request));
  query.tick();
  request.requestId = 12;
  request.filter.where = QueryWhere::OnDevice;
  run();
  EXPECT_EQ(result.requestId, 12u);
  EXPECT_EQ(result.matchedBooks, 40u);
}

TEST(StoredQueries, NativeReadingPagesDoNotClaimBibliographicLength) {
  card = {};
  storage::Index index({"/length-index", "/length-index.tmp", "/length-index.bak"}, "/length-a", "/length-b");
  storage::IndexRecord row{};
  std::strcpy(row.path.data(), "/fixture.epub");
  std::strcpy(row.title.data(), "Saved title");
  row.readingKnown = true;
  row.page = 42;
  row.pages = 900;
  ASSERT_TRUE(index.begin({1, 1, 0, 0}));
  ASSERT_TRUE(index.append(row));
  ASSERT_TRUE(index.commit());
  StoredQuerySource source(index);
  Queries query(source.source());
  QueryRequest request{};
  QueryResult result{};
  request.filter.pages = {250, 450, true, true};
  ASSERT_TRUE(query.start(request));
  query.copyResult(result);
  EXPECT_EQ(result.availability, Availability::Unsupported);
  EXPECT_EQ(result.count, 0);
}

}  // namespace

TEST_F(QueryFixture, GroupPreviewKeepsAndroidPrimarySemanticsAndContextWindowsStayAvailable) {
  request.kind = QueryKind::Groups;
  request.filter.group = QueryGroup::Series;
  request.limit = 5;
  run();
  ASSERT_EQ(result.availability, Availability::Ready);
  ASSERT_EQ(result.count, 1);
  EXPECT_STREQ(result.entries[0].groupKey.data(), "series-primary");
  EXPECT_EQ(result.entries[0].books, 80u);
  EXPECT_STREQ(result.entries[0].book.title.data(), "Book 000");
  request.kind = QueryKind::Books;
  request.filter.group = QueryGroup::None;
  std::strcpy(request.seriesKey.data(), "series-secondary");
  request.filter.sort = QuerySort::Series;
  run();
  ASSERT_EQ(result.availability, Availability::Ready);
  EXPECT_EQ(result.entries[0].book.key.ordinal, 79u);
}

TEST_F(QueryFixture, MissingAuthorScopeUsesAbsenceInsteadOfDisplayLabel) {
  missingAuthors = true;
  request.filter.withoutAuthor = true;
  run();
  ASSERT_EQ(result.availability, Availability::Ready);
  EXPECT_EQ(result.matchedBooks, 27u);
  ASSERT_GE(result.count, 2);
  EXPECT_EQ(result.entries[0].book.key.ordinal, 0u);
  EXPECT_EQ(result.entries[1].book.key.ordinal, 3u);
  request.kind = QueryKind::Groups;
  request.filter.group = QueryGroup::Author;
  run();
  ASSERT_EQ(result.count, 1);
  EXPECT_TRUE(result.entries[0].missing);
  EXPECT_EQ(result.entries[0].books, 27u);
  fields &= ~queryField(QueryField::Author);
  run();
  EXPECT_EQ(result.availability, Availability::Unsupported);
}

TEST(StoredQueries, LiveMetadataKeepsEveryStatusAndVerifiedDeviceMembershipDistinct) {
  card = {};
  storage::ProjectionStore store(7, 1, {"fixture-server", "fixture-account"});
  CatalogRow row{};
  storage::IndexRecord index{};
  ASSERT_TRUE(store.begin());
  const CatalogReading states[] = {CatalogReading::Unstarted,  CatalogReading::InProgress, CatalogReading::Finished,
                                   CatalogReading::WantToRead, CatalogReading::Rereading,  CatalogReading::OnHold,
                                   CatalogReading::Abandoned};
  const QueryShow expected[] = {QueryShow::Unread,    QueryShow::Reading, QueryShow::Finished, QueryShow::WantToRead,
                                QueryShow::Rereading, QueryShow::OnHold,  QueryShow::Abandoned};
  std::strcpy(row.title.data(), "Saved title");
  index.title = row.title;
  for (unsigned n = 0; n < 7; ++n) {
    std::snprintf(row.alias.data(), row.alias.size(), "%u", n + 1);
    row.reading = states[n];
    if (!n) {
      index.source.book.bytes[0] = 1;
      index.source.edition.bytes[0] = 2;
      index.source.revision.bytes[0] = 3;
      std::strcpy(index.path.data(), "/fixture.epub");
      card.files[index.path.data()] = "verified fixture";
    } else {
      index.path.fill(0);
      index.source = {};
    }
    ASSERT_TRUE(store.append(row, index));
  }
  ASSERT_TRUE(store.commit());
  StoredQuerySource source(store);
  Queries query(source.source());
  QueryRequest request{};
  QueryResult result{};
  for (const auto status : expected) {
    request.filter.show = status;
    ASSERT_TRUE(query.start(request));
    while (query.busy()) query.tick();
    query.copyResult(result);
    ASSERT_EQ(result.availability, Availability::Ready);
    ASSERT_EQ(result.count, status == QueryShow::Reading ? 2 : 1);
    EXPECT_EQ(result.entries[0].status, status);
    if (status == QueryShow::Reading) EXPECT_EQ(result.entries[1].status, QueryShow::Rereading);
  }
  request.filter.show = QueryShow::All;
  request.filter.where = QueryWhere::OnDevice;
  ASSERT_TRUE(query.start(request));
  while (query.busy()) query.tick();
  query.copyResult(result);
  ASSERT_EQ(result.count, 1);
  EXPECT_EQ(result.entries[0].onDevice, QueryTruth::Yes);
  card.files.erase("/fixture.epub");
  ASSERT_TRUE(query.start(request));
  while (query.busy()) query.tick();
  query.copyResult(result);
  EXPECT_EQ(result.matchedBooks, 0u);
}

TEST(StoredQueries, RemoteQueryReadsAreBoundedAndVerifiedDeviceMembershipSurvivesScratchReuse) {
  card = {};
  storage::ProjectionStore store(7, 1, {"fixture-server", "fixture-account"});
  CatalogRow row{};
  storage::IndexRecord index{};
  std::strcpy(row.title.data(), "Saved buffered title");
  row.authorCount = 1;
  std::strcpy(row.authors[0].data(), "Synthetic author");
  index.title = row.title;
  index.source.book.bytes[0] = 1;
  index.source.edition.bytes[0] = 2;
  index.source.revision.bytes[0] = 3;
  std::strcpy(index.path.data(), "/fixture.epub");
  card.files[index.path.data()] = "verified fixture";
  ASSERT_TRUE(store.begin());
  for (unsigned n = 0; n < 100; ++n) {
    std::snprintf(row.alias.data(), row.alias.size(), "%u", n + 1);
    ASSERT_TRUE(store.append(row, index));
  }
  ASSERT_TRUE(store.commit());
  StoredQuerySource source(store);
  const auto port = source.source();
  QueryRecord out{};
  card.events.clear();
  for (unsigned n = 0; n < 100; ++n) {
    ASSERT_TRUE(port.read(port.context, {store.index().provenance(), n}, out));
    EXPECT_STREQ(out.book.title.data(), "Saved buffered title");
    EXPECT_STREQ(out.authors[0].data(), "Synthetic author");
    EXPECT_EQ(out.onDevice, QueryTruth::Yes);
  }
  const auto reads = std::count(card.events.begin(), card.events.end(), "read");
  RecordProperty("remoteQueryReads", reads);
  EXPECT_LE(reads, 100 * 64);
  // A borrowed codec window must not destroy the index path used afterward.
  card.files.erase("/fixture.epub");
  ASSERT_TRUE(port.read(port.context, {store.index().provenance(), 0}, out));
  EXPECT_EQ(out.onDevice, QueryTruth::No);
}

TEST(QueryPageBudget, CopyAndMoveKeepOwnedRowsAndRespectBorrowedCapacity) {
  QueryResult source;
  source.count = 5;
  source.availability = Availability::Ready;
  std::strcpy(source.entries[0].label.data(), "Owned first row");
  QueryResult copy = source;
  QueryResult moved = std::move(copy);
  source.clear();
  copy.clear();
  EXPECT_STREQ(moved.entries[0].label.data(), "Owned first row");
  CompactQueryResult page;
  static_cast<QueryResultInfo&>(page) = moved;
  for (unsigned i = 0; i < page.entries.size(); ++i) page.entries[i] = moved.entries[i];
  moved.clear();
  EXPECT_STREQ(page.entries[0].label.data(), "Owned first row");
  EXPECT_EQ(page.count, 5);
  EXPECT_EQ(page.entries.size(), 5);
  static_assert(sizeof(CompactQueryResult) < 3 * 1024);
}

TEST(StoredQueries, MetadataProjectionValidatesDiscardedInventoryAcrossSectorBoundaries) {
  card = {};
  storage::ProjectionStore store(7, 1, {"fixture-server", "fixture-account"});
  CatalogRow row{};
  storage::IndexRecord record{};
  std::strcpy(row.alias.data(), "1");
  std::strcpy(row.title.data(), "Retained metadata");
  std::strcpy(row.authors[0].data(), "Écrivain");
  row.authorCount = 1;
  row.reading = CatalogReading::OnHold;
  row.fractionKnown = true;
  row.fraction = 0.25;
  row.fileCount = 4;
  for (auto& file : row.files) {
    std::strcpy(file.format.data(), "epub");
    file.destination.fill('d');
    file.destination.back() = 0;
    file.acquisition.fill('a');
    file.acquisition.back() = 0;
    file.selection.fill('s');
    file.selection.back() = 0;
    file.bytes = 123456;
    file.sizeKnown = true;
  }
  record.title = row.title;
  ASSERT_TRUE(store.begin());
  ASSERT_TRUE(store.append(row, record));
  ASSERT_TRUE(store.commit());
  CatalogMetadata metadata{};
  std::array<uint8_t, 768> scratch{};
  const BookKey key{store.index().provenance(), 0};
  ASSERT_TRUE(store.readMetadata(key, metadata, &record, scratch.data(), scratch.size()));
  EXPECT_EQ(metadata.title, row.title);
  EXPECT_EQ(metadata.authors, row.authors);
  EXPECT_EQ(metadata.authorCount, 1);
  EXPECT_EQ(metadata.reading, row.reading);
  EXPECT_EQ(metadata.fractionKnown, row.fractionKnown);
  EXPECT_EQ(metadata.fraction, row.fraction);
  EXPECT_EQ(record.title, row.title);
  bool changed = false;
  for (auto& [path, bytes] : card.files) {
    if (path.find("pack-") == std::string::npos) continue;
    const std::string marker(100, 'a');
    const auto found = std::search(bytes.begin(), bytes.end(), marker.begin(), marker.end());
    if (found != bytes.end()) {
      *found ^= 1;
      changed = true;
    }
  }
  ASSERT_TRUE(changed);
  EXPECT_FALSE(store.readMetadata(key, metadata, nullptr, scratch.data(), scratch.size()));
  EXPECT_FALSE(store.readQuery(key, row, record, scratch.data(), scratch.size()));
}

TEST(StoredBrowseIndex, ExternalRunsProduceExactUnicodeGroupsAndConstantPageReads) {
  card = {};
  card.caseInsensitive = true;  // Real FAT: cleanup must preserve published -A and -S.
  card.recordEvents = false;
  storage::ProjectionStore store(7, 1, {"fixture-server", "fixture-account"});
  CatalogRow row{};
  storage::IndexRecord index{};
  std::strcpy(row.title.data(), "Book");
  index.title = row.title;
  row.authorCount = 1;
  ASSERT_TRUE(store.begin());
  constexpr unsigned books = 10020, groups = 37;
  for (unsigned n = 0; n < books; ++n) {
    std::snprintf(row.alias.data(), row.alias.size(), "%u", n + 1);
    // Reverse/repeated input exercises every merge boundary and duplicate.
    std::snprintf(row.authors[0].data(), row.authors[0].size(), "Écrivain %02u", groups - 1 - n % groups);
    std::strcpy(row.series.data(), n % 2 ? "Same label" : "");
    std::strcpy(row.seriesAlias.data(), n % 4 == 1 ? "series-b" : "series-a");
    ASSERT_TRUE(store.append(row, index));
  }
  ASSERT_TRUE(store.commit());
  storage::BrowseIndex browse(store);
  ASSERT_TRUE(browse.prepare(storage::BrowseIndex::BuildMode::External));
  EXPECT_EQ(card.handles, 0);
  const auto writes = card.bytesWritten;
  ASSERT_TRUE(browse.prepare());
  EXPECT_EQ(card.bytesWritten, writes);  // Reopening a catalog only checks headers.
  std::map<std::string, std::string> expectedDirectories;
  for (auto it = card.files.begin(); it != card.files.end();) {
    if (it->first.find("/.booksync/browse-") == 0 && (it->first.ends_with("-a") || it->first.ends_with("-s"))) {
      expectedDirectories.emplace(*it);
      it = card.files.erase(it);
    } else
      ++it;
  }
  ASSERT_EQ(expectedDirectories.size(), 2);
  ASSERT_TRUE(browse.prepare());  // S3-style compact memory sort, same canonical bytes.
  for (const auto& [path, bytes] : expectedDirectories) EXPECT_EQ(card.files.at(path), bytes);
  StoredQuerySource source(store);
  Queries query(source.source());
  QueryRequest request{};
  QueryResult result{};
  request.kind = QueryKind::Groups;
  request.filter.group = QueryGroup::Author;
  request.includeCounts = false;
  request.limit = 3;
  for (unsigned offset : {0u, 3u, 33u, 36u, 37u}) {
    request.offset = offset;
    const auto before = card.bytesRead;
    ASSERT_TRUE(query.start(request));
    while (query.busy()) query.tick();
    query.copyResult(result);
    ASSERT_EQ(result.availability, Availability::Ready);
    const auto count = std::min(3u, groups - offset);
    ASSERT_EQ(result.count, count);
    EXPECT_EQ(result.optionTotal, groups);
    EXPECT_EQ(result.matchedBooks, books);
    EXPECT_LT(card.bytesRead - before, 24 * 1024u);
    for (unsigned n = 0; n < count; ++n) {
      char expected[96];
      std::snprintf(expected, sizeof(expected), "Écrivain %02u", offset + n);
      EXPECT_STREQ(result.entries[n].label.data(), expected);
      const unsigned remainder = groups - 1 - offset - n;
      EXPECT_EQ(result.entries[n].books, books / groups + (remainder < books % groups));
      EXPECT_EQ(result.entries[n].book.key.ordinal, remainder);
    }
    EXPECT_EQ(card.handles, 0);
  }
  // A no-op delta advances the publication but preserves exact ordered metadata.
  std::array<uint8_t, 32> priorSignature{}, currentSignature{};
  ASSERT_TRUE(store.metadataSignature(priorSignature));
  const auto prior = store.index().provenance();
  ASSERT_TRUE(store.begin(true));
  for (unsigned i = 0; i < books; ++i) {
    storage::IndexReference ref;
    ASSERT_TRUE(store.index().reference({prior, i}, ref));
    ASSERT_TRUE(store.appendReference(ref));
  }
  ASSERT_TRUE(store.commit());
  ASSERT_TRUE(store.metadataSignature(currentSignature));
  EXPECT_EQ(currentSignature, priorSignature);
  const auto afterCommit = card.bytesWritten;
  ASSERT_TRUE(browse.prepare());
  EXPECT_EQ(card.bytesWritten, afterCommit);  // No directory rewrite for identical content.
  EXPECT_NE(store.index().provenance(), prior);
  request.offset = 0;
  ASSERT_TRUE(query.start(request));
  while (query.busy()) query.tick();
  query.copyResult(result);
  EXPECT_EQ(result.provenance, store.index().provenance());
  ASSERT_EQ(result.count, 3);
  EXPECT_EQ(result.entries[0].book.key.provenance, store.index().provenance());
  // Older firmware has no optional signature sidecar. Rebuild its signature
  // from checked references, preserving the already-valid browse directories.
  for (auto it = card.files.begin(); it != card.files.end();) {
    if (it->first.ends_with(".signature"))
      it = card.files.erase(it);
    else
      ++it;
  }
  storage::ProjectionStore recovered(7, 1, {"fixture-server", "fixture-account"});
  ASSERT_TRUE(recovered.recover());
  ASSERT_TRUE(recovered.prepareMetadataSignature());
  ASSERT_TRUE(recovered.metadataSignature(currentSignature));
  EXPECT_EQ(currentSignature, priorSignature);
  const auto afterSignatureRepair = card.bytesWritten;
  storage::BrowseIndex recoveredBrowse(recovered);
  ASSERT_TRUE(recoveredBrowse.prepare());
  EXPECT_EQ(card.bytesWritten, afterSignatureRepair);
  request.offset = 0;
  request.filter.group = QueryGroup::Series;
  ASSERT_TRUE(query.start(request));
  while (query.busy()) query.tick();
  query.copyResult(result);
  ASSERT_EQ(result.count, 2u);
  EXPECT_STREQ(result.entries[0].groupKey.data(), "series-a");
  EXPECT_STREQ(result.entries[1].groupKey.data(), "series-b");
  EXPECT_EQ(result.entries[0].books + result.entries[1].books, books / 2);
  EXPECT_FALSE(result.membershipComplete);
  // New source generations cannot reuse stale group counts or row ordinals.
  ASSERT_TRUE(store.begin());
  row.authorCount = 0;
  row.series.fill(0);
  ASSERT_TRUE(store.append(row, index));
  ASSERT_TRUE(store.commit());
  ASSERT_TRUE(browse.prepare());
  request.filter.group = QueryGroup::Author;
  ASSERT_TRUE(query.start(request));
  while (query.busy()) query.tick();
  query.copyResult(result);
  ASSERT_EQ(result.count, 1u);
  EXPECT_TRUE(result.entries[0].missing);
  EXPECT_EQ(result.entries[0].books, 1u);
}

TEST(StoredBrowseIndex, InterruptedPreparationRebuildsWithoutChangingSourceCatalog) {
  card = {};
  card.caseInsensitive = true;
  card.eager = true;
  storage::ProjectionStore original(7, 1, {"fixture-server", "fixture-account"});
  CatalogRow row{};
  storage::IndexRecord index{};
  std::strcpy(row.title.data(), "Book");
  index.title = row.title;
  row.authorCount = 1;
  ASSERT_TRUE(original.begin());
  for (unsigned n = 0; n < 7; ++n) {
    std::snprintf(row.alias.data(), row.alias.size(), "%u", n + 1);
    std::snprintf(row.authors[0].data(), row.authors[0].size(), "Writer %u", n % 3);
    ASSERT_TRUE(original.append(row, index));
  }
  ASSERT_TRUE(original.commit());
  const auto baseline = card;
  for (int cut : {0, 1, 10, 30, 100, 250, 500, 1000}) {
    card = baseline;
    try {
      storage::ProjectionStore attempt(7, 1, {"fixture-server", "fixture-account"});
      ASSERT_TRUE(attempt.recover());
      card.events.clear();
      card.stop = cut;
      storage::BrowseIndex interrupted(attempt);
      interrupted.prepare();
    } catch (PowerCut&) {
    }
    card.restart();
    storage::ProjectionStore recovered(7, 1, {"fixture-server", "fixture-account"});
    ASSERT_TRUE(recovered.recover()) << cut;
    storage::BrowseIndex repaired(recovered);
    ASSERT_TRUE(repaired.prepare()) << cut;
    for (const auto& [name, bytes] : baseline.files)
      if (name.find("/.booksync/catalog-") == 0) EXPECT_EQ(card.files.at(name), bytes) << cut;
    QueryEntry entry{};
    uint32_t total = 0;
    alignas(4) std::array<uint8_t, 513> scratch{};
    ASSERT_EQ(repaired.read(QueryGroup::Author, 0, entry, total, scratch.data() + 1, scratch.size() - 1),
              Availability::Ready);
    EXPECT_EQ(total, 3u);
    EXPECT_EQ(entry.books, 3u);
    EXPECT_EQ(card.handles, 0);
  }
}

TEST(StoredQueries, OlderCatalogRetainsRowsWithoutClaimingExactStatusEvidence) {
  card = {};
  storage::ProjectionStore store(7, 1, {"fixture-server", "fixture-account"});
  CatalogRow row{};
  storage::IndexRecord index{};
  std::strcpy(row.alias.data(), "1");
  std::strcpy(row.title.data(), "Saved title");
  index.title = row.title;
  ASSERT_TRUE(store.begin());
  ASSERT_TRUE(store.append(row, index));
  ASSERT_TRUE(store.commit());
  for (auto& [path, bytes] : card.files) {
    if (path.find("rows-") == std::string::npos || bytes.size() < 288) continue;
    // Build a real v2 fixed-width stream. The current v6 writer stores rows
    // separately, so simply retagging its header is not a legacy fixture.
    constexpr size_t fileBytes = 64 * 2 + 65 + 16 + 513 * 3 + 24 * 2 + 3 + 8;
    constexpr size_t rowBytes =
        64 + 96 * 2 + 32 + 96 * 8 + 16 * 8 + fileBytes * 4 + 3 + 64 + 40 * 3 + 513 * 2 + 8 + 1 + 5 + 4;
    bytes.resize(288);
    bytes[3] = '2';
    for (unsigned i = 0; i < 4; ++i) bytes[16 + i] = char(rowBytes >> (8 * i));
    auto checksum = [](std::string& data, size_t at, size_t count) {
      uint32_t sum = 2166136261u;
      for (size_t i = at; i < at + count; ++i) sum = (sum ^ uint8_t(data[i])) * 16777619u;
      for (unsigned i = 0; i < 4; ++i) data[at + count + i] = char(sum >> (8 * i));
    };
    checksum(bytes, 0, 284);
    bytes.resize(288 + rowBytes, 0);
    bytes.replace(288, 1, "1");
    bytes.replace(288 + 64, 11, "Saved title");
    checksum(bytes, 288, rowBytes - 4);
  }
  storage::ProjectionStore old(7, 1, {"fixture-server", "fixture-account"});
  ASSERT_TRUE(old.recover());
  EXPECT_EQ(old.index().count(), 1u);
  EXPECT_FALSE(old.exactStatus());
  ASSERT_TRUE(old.read({old.index().provenance(), 0}, row));
  EXPECT_STREQ(row.title.data(), "Saved title");
  StoredQuerySource source(old);
  Queries query(source.source());
  QueryRequest request{};
  request.filter.show = QueryShow::OnHold;
  QueryResult result{};
  ASSERT_TRUE(query.start(request));
  query.copyResult(result);
  EXPECT_EQ(result.availability, Availability::Unsupported);
}

TEST_F(QueryFixture, PrimarySeriesGroupsAreExplicitlyPartialButPredicatesStillRequireCompleteMetadata) {
  primarySeries = true;
  fields &= ~(queryField(QueryField::Series) | queryField(QueryField::SeriesIdentity));
  request.kind = QueryKind::Groups;
  request.filter.group = QueryGroup::Series;
  run();
  EXPECT_EQ(result.availability, Availability::Ready);
  EXPECT_FALSE(result.membershipComplete);
  EXPECT_GT(result.count, 0);
  request.filter.withoutSeries = true;
  run();
  EXPECT_EQ(result.availability, Availability::Unsupported);
}

TEST_F(QueryFixture, AbsentPrimaryDoesNotInventAnUnseriesedGroupWhenMembershipIsPartial) {
  primarySeries = missingPrimarySeries = true;
  fields &= ~(queryField(QueryField::Series) | queryField(QueryField::SeriesIdentity));
  request.kind = QueryKind::Groups;
  request.filter.group = QueryGroup::Series;
  run();
  EXPECT_EQ(result.availability, Availability::Ready);
  EXPECT_FALSE(result.membershipComplete);
  EXPECT_EQ(result.count, 0);
}

TEST(QueryCancellation, NavigationRetiresPublicationQuietlyButSourceFailureRemainsAnError) {
  QuerySource source{nullptr,
                     [](void*) { return QueryState{{1, 1, 1, 1}, 2, queryField(QueryField::Title), true, false}; },
                     [](void*, BookKey, QueryRecord&) { return false; }};
  Queries query(source);
  QueryRequest request{};
  request.requestId = 1;
  ASSERT_TRUE(query.start(request));
  ASSERT_TRUE(query.busy());
  const auto errors = queryErrorLogs;
  request.requestId = 2;
  ASSERT_TRUE(query.start(request));  // Supersede the still-running shelf request.
  EXPECT_TRUE(query.busy());
  EXPECT_EQ(queryErrorLogs, errors);
  query.cancel();
  EXPECT_FALSE(query.busy());
  QueryResult result{};
  query.copyResult(result);
  EXPECT_EQ(result.requestId, 2u);
  EXPECT_EQ(result.availability, Availability::Unavailable);
  EXPECT_EQ(result.count, 0u);
  EXPECT_FALSE(result.hasMore);
  EXPECT_EQ(queryErrorLogs, errors);
  request.requestId = 3;
  ASSERT_TRUE(query.start(request));
  query.tick();
  query.copyResult(result);
  EXPECT_EQ(result.requestId, 3u);
  EXPECT_EQ(result.availability, Availability::Unavailable);
  EXPECT_EQ(result.count, 0u);
  EXPECT_GT(queryErrorLogs, errors);
}

TEST(QueryDirectory, SlicedPreparationAndEverySupportedPredicatePreserveScannerResults) {
  card = {};
  card.recordEvents = false;
  storage::ProjectionStore store(7, 1, {"fixture-server", "fixture-account"});
  CatalogRow metadata{};
  storage::IndexRecord record{};
  ASSERT_TRUE(store.begin());
  for (unsigned n = 0; n < 93; ++n) {
    std::snprintf(metadata.alias.data(), metadata.alias.size(), "%u", n + 1);
    std::snprintf(record.title.data(), record.title.size(), "Book %03u", 92 - n);
    if (n == 0) std::strcpy(record.title.data(), "abcdefghZ");
    if (n == 1) std::strcpy(record.title.data(), "AbCdEfGhA");
    if (n == 2) std::strcpy(record.title.data(), "eighth prefix");
    if (n == 3) std::strcpy(record.title.data(), "A");
    if (n == 4) std::strcpy(record.title.data(), "a");
    metadata.title = record.title;
    metadata.authorCount = n % 11 ? 2 : 0;
    std::snprintf(metadata.authors[0].data(), 96, "Writer %02u", n % 7);
    std::snprintf(metadata.authors[1].data(), 96, "Second %02u", n % 3);
    std::strcpy(metadata.series.data(), n % 3 ? "Series" : "");
    std::strcpy(metadata.seriesAlias.data(), n % 5 ? "series-a" : "series-b");
    std::snprintf(metadata.added.data(), 40, "2026-11-%02u", n % 28 + 1);
    std::snprintf(metadata.lastOpened.data(), 40, "2026-12-%02u", n % 8 + 1);
    if (n == 7) {
      metadata.added.fill(0);
      metadata.lastOpened.fill(0);
    }
    if (n == 8) std::strcpy(metadata.added.data(), "2026-11-");
    if (n == 9) std::strcpy(metadata.added.data(), "2026-11-01T12:34:56");
    if (n == 10) std::strcpy(metadata.added.data(), "2026-11-01t12:34:56");
    if (n == 11) std::strcpy(metadata.lastOpened.data(), "2026-12-");
    // Different years defeat a shared timestamp prefix. Exercise both sides
    // of the twelve-byte cache, short strings, and case-folded full ties.
    if (n == 12) std::strcpy(metadata.added.data(), "2025-01-01T12:34:57");
    if (n == 13) std::strcpy(metadata.added.data(), "2025-01-01T12:34:56");
    if (n == 14) std::strcpy(metadata.added.data(), "2025-01-01T1");
    if (n == 15) std::strcpy(metadata.added.data(), "2025-01-01T12");
    if (n == 16) std::strcpy(metadata.added.data(), "2025-01-01t12:34:56");
    if (n == 17) std::strcpy(metadata.lastOpened.data(), "2024-12-01T01:00:00");
    metadata.reading = static_cast<CatalogReading>(n % 8);
    ASSERT_TRUE(store.append(metadata, record));
  }
  ASSERT_TRUE(store.commit());
  QueryDirectory directory(store);
  unsigned slices = 0;
  while (directory.done() < directory.total() && !directory.failed()) {
    const auto before = directory.done();
    ASSERT_TRUE(directory.tick());
    EXPECT_LE(directory.done() - before, 32u);
    EXPECT_EQ(card.handles, 0);
    ++slices;
  }
  ASSERT_FALSE(directory.ready());  // Publishing must wait for the disposable cache to close.
  EXPECT_GE(slices, 3);
  EXPECT_LE(slices, 6);
  while (directory.busy()) {
    directory.tick();
    EXPECT_EQ(card.handles, 0);
  }
  ASSERT_TRUE(directory.ready());
  EXPECT_TRUE(directory.nativeCountKnown());
  EXPECT_EQ(directory.nativeBooks(), 0u);
  const auto beforeRestore = card.bytesRead;
  QueryDirectory restored(store);
  unsigned restoreSlices = 0;
  while (restored.busy()) {
    ASSERT_TRUE(restored.tick());
    EXPECT_EQ(card.handles, 0);
    ASSERT_LT(++restoreSlices, 100u);
  }
  ASSERT_TRUE(restored.ready());
  EXPECT_FALSE(restored.nativeCountKnown());  // Restored path candidates still need live checks.
  EXPECT_LT(card.bytesRead - beforeRestore, 64 * 1024u);
  StoredQuerySource slow(store), fast(store);
  fast.directory(&directory);
  Queries baseline(slow.source()), indexed(fast.source());
  QueryRequest request{};
  QueryResult a{}, b{};
  request.limit = 5;
  request.includeCounts = false;
  const auto compare = [&]() {
    ASSERT_TRUE(baseline.start(request));
    while (baseline.busy()) baseline.tick();
    baseline.copyResult(a);
    const auto before = card.bytesRead;
    ASSERT_TRUE(indexed.start(request));
    while (indexed.busy()) indexed.tick();
    indexed.copyResult(b);
    EXPECT_EQ(b.availability, a.availability);
    ASSERT_EQ(b.count, a.count);
    EXPECT_EQ(b.matchedBooks, a.matchedBooks);
    EXPECT_EQ(b.hasMore, a.hasMore);
    EXPECT_EQ(b.statuses, a.statuses);
    EXPECT_EQ(b.deviceCounts, a.deviceCounts);
    for (unsigned i = 0; i < a.count; ++i) {
      EXPECT_EQ(b.entries[i].book.key, a.entries[i].book.key);
      EXPECT_EQ(b.entries[i].book.title, a.entries[i].book.title);
      EXPECT_EQ(b.entries[i].label, a.entries[i].label);
      EXPECT_EQ(b.entries[i].groupKey, a.entries[i].groupKey);
      EXPECT_EQ(b.entries[i].books, a.entries[i].books);
      EXPECT_EQ(b.entries[i].option, a.entries[i].option);
      EXPECT_EQ(b.entries[i].selected, a.entries[i].selected);
      EXPECT_EQ(b.entries[i].status, a.entries[i].status);
      EXPECT_EQ(b.entries[i].onDevice, a.entries[i].onDevice);
    }
    EXPECT_LT(card.bytesRead - before, 64 * 1024u);
    EXPECT_EQ(card.handles, 0);
  };
  for (auto sort : {QuerySort::Order, QuerySort::Title, QuerySort::Author, QuerySort::Added, QuerySort::Last})
    for (bool descending : {false, true})
      for (auto offset : {0u, 5u, 10u, 85u, 93u}) {
        request.filter.sort = sort;
        request.filter.descending = descending;
        request.offset = offset;
        compare();
      }
  for (auto group : {QueryGroup::Author, QueryGroup::Series}) {
    request.filter.group = group;
    request.filter.sort = QuerySort::Order;
    request.offset = 5;
    compare();
  }
  request = {};
  request.limit = 5;
  request.filter.authors.count = 1;
  std::strcpy(request.filter.authors.values[0].data(), "Writer 03");
  compare();
  request.filter.authors.count = 0;
  std::strcpy(request.seriesKey.data(), "series-a");
  request.filter.sort = QuerySort::Series;
  compare();
  request.seriesKey.fill(0);
  for (unsigned state = 0; state < 9; ++state) {
    request.filter.show = static_cast<QueryShow>(state);
    compare();
  }
  request = {};
  request.limit = 3;
  request.kind = QueryKind::Groups;
  for (auto group : {QueryGroup::Author, QueryGroup::Series})
    for (auto offset : {0u, 3u, 6u}) {
      request.filter.group = group;
      request.offset = offset;
      compare();
    }
  request = {};
  request.limit = 12;
  request.kind = QueryKind::Facets;
  for (auto facet : {QueryFacet::Author, QueryFacet::Show, QueryFacet::Where, QueryFacet::Added}) {
    request.field = facet;
    request.utcDay = 20796;
    compare();
  }
  request.filter.authors.count = 2;
  std::strcpy(request.filter.authors.values[0].data(), "Writer 03");
  std::strcpy(request.filter.authors.values[1].data(), "Missing");
  request.field = QueryFacet::Author;
  compare();
}

// Group lists order by a folded four-byte label prefix before full text.
// Labels differing inside, at and past that prefix, by case only, and by
// bytes above ASCII must still page exactly as the bounded scanner does.
TEST(QueryDirectory, GroupPrefixOrderingMatchesScannerForShortCaseAndWideLabels) {
  card = {};
  card.recordEvents = false;
  storage::ProjectionStore store(9, 1, {"fixture-server", "fixture-account"});
  CatalogRow metadata{};
  storage::IndexRecord record{};
  const char* labels[] = {"abcd",
                          "ABCD",
                          "abcde",
                          "abcD a",
                          "abc",
                          "ab",
                          "a",
                          "B",
                          "b",
                          "abce",
                          "abcc",
                          "Zed",
                          "zed",
                          "\xc3\xa9"
                          "clair",
                          "\xc3\xa9",
                          "~tilde",
                          "abcd~",
                          "abcdA",
                          "aBcDa",
                          "a b",
                          "a-b",
                          "",
                          "Writer",
                          "writer"};
  constexpr unsigned count = sizeof(labels) / sizeof(labels[0]);
  ASSERT_TRUE(store.begin());
  for (unsigned n = 0; n < count * 2; ++n) {
    const auto* label = labels[(n * 7) % count];
    std::snprintf(metadata.alias.data(), metadata.alias.size(), "%u", n + 1);
    std::snprintf(record.title.data(), record.title.size(), "Book %03u", n);
    metadata.title = record.title;
    metadata.authorCount = label[0] ? 1 : 0;
    std::snprintf(metadata.authors[0].data(), 96, "%s", label);
    std::snprintf(metadata.series.data(), metadata.series.size(), "%s", labels[(n * 5 + 3) % count]);
    std::snprintf(metadata.seriesAlias.data(), metadata.seriesAlias.size(), "key-%u", n % 3);
    ASSERT_TRUE(store.append(metadata, record));
  }
  ASSERT_TRUE(store.commit());
  QueryDirectory directory(store);
  while (directory.busy()) ASSERT_TRUE(directory.tick());
  ASSERT_TRUE(directory.ready());
  StoredQuerySource slow(store), fast(store);
  fast.directory(&directory);
  Queries baseline(slow.source()), indexed(fast.source());
  QueryRequest request{};
  request.limit = 4;
  request.includeCounts = false;
  request.kind = QueryKind::Groups;
  QueryResult a{}, b{};
  for (auto group : {QueryGroup::Author, QueryGroup::Series})
    for (unsigned offset = 0; offset < count * 2; offset += request.limit) {
      request.filter.group = group;
      request.offset = offset;
      ASSERT_TRUE(baseline.start(request));
      while (baseline.busy()) baseline.tick();
      baseline.copyResult(a);
      ASSERT_TRUE(indexed.start(request));
      while (indexed.busy()) indexed.tick();
      indexed.copyResult(b);
      ASSERT_EQ(b.availability, a.availability);
      ASSERT_EQ(b.count, a.count) << unsigned(group) << " offset " << offset;
      EXPECT_EQ(b.hasMore, a.hasMore);
      for (unsigned i = 0; i < a.count; ++i) {
        EXPECT_EQ(b.entries[i].label, a.entries[i].label) << unsigned(group) << " offset " << offset + i;
        EXPECT_EQ(b.entries[i].groupKey, a.entries[i].groupKey);
        EXPECT_EQ(b.entries[i].books, a.entries[i].books) << b.entries[i].label.data();
        EXPECT_EQ(b.entries[i].book.key, a.entries[i].book.key);
      }
    }
}

TEST(QueryDirectory, ReopenedAuthorAndSeriesListsReuseTheirSortedGroups) {
  card = {};
  card.recordEvents = false;
  storage::ProjectionStore store(9, 1, {"fixture-server", "fixture-account"});
  CatalogRow metadata{};
  storage::IndexRecord record{};
  ASSERT_TRUE(store.begin());
  for (unsigned n = 0; n < 40; ++n) {
    std::snprintf(metadata.alias.data(), metadata.alias.size(), "%u", n + 1);
    std::snprintf(record.title.data(), record.title.size(), "Book %03u", n);
    metadata.title = record.title;
    metadata.authorCount = 1;
    std::snprintf(metadata.authors[0].data(), 96, "Writer %u", n % 7);
    std::snprintf(metadata.series.data(), metadata.series.size(), "Saga %u", n % 5);
    std::snprintf(metadata.seriesAlias.data(), metadata.seriesAlias.size(), "key-%u", n % 5);
    ASSERT_TRUE(store.append(metadata, record));
  }
  ASSERT_TRUE(store.commit());
  QueryDirectory directory(store);
  while (directory.busy()) ASSERT_TRUE(directory.tick());
  ASSERT_TRUE(directory.ready());
  StoredQuerySource slow(store), fast(store);
  fast.directory(&directory);
  Queries baseline(slow.source()), indexed(fast.source());
  const auto run = [](Queries& q, const QueryRequest& r, QueryResult& out) {
    ASSERT_TRUE(q.start(r));
    while (q.busy()) q.tick();
    q.copyResult(out);
  };
  QueryRequest groups{}, books{};
  groups.limit = books.limit = 4;
  groups.includeCounts = books.includeCounts = false;
  groups.kind = QueryKind::Groups;
  books.filter.sort = QuerySort::Title;
  QueryResult a{}, b{};
  for (auto group : {QueryGroup::Author, QueryGroup::Series}) {
    groups.filter.group = group;
    groups.offset = 0;
    run(indexed, groups, b);
    const auto cold = directory.fullPlans();
    run(indexed, books, b);  // A hub shelf in between replaces the single selection.
    for (groups.offset = 0; groups.offset < 8; groups.offset += groups.limit) {
      run(indexed, groups, b);
      run(baseline, groups, a);
      ASSERT_EQ(b.availability, Availability::Ready);
      ASSERT_EQ(b.count, a.count);
      for (unsigned i = 0; i < a.count; ++i) {
        EXPECT_EQ(b.entries[i].label, a.entries[i].label);
        EXPECT_EQ(b.entries[i].books, a.entries[i].books);
      }
    }
    EXPECT_EQ(directory.fullPlans(), cold + 1) << "only the hub shelf may rebuild a selection";
  }
  // A filtered list is not the plain list: it must plan again, never reuse.
  groups.filter.group = QueryGroup::Author;
  groups.filter.show = QueryShow::Reading;
  groups.offset = 0;
  const auto before = directory.fullPlans();
  run(indexed, groups, b);
  EXPECT_EQ(directory.fullPlans(), before + 1);
}

TEST(QueryDirectory, LargeFilteredPagesUseBoundedReadsAndRetireWithTheirGeneration) {
  card = {};
  card.recordEvents = false;
  storage::ProjectionStore store(7, 1, {"fixture-server", "fixture-account"});
  CatalogRow metadata{};
  storage::IndexRecord record{};
  ASSERT_TRUE(store.begin());
  for (unsigned n = 0; n < 10020; ++n) {
    std::snprintf(metadata.alias.data(), metadata.alias.size(), "%u", n + 1);
    std::snprintf(record.title.data(), record.title.size(), "Book %05u", 10019 - n);
    metadata.title = record.title;
    metadata.authorCount = 1;
    std::strcpy(metadata.authors[0].data(), "Writer");
    std::strcpy(metadata.added.data(), "2026-12-01");
    metadata.reading = CatalogReading::InProgress;
    ASSERT_TRUE(store.append(metadata, record));
  }
  ASSERT_TRUE(store.commit());
  QueryDirectory directory(store);
  unsigned slices = 0;
  while (directory.busy()) {
    const auto before = directory.done();
    ASSERT_TRUE(directory.tick());
    EXPECT_LE(directory.done() - before, 32u);
    EXPECT_EQ(card.handles, 0);
    ASSERT_LT(++slices, 1000u);
  }
  ASSERT_TRUE(directory.ready());
  StoredQuerySource source(store);
  source.directory(&directory);
  Queries query(source.source());
  QueryRequest request{};
  request.limit = 5;
  request.filter.show = QueryShow::Reading;
  request.filter.sort = QuerySort::Added;
  QueryResult result{};
  for (auto offset : {0u, 5u, 0u, 10015u, 10010u}) {
    request.offset = offset;
    ++request.requestId;
    const auto before = card.bytesRead;
    ASSERT_TRUE(query.start(request));
    unsigned ticks = 0;
    while (query.busy()) {
      query.tick();
      ASSERT_LT(++ticks, 4u);
    }
    query.copyResult(result);
    ASSERT_EQ(result.availability, Availability::Ready);
    EXPECT_EQ(result.count, 5u);
    EXPECT_EQ(result.matchedBooks, 10020u);
    EXPECT_EQ(result.entries[0].book.key.ordinal, offset);
    EXPECT_LT(card.bytesRead - before, 64 * 1024u);
    EXPECT_EQ(card.handles, 0);
  }
  store.index().retire();
  EXPECT_TRUE(directory.busy());
  EXPECT_FALSE(directory.ready());
  directory.tick();
  EXPECT_TRUE(directory.failed());
}

TEST(QueryDirectory, CorruptedDisposableCacheRebuildsWithoutChangingCatalog) {
  card = {};
  card.recordEvents = false;
  storage::ProjectionStore store(7, 1, {"fixture-server", "fixture-account"});
  CatalogRow metadata{};
  storage::IndexRecord record{};
  ASSERT_TRUE(store.begin());
  for (unsigned n = 0; n < 70; ++n) {
    std::snprintf(metadata.alias.data(), metadata.alias.size(), "%u", n + 1);
    std::strcpy(record.title.data(), "Title");
    metadata.title = record.title;
    ASSERT_TRUE(store.append(metadata, record));
  }
  ASSERT_TRUE(store.commit());
  {
    QueryDirectory directory(store);
    while (directory.busy()) ASSERT_TRUE(directory.tick());
    ASSERT_TRUE(directory.ready());
  }
  std::string cache;
  for (const auto& [path, bytes] : card.files)
    if (path.ends_with(".dir")) cache = path;
  ASSERT_FALSE(cache.empty());
  const auto good = card.files[cache];
  for (unsigned kind = 0; kind < 7; ++kind) {
    card.files[cache] = good;
    if (kind == 0) card.files[cache][0] ^= 1;
    if (kind == 1) card.files[cache].resize(100);
    if (kind == 2) card.files[cache][80] ^= 1;
    if (kind == 3) card.files[cache].back() ^= 1;
    if (kind >= 4) {
      auto& bytes = card.files[cache];
      if (kind == 4) bytes[80 + 52] = 9;  // Invalid author count with valid checksums.
      if (kind == 5) bytes[80 + 54] = 2;  // Reject raw bool before typed access.
      if (kind == 6)
        for (unsigned i = 0; i < 4; ++i) bytes[80 + i] = char(255);
      const auto hash = [&](size_t first, size_t end) {
        uint64_t sum = 14695981039346656037ull;
        for (size_t i = first; i < end; ++i) sum = (sum ^ uint8_t(bytes[i])) * 1099511628211ull;
        return sum;
      };
      const auto put = [&](size_t at, uint64_t value) {
        for (unsigned i = 0; i < 8; ++i) bytes[at + i] = char(value >> (8 * i));
      };
      put(36, hash(80, bytes.size()));
      put(72, hash(0, 72));
    }
    const auto catalog = card.files;
    QueryDirectory directory(store);
    unsigned slices = 0;
    while (directory.busy()) {
      ASSERT_TRUE(directory.tick());
      EXPECT_EQ(card.handles, 0);
      ASSERT_LT(++slices, 100u);
    }
    ASSERT_TRUE(directory.ready());
    for (const auto& [path, bytes] : catalog)
      if (!path.ends_with(".dir") && !path.ends_with(".tmp")) EXPECT_EQ(card.files[path], bytes);
  }
}

TEST(QueryDirectory, SelectionCapacityIncludesEveryAuthorAndAbsentSelection) {
  card = {};
  card.recordEvents = false;
  storage::ProjectionStore store(7, 1, {"fixture-server", "fixture-account"});
  CatalogRow metadata{};
  storage::IndexRecord record{};
  ASSERT_TRUE(store.begin());
  for (unsigned n = 0; n < 16; ++n) {
    std::snprintf(metadata.alias.data(), metadata.alias.size(), "%u", n + 1);
    std::strcpy(record.title.data(), "Title");
    metadata.title = record.title;
    metadata.authorCount = 8;
    for (unsigned i = 0; i < 8; ++i) std::snprintf(metadata.authors[i].data(), 96, "Author %03u", n * 8 + i);
    ASSERT_TRUE(store.append(metadata, record));
  }
  ASSERT_TRUE(store.commit());
  QueryDirectory directory(store);
  while (directory.busy()) ASSERT_TRUE(directory.tick());
  ASSERT_TRUE(directory.ready());
  StoredQuerySource source(store);
  source.directory(&directory);
  Queries query(source.source());
  QueryRequest request{};
  request.kind = QueryKind::Facets;
  request.field = QueryFacet::Author;
  request.limit = 12;
  request.offset = 120;
  request.filter.authors.count = 8;
  for (unsigned i = 0; i < 8; ++i) std::snprintf(request.filter.authors.values[i].data(), 96, "Missing %u", i);
  ASSERT_TRUE(query.start(request));
  while (query.busy()) query.tick();
  QueryResult result{};
  query.copyResult(result);
  ASSERT_EQ(result.availability, Availability::Ready);
  ASSERT_EQ(result.count, 12);
  EXPECT_EQ(result.optionTotal, 136u);
  for (unsigned i = 0; i < 12; ++i) {
    EXPECT_EQ(result.entries[i].selected, i >= 8);
    EXPECT_EQ(result.entries[i].books, i < 8 ? 1u : 0u);
  }
  EXPECT_TRUE(result.hasMore);
  EXPECT_EQ(card.handles, 0);
}

TEST(QueryDirectory, ColdNativeCountSharesCheckedRowsAndDeviceMembershipStaysLive) {
  card = {};
  card.recordEvents = false;
  storage::ProjectionStore store(7, 1, {"fixture-server", "fixture-account"});
  CatalogRow metadata{};
  storage::IndexRecord record{};
  ASSERT_TRUE(store.begin());
  for (unsigned n = 0; n < 3; ++n) {
    std::snprintf(metadata.alias.data(), metadata.alias.size(), "%u", n + 1);
    std::strcpy(record.title.data(), "Title");
    metadata.title = record.title;
    record.source.book.bytes[0] = 1;
    record.source.edition.bytes[0] = 2;
    record.source.revision.bytes[0] = 3;
    std::strcpy(record.path.data(), n == 0 ? "/present.epub" : n == 1 ? "/missing.epub" : "");
    ASSERT_TRUE(store.append(metadata, record));
  }
  card.files["/present.epub"] = "fixture";
  ASSERT_TRUE(store.commit());
  QueryDirectory directory(store);
  while (directory.done() < directory.total()) ASSERT_TRUE(directory.tick());
  EXPECT_FALSE(directory.ready());
  EXPECT_FALSE(directory.nativeCountKnown());
  while (directory.busy()) ASSERT_TRUE(directory.tick());
  ASSERT_TRUE(directory.nativeCountKnown());
  EXPECT_EQ(directory.nativeBooks(), 1u);
  StoredQuerySource source(store);
  source.directory(&directory);
  Queries query(source.source());
  QueryRequest request{};
  request.limit = 5;
  request.filter.where = QueryWhere::OnDevice;
  QueryResult result{};
  for (bool present : {true, false}) {
    if (!present) card.files.erase("/present.epub");
    ASSERT_TRUE(query.start(request));
    while (query.busy()) query.tick();
    query.copyResult(result);
    ASSERT_EQ(result.availability, Availability::Ready);
    EXPECT_EQ(result.matchedBooks, present ? 1u : 0u);
  }
}

TEST(QueryDirectory, PublishedGenerationChangeIsNormalCacheRetirement) {
  card = {};
  card.recordEvents = false;
  storage::ProjectionStore store(7, 1, {"fixture-server", "fixture-account"});
  CatalogRow metadata{};
  storage::IndexRecord record{};
  std::strcpy(metadata.alias.data(), "1");
  std::strcpy(record.title.data(), "Title");
  metadata.title = record.title;
  metadata.authorCount = 1;
  std::strcpy(metadata.authors[0].data(), "Before");
  ASSERT_TRUE(store.begin());
  ASSERT_TRUE(store.append(metadata, record));
  ASSERT_TRUE(store.commit());
  {
    QueryDirectory before(store);
    while (before.busy()) ASSERT_TRUE(before.tick());
    ASSERT_TRUE(before.ready());
  }
  const auto errors = queryErrorLogs;
  std::strcpy(metadata.authors[0].data(), "After");
  ASSERT_TRUE(store.begin());
  ASSERT_TRUE(store.append(metadata, record));
  ASSERT_TRUE(store.commit());
  QueryDirectory after(store);
  while (after.busy()) ASSERT_TRUE(after.tick());
  ASSERT_TRUE(after.ready());
  EXPECT_EQ(queryErrorLogs, errors);
  StoredQuerySource source(store);
  source.directory(&after);
  Queries query(source.source());
  QueryRequest request{};
  request.limit = 5;
  request.filter.authors.count = 1;
  std::strcpy(request.filter.authors.values[0].data(), "After");
  ASSERT_TRUE(query.start(request));
  while (query.busy()) query.tick();
  QueryResult result{};
  query.copyResult(result);
  EXPECT_EQ(result.matchedBooks, 1u);
  EXPECT_EQ(result.availability, Availability::Ready);
}

TEST(QueryDirectory, UnsupportedSemanticRowsCannotCacheAPartialSelectionForLaterPages) {
  card = {};
  card.recordEvents = false;
  storage::ProjectionStore store(7, 1, {"fixture-server", "fixture-account"});
  CatalogRow metadata{};
  storage::IndexRecord record{};
  ASSERT_TRUE(store.begin());
  for (unsigned n = 0; n < 8; ++n) {
    std::snprintf(metadata.alias.data(), metadata.alias.size(), "%u", n + 1);
    std::strcpy(record.title.data(), n == 7 ? "éighth" : "ASCII");
    metadata.title = record.title;
    ASSERT_TRUE(store.append(metadata, record));
  }
  ASSERT_TRUE(store.commit());
  QueryDirectory directory(store);
  while (directory.busy()) ASSERT_TRUE(directory.tick());
  StoredQuerySource source(store);
  source.directory(&directory);
  Queries query(source.source());
  QueryRequest request{};
  request.limit = 5;
  request.filter.sort = QuerySort::Title;
  QueryResult result{};
  for (auto offset : {0u, 5u, 0u}) {
    request.offset = offset;
    ASSERT_TRUE(query.start(request));
    while (query.busy()) query.tick();
    query.copyResult(result);
    EXPECT_EQ(result.availability, Availability::Unsupported);
    EXPECT_EQ(result.count, 0u);
    EXPECT_EQ(result.matchedBooks, 0u);
  }
}
