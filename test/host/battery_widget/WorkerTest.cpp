// SPDX-License-Identifier: GPL-3.0-or-later
#include <gtest/gtest.h>

#include "booksync/services/BatteryWorker.h"
using namespace booksync;
namespace {
constexpr const char* Directory = "/.crosspoint/battery_fixture";
constexpr uint32_t Now = 1795824000;
ClockStatus proven() { return projectClock(ClockEvidence::LiveRtc, Now, {2026, 11, 28, 0, 0, 0, 0}); }
struct BatteryWorkerTest : testing::Test {
  void SetUp() override { card = {}; }
  void directory() {
    card.disk[Directory] = "";
    card.restart();
  }
  void finish(BatteryWorker& worker) {
    for (unsigned tick = 0; tick < 1000 && worker.busy(); ++tick) {
      worker.tick();
      EXPECT_EQ(card.handles, 0);
    }
    ASSERT_FALSE(worker.busy());
  }
  void row(storage::BatteryJournal& journal, uint32_t stamp, uint8_t pct, uint8_t kind = battery::KIND_LEVEL,
           uint8_t flags = 0) {
    battery::Record value;
    value.t = stamp;
    value.pct = pct;
    value.kind = kind;
    value.flags = flags;
    ASSERT_EQ(journal.append(value), storage::JournalResult::Ok);
  }
};
}  // namespace
TEST_F(BatteryWorkerTest, UnknownClockAndMissingHistoryDoNotCreateOrReadFiles) {
  BatteryWorker worker;
  card.events.clear();
  worker.begin(Directory, {}, false);
  EXPECT_FALSE(worker.busy());
  EXPECT_TRUE(card.events.empty());
  worker.begin(Directory, proven(), false);
  finish(worker);
  EXPECT_EQ(worker.availability(), StatsCardState::NotSaved);
  EXPECT_TRUE(card.files.empty());
  EXPECT_FALSE(worker.evidence().saved);
}
TEST_F(BatteryWorkerTest, MeasuredReadingRatesPublishAfterACooperativeClosedHandlePass) {
  directory();
  storage::BatteryJournal journal(Directory);
  ASSERT_EQ(journal.recover(true), storage::JournalResult::Ok);
  for (unsigned i = 0; i < 4; ++i)
    row(journal, Now - 3 * 3600 + i * 3600, static_cast<uint8_t>(84 - 4 * i),
        i ? battery::KIND_LEVEL : battery::KIND_BOOT, uint8_t(battery::CONTENT_TEXT << battery::FLAG_CONTENT_SHIFT));
  BatteryWorker worker;
  worker.begin(Directory, proven(), true);
  EXPECT_FALSE(worker.evidence().saved);
  finish(worker);
  ASSERT_EQ(worker.availability(), StatsCardState::Ready);
  EXPECT_TRUE(worker.evidence().saved);
  EXPECT_TRUE(worker.evidence().measured.reading);
  EXPECT_FLOAT_EQ(worker.evidence().measured.readingPctH, 4);
  EXPECT_FALSE(worker.evidence().measured.standby);
  EXPECT_FALSE(worker.evidence().weekKnown);
  EXPECT_EQ(worker.evidence().measuredAt, Now);
  const auto operations = card.events.size();
  for (unsigned i = 0; i < 50; ++i) EXPECT_TRUE(worker.evidence().measured.reading);
  EXPECT_EQ(card.events.size(), operations);
  worker.retire();
  EXPECT_FALSE(worker.evidence().saved);
}
TEST_F(BatteryWorkerTest, ActualChargeTransitionHasAClockCaptionButBootPowerDoesNot) {
  directory();
  storage::BatteryJournal journal(Directory);
  ASSERT_EQ(journal.recover(true), storage::JournalResult::Ok);
  row(journal, Now - 60, 70, battery::KIND_BOOT);
  row(journal, Now - 30, 71, battery::KIND_CHARGE, battery::FLAG_USB);
  row(journal, Now, 72, battery::KIND_LEVEL, battery::FLAG_USB);
  BatteryWorker worker;
  worker.begin(Directory, proven(), false);
  finish(worker);
  ASSERT_TRUE(worker.evidence().lastChargeKnown);
  EXPECT_EQ(worker.evidence().lastChargeUtc, Now - 30);
  EXPECT_TRUE(worker.evidence().lastChargeLocalKnown);
  worker.refreshClock({});
  EXPECT_FALSE(worker.evidence().lastChargeLocalKnown);
}
TEST_F(BatteryWorkerTest, GapRetiresLastChargeAndCannotCreateWeeklyCoverage) {
  directory();
  storage::BatteryJournal journal(Directory);
  ASSERT_EQ(journal.recover(true), storage::JournalResult::Ok);
  row(journal, Now - 60, 70, battery::KIND_BOOT);
  row(journal, Now - 30, 71, battery::KIND_CHARGE, battery::FLAG_USB);
  row(journal, Now, 72, battery::KIND_GAP);
  BatteryWorker worker;
  worker.begin(Directory, proven(), false);
  finish(worker);
  EXPECT_FALSE(worker.evidence().lastChargeKnown);
  EXPECT_FALSE(worker.evidence().weekKnown);
  EXPECT_FALSE(worker.evidence().measured.pctKnown);
}
TEST_F(BatteryWorkerTest, FutureVersionAndCorruptBytesStayIntactAndCannotBecomeEmpty) {
  directory();
  storage::BatteryJournal journal(Directory);
  ASSERT_EQ(journal.recover(true), storage::JournalResult::Ok);
  row(journal, Now, 72, battery::KIND_BOOT);
  auto saved = card.disk;
  auto& bytes = card.files[std::string(Directory) + "/000000.bin"];
  bytes[3] = '2';
  card.disk = card.files;
  auto unknown = card.disk;
  BatteryWorker worker;
  worker.begin(Directory, proven(), false);
  finish(worker);
  EXPECT_EQ(worker.availability(), StatsCardState::Unsupported);
  EXPECT_EQ(card.disk, unknown);
  card.disk = saved;
  card.restart();
  card.files[std::string(Directory) + "/000000.bin"].back() ^= 1;
  card.disk = card.files;
  unknown = card.disk;
  worker.begin(Directory, proven(), false);
  finish(worker);
  EXPECT_EQ(worker.availability(), StatsCardState::Unavailable);
  EXPECT_EQ(card.disk, unknown);
}
TEST_F(BatteryWorkerTest, AForeignNamespaceIsRefusedBeforeAnyIO) {
  BatteryWorker worker;
  card.events.clear();
  worker.begin("/.crosspoint/battery_fixture/other", proven(), false);
  EXPECT_EQ(worker.availability(), StatsCardState::Unavailable);
  EXPECT_TRUE(card.events.empty());
}

