// SPDX-License-Identifier: GPL-3.0-or-later
#include <HalStorage.h>
#include <gtest/gtest.h>

#include <type_traits>
#include <cstdlib>
#include <ctime>
#include <string>
#include "booksync/services/Clock.h"

#include "booksync/services/widgets/StatsWorker.h"
using namespace booksync;
namespace {
ClockStatus known(){return projectClock(ClockEvidence::LiveRtc,1795789920,{2026,11,27,5,14,32,0});}
class StatsBorrow:public testing::Test {
 bool had=false;std::string old;
 void SetUp()override{const auto* prior=std::getenv("TZ");had=prior;old=prior?prior:"";setenv("TZ","UTC0",1);tzset();card={};ASSERT_TRUE(known().hasDateTime());}
 void TearDown()override{if(had)setenv("TZ",old.c_str(),1);else unsetenv("TZ");tzset();}
};
void finish(StatsWorker& worker) {
  for (unsigned i = 0; i < 1000 && worker.statsSnapshotState() == StatsCardState::NotSaved; ++i) worker.tick(known());
}
}  // namespace
TEST_F(StatsBorrow, InitialAndUnknownClockHaveNoBorrowableOldSnapshot) {
  card = {};
  StatsWorker worker;
  EXPECT_EQ(worker.statsSnapshotValue(), nullptr);
  EXPECT_EQ(worker.statsSnapshotState(), StatsCardState::NotSaved);
  worker.begin(0, {}, {}, nullptr,true);
  EXPECT_EQ(worker.statsSnapshotValue(), nullptr);
  EXPECT_EQ(worker.statsSnapshotState(), StatsCardState::NotSaved);
}
TEST_F(StatsBorrow, CompletedSnapshotIsConstAndRepeatedBorrowDoesNoIO) {
  card = {};
  StatsWorker worker;
  worker.begin(0, {}, known(), nullptr,true);
  EXPECT_EQ(worker.statsSnapshotValue(), nullptr);
  finish(worker);
  ASSERT_EQ(worker.statsSnapshotState(), StatsCardState::Ready);
  const auto* saved = worker.statsSnapshotValue();
  ASSERT_NE(saved, nullptr);
  static_assert(std::is_same_v<decltype(worker.statsSnapshotValue()), const StatsSnapshot*>);
  const auto events = card.events.size();
  for (unsigned i = 0; i < 50; ++i) EXPECT_EQ(worker.statsSnapshotValue(), saved);
  EXPECT_EQ(card.events.size(), events);
}
TEST_F(StatsBorrow, StartingAReplacementRetiresThePriorBorrowEvenWithoutAClock) {
  card = {};
  StatsWorker worker;
  worker.begin(0, {}, known(), nullptr,true);
  finish(worker);
  ASSERT_NE(worker.statsSnapshotValue(), nullptr);
  worker.begin(0, {}, {}, nullptr,true);
  EXPECT_EQ(worker.statsSnapshotValue(), nullptr);
  EXPECT_EQ(worker.statsSnapshotState(), StatsCardState::NotSaved);
}
TEST_F(StatsBorrow, CorruptHistoryCannotExposeAnEarlierSnapshot) {
  card = {};
  StatsWorker worker;
  worker.begin(0, {}, known(), nullptr,true);
  finish(worker);
  ASSERT_NE(worker.statsSnapshotValue(), nullptr);
  storage::PageJournal history("/.booksync/pages");
  ASSERT_EQ(history.recover(), storage::JournalResult::Ok);
  storage::PageEvent row{1, 1795600000, 1, 10, 0, 0, 2, 0, 1, 10000, 0};
  ASSERT_EQ(history.append(row), storage::JournalResult::Ok);
  card.files["/.booksync/pages/000000.bin"][0] = 'X';
  worker.begin(0, {}, known(), nullptr,true);
  EXPECT_EQ(worker.statsSnapshotValue(), nullptr);
  EXPECT_EQ(worker.statsSnapshotState(), StatsCardState::Unavailable);
}

TEST_F(StatsBorrow, NativeOnlyRequestFinishesWithoutPretendingAStatsCardWasRequested) {
 storage::PageJournal journal("/.booksync/pages");storage::PageEvent event{1,1795789800,1,120,0,1,10,0,10,100,0};
 ASSERT_EQ(journal.append(event),storage::JournalResult::Ok);
 StatsWorker worker;worker.begin(0,{},known(),nullptr,true);finish(worker);
 ASSERT_NE(worker.statsSnapshotValue(),nullptr);const auto& value=*worker.statsSnapshotValue();
 EXPECT_EQ(worker.published().requested,0);ASSERT_TRUE(value.nativeToday.known);EXPECT_EQ(value.nativeToday.value,120u);EXPECT_EQ(value.nativeTodayCoverage.origin,ReadingOrigin::ThisReader);
}
TEST_F(StatsBorrow, ClockRevocationImmediatelyRetiresACompletedBorrow) {
 StatsWorker worker;worker.begin(0,{},known(),nullptr,true);finish(worker);ASSERT_NE(worker.statsSnapshotValue(),nullptr);
 card.events.clear();EXPECT_TRUE(worker.tick({}));EXPECT_EQ(worker.statsSnapshotValue(),nullptr);EXPECT_TRUE(card.events.empty());
}
TEST_F(StatsBorrow, RetireStopsNativeOnlyWorkAcrossLaterClockChanges) {
 StatsWorker worker;worker.begin(0,{},known(),nullptr,true);finish(worker);ASSERT_NE(worker.statsSnapshotValue(),nullptr);worker.retire();
 card.events.clear();auto next=known();next.utcSeconds+=86400;EXPECT_FALSE(worker.tick(next));EXPECT_EQ(worker.statsSnapshotValue(),nullptr);EXPECT_TRUE(card.events.empty());
}
TEST_F(StatsBorrow, UnrequestedNativeWorkDoesNotReadOrCreateAHistoryDirectory) {
 StatsWorker worker;card.events.clear();worker.begin(0,{},known(),nullptr);EXPECT_FALSE(worker.tick(known()));EXPECT_EQ(worker.statsSnapshotValue(),nullptr);EXPECT_TRUE(card.events.empty());
}
