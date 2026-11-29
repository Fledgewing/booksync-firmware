// SPDX-License-Identifier: GPL-3.0-or-later
#include <gtest/gtest.h>

#include <cstdlib>
#include <ctime>
#include <memory>

#include "booksync/services/Clock.h"
#include "booksync/services/NativeYearAgo.h"
#include "booksync/services/PersonalWorker.h"
using namespace booksync;
using namespace booksync::storage;
namespace {
constexpr PublishPaths Opens{"/opens", "/opens.tmp", "/opens.bak"};
constexpr PublishPaths Books{"/books", "/books.tmp", "/books.bak"};
ClockStatus clockAt(int year, int month, int day, int hour = 12) {
  tm value{};
  value.tm_year = year - 1900;
  value.tm_mon = month - 1;
  value.tm_mday = day;
  value.tm_hour = hour;
  value.tm_isdst = -1;
  auto stamp = mktime(&value);
  return projectClock(ClockEvidence::LiveRtc, stamp,
                      {uint16_t(year), uint8_t(month), uint8_t(day), 0, uint8_t(hour), 0, 0});
}
struct NativeYearAgoTest : testing::Test {
  std::string oldZone;
  bool hadZone = false;
  Index index{Books, "/books.a", "/books.b"};
  LifecycleJournal opens{Opens};
  PageJournal pages{"/pages"};
  std::unique_ptr<NativeYearAgoWorker> worker;
  void SetUp() override {
    if (auto* v = getenv("TZ")) {
      hadZone = true;
      oldZone = v;
    }
    setenv("TZ", "UTC0", 1);
    tzset();
    card = {};
    ASSERT_TRUE(index.begin({1, 1, 0, 1}));
    IndexRecord row;
    for (unsigned i = 0; i < 3; ++i) {
      snprintf(row.path.data(), row.path.size(), "/book%u.epub", i);
      snprintf(row.title.data(), row.title.size(), "Synthetic %u", i);
      ASSERT_TRUE(index.append(row));
    }
    ASSERT_TRUE(index.commit());
    ASSERT_EQ(opens.recover(), JournalResult::Ok);
    ASSERT_EQ(pages.recover(), JournalResult::Ok);
    card.files["/pages"] = "";
    worker = std::make_unique<NativeYearAgoWorker>(index, "/pages", Opens);
  }
  void TearDown() override {
    if (hadZone)
      setenv("TZ", oldZone.c_str(), 1);
    else
      unsetenv("TZ");
    tzset();
  }
  uint64_t open(unsigned book, uint16_t format = 3) {
    reader::Capture capture(opens);
    const auto path = "/book" + std::to_string(book) + ".epub";
    EXPECT_EQ(capture.open(path, format), JournalResult::Ok);
    return capture.id();
  }
  void visit(uint64_t open, uint64_t stamp, unsigned seconds, unsigned page = 0, unsigned ordinal = 1) {
    EXPECT_EQ(pages.append({open, stamp, ordinal, seconds, 0, page, 100, 0, page, 100, 0}), JournalResult::Ok);
  }
  void finish() {
    unsigned ticks = 0;
    while (worker->busy() && ticks++ < 5000) {
      worker->tick();
      EXPECT_EQ(card.handles, 0);
    }
    ASSERT_FALSE(worker->busy());
  }
};
TEST_F(NativeYearAgoTest, VisitsAreSummedIndividuallyAndLatestStopUsesRowOrder) {
  auto day = clockAt(2025, 11, 28, 0).utcSeconds;
  auto a = open(0), b = open(1);
  visit(a, day + 60, 120, 4);
  visit(a, day + 60, 180, 8, 2);
  visit(b, day + 20, 240, 2);
  const auto original = card.files;
  card.readOnly = true;
  ASSERT_TRUE(worker->begin(clockAt(2026, 11, 28)));
  finish();
  const auto& out = worker->result();
  ASSERT_EQ(out.status.state, PersonalCardState::Ready);
  EXPECT_STREQ(out.book.title.data(), "Synthetic 0");
  EXPECT_EQ(out.seconds, 300u);
  EXPECT_TRUE(out.secondsKnown);
  EXPECT_EQ(out.days, 1u);
  EXPECT_TRUE(out.stopKnown);
  EXPECT_EQ(out.stop, 9u);
  EXPECT_EQ(out.year, 2025);
  EXPECT_EQ(out.month, 11);
  EXPECT_EQ(out.day, 28);
  EXPECT_EQ(card.files, original);
}
TEST_F(NativeYearAgoTest, CrossingVisitsAreClippedAndOverlongDurationsClampToOneDay) {
  auto day = clockAt(2025, 11, 28, 0).utcSeconds;
  auto a = open(0);
  visit(a, day - 60, 120, 1);
  visit(a, day + 86370, 200000, 2, 2);
  ASSERT_TRUE(worker->begin(clockAt(2026, 11, 28)));
  finish();
  EXPECT_EQ(worker->result().seconds, 90u);
}
TEST_F(NativeYearAgoTest, TiedBooksUseStableNativeOrdinalAndEpubPagesStayUnknown) {
  auto day = clockAt(2025, 11, 28, 0).utcSeconds;
  auto b = open(1), a = open(0, 1);
  visit(b, day + 10, 60, 8);
  visit(a, day + 10, 60, 4);
  ASSERT_TRUE(worker->begin(clockAt(2026, 11, 28)));
  finish();
  const auto& out = worker->result();
  EXPECT_STREQ(out.book.title.data(), "Synthetic 0");
  EXPECT_FALSE(out.stopKnown);
  EXPECT_EQ(out.stop, 0u);
}
TEST_F(NativeYearAgoTest, AnUnmappedRelevantOpenCannotSilentlyLoseTheWinningBook) {
  auto day = clockAt(2025, 11, 28, 0).utcSeconds;
  visit(open(0), day + 60, 60);
  visit(999, day + 60, 600, 8);
  ASSERT_TRUE(worker->begin(clockAt(2026, 11, 28)));
  finish();
  EXPECT_EQ(worker->result().status.state, PersonalCardState::NotSaved);
  EXPECT_FALSE(worker->result().secondsKnown);
}
TEST_F(NativeYearAgoTest, MissingHistoryAndUnknownClockDoNotCreateFilesOrInventEmpty) {
  card.files.erase("/pages");
  card.events.clear();
  ASSERT_TRUE(worker->begin({}));
  EXPECT_FALSE(worker->busy());
  EXPECT_TRUE(card.events.empty());
  EXPECT_EQ(worker->result().status.state, PersonalCardState::NotSaved);
  ASSERT_TRUE(worker->begin(clockAt(2026, 11, 28)));
  finish();
  EXPECT_FALSE(card.files.contains("/pages"));
  EXPECT_EQ(worker->result().status.state, PersonalCardState::NotSaved);
}
TEST_F(NativeYearAgoTest, NoCapturedVisitOnTheDateIsNotProofOfZeroReading) {
  visit(open(0), clockAt(2025, 11, 27, 0).utcSeconds, 60);
  ASSERT_TRUE(worker->begin(clockAt(2026, 11, 28)));
  finish();
  EXPECT_EQ(worker->result().status.state, PersonalCardState::NotSaved);
}
TEST_F(NativeYearAgoTest, GapIntersectingTheDateRetiresAllCandidateFacts) {
  auto day = clockAt(2025, 11, 28, 0).utcSeconds;
  auto a = open(0);
  visit(a, day + 30, 60);
  ASSERT_EQ(pages.append({0, uint64_t(day + 100), 2, 0, 0, 0, 0, 0, 0, 0, PageEvent::Gap}), JournalResult::Ok);
  visit(a, day + 200, 60, 4, 3);
  ASSERT_TRUE(worker->begin(clockAt(2026, 11, 28)));
  finish();
  EXPECT_EQ(worker->result().status.state, PersonalCardState::NotSaved);
}
TEST_F(NativeYearAgoTest, ReplacingTheIndexRetiresTheFrozenSelection) {
  visit(open(0), clockAt(2025, 11, 28, 0).utcSeconds, 60);
  ASSERT_TRUE(worker->begin(clockAt(2026, 11, 28)));
  ASSERT_TRUE(index.begin({2, 1, 0, 2}));
  ASSERT_TRUE(index.commit());
  worker->tick();
  EXPECT_FALSE(worker->busy());
  EXPECT_EQ(worker->result().status.state, PersonalCardState::Unavailable);
}
TEST_F(NativeYearAgoTest, CorruptAndFutureSavedBytesArePreserved) {
  visit(open(0), clockAt(2025, 11, 28, 0).utcSeconds, 60);
  const auto seed = card.files;
  for (bool future : {false, true}) {
    card.files = seed;
    card.files["/pages/000000.bin"][future ? 3 : 0] = future ? '2' : 'X';
    const auto original = card.files;
    ASSERT_TRUE(worker->begin(clockAt(2026, 11, 28)));
    finish();
    EXPECT_EQ(worker->result().status.state, future ? PersonalCardState::Unsupported : PersonalCardState::Unavailable);
    EXPECT_EQ(card.files, original);
  }
}
TEST_F(NativeYearAgoTest, CalendarClampsLeapDayAndUsesHistoricalDstBoundaries) {
  HistoricDay day;
  ASSERT_TRUE(previousYearDay(clockAt(2024, 2, 29), day));
  EXPECT_EQ(day.year, 2023);
  EXPECT_EQ(day.month, 2);
  EXPECT_EQ(day.day, 28);
  setenv("TZ", "EST5EDT,M3.2.0,M11.1.0", 1);
  tzset();
  ASSERT_TRUE(previousYearDay(clockAt(2026, 3, 9), day));
  EXPECT_EQ(day.end - day.start, 23u * 3600);
  ASSERT_TRUE(previousYearDay(clockAt(2026, 11, 2), day));
  EXPECT_EQ(day.end - day.start, 25u * 3600);
}
TEST_F(NativeYearAgoTest, CalendarRequiresMatchingClockAndZoneEvidence) {
  HistoricDay day;
  auto clock = clockAt(2026, 11, 28);
  clock.utcOffsetSeconds = 3600;
  EXPECT_FALSE(previousYearDay(clock, day));
  EXPECT_FALSE(previousYearDay({}, day));
}

TEST_F(NativeYearAgoTest, CollidingLocatorsNeverSubstituteForFullNativePaths) {
  constexpr const char* paths[] = {"/fixture/72679e43430b5345.epub", "/fixture/8b9e90dbe3bf6dd8.epub"};
  ASSERT_TRUE(index.begin({2, 1, 0, 2}));
  IndexRecord row;
  for (unsigned i = 0; i < 2; ++i) {
    snprintf(row.path.data(), row.path.size(), "%s", paths[i]);
    snprintf(row.title.data(), row.title.size(), "Collision book %u", i);
    ASSERT_TRUE(index.append(row));
  }
  ASSERT_TRUE(index.commit());
  reader::Capture a(opens), b(opens);
  ASSERT_EQ(a.open(paths[0], 3), JournalResult::Ok);
  ASSERT_EQ(b.open(paths[1], 3), JournalResult::Ok);
  auto day = clockAt(2025, 11, 28, 0).utcSeconds;
  visit(a.id(), day + 60, 60, 2);
  visit(b.id(), day + 60, 300, 8);
  ASSERT_TRUE(worker->begin(clockAt(2026, 11, 28)));
  finish();
  ASSERT_EQ(worker->result().status.state, PersonalCardState::Ready);
  EXPECT_STREQ(worker->result().book.title.data(), "Collision book 1");
  EXPECT_EQ(worker->result().seconds, 300u);
  EXPECT_EQ(worker->result().stop, 9u);
}
TEST_F(NativeYearAgoTest, GapStartingAfterTheHistoricDateDoesNotEraseOlderEvidence) {
  auto day = clockAt(2025, 11, 28, 0).utcSeconds;
  visit(open(0), day + 60, 60);
  ASSERT_EQ(pages.append({0, uint64_t(day + 90000), 2, 0, 0, 0, 0, 0, 0, 0, PageEvent::Gap}), JournalResult::Ok);
  ASSERT_TRUE(worker->begin(clockAt(2026, 11, 28)));
  finish();
  EXPECT_EQ(worker->result().status.state, PersonalCardState::Ready);
}
TEST_F(NativeYearAgoTest, RestartWithUnknownClockRetiresThePreviousResultWithoutIo) {
  visit(open(0), clockAt(2025, 11, 28, 0).utcSeconds, 60);
  ASSERT_TRUE(worker->begin(clockAt(2026, 11, 28)));
  finish();
  ASSERT_TRUE(worker->result().secondsKnown);
  card.events.clear();
  ASSERT_TRUE(worker->begin({}));
  EXPECT_FALSE(worker->busy());
  EXPECT_FALSE(worker->result().secondsKnown);
  EXPECT_TRUE(card.events.empty());
}
TEST_F(NativeYearAgoTest, RemovalFromTheNativeIndexDoesNotCreateAnEmptyWinner) {
  visit(open(0), clockAt(2025, 11, 28, 0).utcSeconds, 60);
  ASSERT_TRUE(index.begin({2, 1, 0, 2}));
  ASSERT_TRUE(index.commit());
  ASSERT_TRUE(worker->begin(clockAt(2026, 11, 28)));
  finish();
  EXPECT_EQ(worker->result().status.state, PersonalCardState::NotSaved);
}
TEST_F(NativeYearAgoTest, MalformedOpenPayloadRetainsItsOriginalFiles) {
  uint64_t id = 0;
  ASSERT_EQ(opens.enqueue({0, "native", "local-unbound", "native-source", "BSO2", {}, 0}, id), JournalResult::Ok);
  visit(id, clockAt(2025, 11, 28, 0).utcSeconds, 60);
  const auto original = card.files;
  ASSERT_TRUE(worker->begin(clockAt(2026, 11, 28)));
  finish();
  EXPECT_EQ(worker->result().status.state, PersonalCardState::Unavailable);
  EXPECT_EQ(card.files, original);
}
TEST_F(NativeYearAgoTest, IndexScopeCannotTurnAccountDataIntoNativeHistory) {
  Index account{{"/account", "/account.tmp", "/account.bak"}, "/account.a", "/account.b"};
  ASSERT_TRUE(account.begin({1, 3, 7, 2}));
  ASSERT_TRUE(account.commit());
  worker = std::make_unique<NativeYearAgoWorker>(account, "/pages", Opens);
  card.events.clear();
  ASSERT_TRUE(worker->begin(clockAt(2026, 11, 28)));
  EXPECT_FALSE(worker->busy());
  EXPECT_EQ(worker->result().status.state, PersonalCardState::Unsupported);
  EXPECT_TRUE(card.events.empty());
}

TEST_F(NativeYearAgoTest, SharedPublicationRunsYearAgoAloneAndGettersNeverRead) {
  visit(open(0), clockAt(2025, 11, 28, 0).utcSeconds, 120);
  // Use the real production paths for the shared worker's independently owned cursors.
  for (const auto& [path, bytes] : card.files) {
    if (path == "/pages" || path.starts_with("/pages/"))
      card.disk["/.booksync/pages" + path.substr(6)] = bytes;
    else if (path == "/opens" || path.starts_with("/opens."))
      card.disk["/.booksync/reader.journal" + path.substr(6)] = bytes;
  }
  for (const auto& [path, bytes] : card.disk) card.files[path] = bytes;
  auto shared = std::make_unique<PersonalWorker>(index);
  ASSERT_TRUE(shared->begin(personalWidgetBit(PersonalWidget::YearAgo), 0, clockAt(2026, 11, 28)));
  for (unsigned i = 0; i < 5000 && shared->busy(); ++i) shared->tick();
  ASSERT_FALSE(shared->busy());
  ASSERT_EQ(shared->result().yearAgo.status.state, PersonalCardState::Ready);
  EXPECT_EQ(shared->result().yearAgo.seconds, 120u);
  EXPECT_EQ(shared->result().highlight.status.state, PersonalCardState::NotSaved);
  card.events.clear();
  for (unsigned i = 0; i < 100; ++i) EXPECT_EQ(shared->result().yearAgo.seconds, 120u);
  EXPECT_TRUE(card.events.empty());
  ASSERT_TRUE(shared->begin(2, 0, {}));
  EXPECT_FALSE(shared->result().yearAgo.secondsKnown);
  EXPECT_TRUE(card.events.empty());
}

TEST_F(NativeYearAgoTest, ARescanCannotChangeATiedPickByChangingIndexOrder) {
  ASSERT_TRUE(index.begin({2, 1, 0, 2}));
  IndexRecord row;
  snprintf(row.path.data(), row.path.size(), "/zeta.epub");
  snprintf(row.title.data(), row.title.size(), "Zeta");
  ASSERT_TRUE(index.append(row));
  snprintf(row.path.data(), row.path.size(), "/alpha.epub");
  snprintf(row.title.data(), row.title.size(), "Alpha");
  ASSERT_TRUE(index.append(row));
  ASSERT_TRUE(index.commit());
  reader::Capture z(opens), a(opens);
  ASSERT_EQ(z.open("/zeta.epub", 3), JournalResult::Ok);
  ASSERT_EQ(a.open("/alpha.epub", 3), JournalResult::Ok);
  auto day = clockAt(2025, 11, 28, 0).utcSeconds;
  visit(z.id(), day + 60, 60);
  visit(a.id(), day + 60, 60);
  ASSERT_TRUE(worker->begin(clockAt(2026, 11, 28)));
  finish();
  EXPECT_STREQ(worker->result().book.title.data(), "Alpha");
}

TEST_F(NativeYearAgoTest, TenThousandBooksYieldBetweenExactPathJoinsWithoutRetainingACatalog) {
  ASSERT_TRUE(index.begin({2, 1, 0, 2}));
  IndexRecord row;
  for (unsigned i = 0; i < 10000; ++i) {
    snprintf(row.path.data(), row.path.size(), "/book%u.epub", i);
    snprintf(row.title.data(), row.title.size(), "Synthetic %u", i);
    ASSERT_TRUE(index.append(row));
  }
  ASSERT_TRUE(index.commit());
  visit(open(9999), clockAt(2025, 11, 28, 0).utcSeconds, 120);
  card.maxHandles = 0;
  ASSERT_TRUE(worker->begin(clockAt(2026, 11, 28)));
  unsigned ticks = 0;
  while (worker->busy() && ticks < 22000) {
    card.events.clear();
    worker->tick();
    ++ticks;
    ASSERT_EQ(card.handles, 0);
    ASSERT_LE(card.maxHandles, 1);
    EXPECT_LT(std::count(card.events.begin(), card.events.end(), "read"), 512);
  }
  ASSERT_FALSE(worker->busy());
  EXPECT_GT(ticks, 10000u);
  ASSERT_EQ(worker->result().status.state, PersonalCardState::Ready);
  EXPECT_STREQ(worker->result().book.title.data(), "Synthetic 9999");
  EXPECT_EQ(worker->result().seconds, 120u);
}
}  // namespace