TEST_F(BatteryWorkerTest, ACompleteMeasuredWeekCountsDropsAcrossChargesAndAGapRetiresItsProof) {
  directory();
  storage::BatteryJournal journal(Directory);
  ASSERT_EQ(journal.recover(true), storage::JournalResult::Ok);
  const auto reading = uint8_t(battery::CONTENT_TEXT << battery::FLAG_CONTENT_SHIFT);
  const auto start = Now - 7u * 86400u;
  row(journal, start, 100, battery::KIND_BOOT, reading);
  for (unsigned day = 0; day < 7; ++day) {
    const auto base = start + day * 86400;
    row(journal, base + 23 * 3600, 77, battery::KIND_LEVEL, reading);
    row(journal, base + 23 * 3600, 77, battery::KIND_CHARGE, reading | battery::FLAG_USB);
    row(journal, base + 24 * 3600, 100, battery::KIND_CHARGE, reading);
  }
  BatteryWorker worker;
  worker.begin(Directory, proven(), false);
  finish(worker);
  ASSERT_EQ(worker.availability(), StatsCardState::Ready);
  EXPECT_TRUE(worker.evidence().weekKnown);
  EXPECT_EQ(worker.evidence().weekUsedHundredths, 16100u);
  row(journal, Now, 100, battery::KIND_GAP);
  worker.begin(Directory, proven(), false);
  finish(worker);
  EXPECT_FALSE(worker.evidence().weekKnown);
  EXPECT_FALSE(worker.evidence().lastChargeKnown);
}