TEST_F(NativeYearAgoTest, EpubRetainsSavedWholeBookFractionWithoutInventingChapterPage) {
  const auto id = open(0, 1);
  const auto stamp = uint64_t(clockAt(2025, 11, 28).utcSeconds);
  ASSERT_EQ(pages.append({id, stamp, 1, 60, 3, 5, 100, 0, 370, 1000, 0}), JournalResult::Ok);
  ASSERT_TRUE(worker->begin(clockAt(2026, 11, 28)));
  finish();
  const auto& result = worker->result();
  ASSERT_EQ(result.status.state, PersonalCardState::Ready);
  EXPECT_FALSE(result.stopKnown);
  EXPECT_TRUE(result.percentKnown);
  EXPECT_EQ(result.percent, 37);
}
TEST_F(NativeYearAgoTest, SavedZeroFractionRemainsKnownZero) {
  const auto id = open(0, 1);
  visit(id, clockAt(2025, 11, 28).utcSeconds, 60, 0);
  ASSERT_TRUE(worker->begin(clockAt(2026, 11, 28)));
  finish();
  ASSERT_EQ(worker->result().status.state, PersonalCardState::Ready);
  EXPECT_TRUE(worker->result().percentKnown);
  EXPECT_EQ(worker->result().percent, 0);
}
