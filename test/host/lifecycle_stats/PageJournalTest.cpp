// SPDX-License-Identifier: GPL-3.0-or-later
#include <HalStorage.h>
#include <gtest/gtest.h>

#include <cstring>

#include "booksync/storage/PageJournal.h"
using namespace booksync::storage;
namespace {
PageEvent event(uint32_t n) { return {1, 1800000000ULL + n, n + 1, 10, 2, n, 500, 4, n, 10000, PageEvent::HasOffset}; }
struct PageJournalTest : testing::Test {
  PageJournal journal{"/pages"};
  void SetUp() override {
    card = {};
    ASSERT_EQ(journal.recover(), JournalResult::Ok);
  }
};
}  // namespace
TEST_F(PageJournalTest, AppendRestartAndSameObservationRetryKeepExactBytes) {
  for (unsigned i = 0; i < 70; ++i) ASSERT_EQ(journal.append(event(i)), JournalResult::Ok);
  ASSERT_EQ(journal.append(event(69)), JournalResult::Ok);
  card.restart();
  PageJournal restarted{"/pages"};
  ASSERT_EQ(restarted.recover(), JournalResult::Ok);
  EXPECT_EQ(restarted.count(), 70);
  for (unsigned i = 0; i < 70; ++i) {
    PageEvent e;
    ASSERT_EQ(restarted.read(i, e), JournalResult::Ok);
    EXPECT_EQ(e, event(i));
  }
}
TEST_F(PageJournalTest, CapReservesPermanentGapAndNeverEvictsUnsentRows) {
  PageJournal small{"/small", 2};
  ASSERT_EQ(small.recover(), JournalResult::Ok);
  ASSERT_EQ(small.append(event(0)), JournalResult::Ok);
  ASSERT_EQ(small.append(event(1)), JournalResult::Ok);
  EXPECT_EQ(small.append(event(2)), JournalResult::Capacity);
  card.restart();
  PageJournal restarted{"/small", 2};
  ASSERT_EQ(restarted.recover(), JournalResult::Ok);
  EXPECT_TRUE(restarted.capped());
  EXPECT_EQ(restarted.count(), 3);
  PageEvent e;
  ASSERT_EQ(restarted.read(2, e), JournalResult::Ok);
  EXPECT_EQ(e.flags, PageEvent::Gap);
  EXPECT_EQ(restarted.append(event(3)), JournalResult::Capacity);
  ASSERT_EQ(restarted.read(0, e), JournalResult::Ok);
  EXPECT_EQ(e, event(0));
}
TEST_F(PageJournalTest, EveryPublicationCutRecoversACompletePrefixAndRetryDoesNotDuplicate) {
  ASSERT_EQ(journal.append(event(0)), JournalResult::Ok);
  const auto seed = card.disk;
  card.events.clear();
  ASSERT_EQ(journal.append(event(1)), JournalResult::Ok);
  const auto operations = card.events.size();
  for (bool eager : {false, true})
    for (size_t cut = 0; cut < operations; ++cut) {
      SCOPED_TRACE(cut);
      card.disk = seed;
      card.restart();
      card.eager = eager;
      PageJournal writer{"/pages"};
      ASSERT_EQ(writer.recover(), JournalResult::Ok);
      card.events.clear();
      card.stop = cut;
      EXPECT_THROW(writer.append(event(1)), PowerCut);
      card.restart();
      PageJournal reboot{"/pages"};
      ASSERT_EQ(reboot.recover(), JournalResult::Ok);
      ASSERT_EQ(reboot.append(event(1)), JournalResult::Ok);
      EXPECT_EQ(reboot.count(), 2);
      PageEvent e;
      ASSERT_EQ(reboot.read(0, e), JournalResult::Ok);
      EXPECT_EQ(e, event(0));
    }
}
TEST_F(PageJournalTest, UnknownCorruptAndReadOnlySourcesAreRetained) {
  ASSERT_EQ(journal.append(event(0)), JournalResult::Ok);
  card.readOnly = true;
  EXPECT_NE(journal.append(event(1)), JournalResult::Ok);
  card.readOnly = false;
  for (auto& [path, bytes] : card.disk)
    if (path.ends_with(".bin")) bytes[0] = 'X';
  card.restart();
  PageJournal reboot{"/pages"};
  EXPECT_NE(reboot.recover(), JournalResult::Ok);
  EXPECT_FALSE(card.disk.empty());
}

TEST_F(PageJournalTest, FiftyThousandHistoryRowsUseBoundedReadsAndKeepTheCapGap) {
  // Fixture construction deliberately bypasses 50k fsyncs. Production recovery,
  // CRC decoding, random access and cap publication consume the resulting bytes.
  auto put = [](char* p, uint64_t n, unsigned bytes) {
    for (unsigned i = 0; i < bytes; ++i) p[i] = char(n >> (8 * i));
  };
  auto crc = [](const char* p, size_t bytes) {
    uint32_t n = ~0U;
    while (bytes--) {
      n ^= uint8_t(*p++);
      for (unsigned i = 0; i < 8; ++i) n = (n >> 1) ^ (0xedb88320U & (0U - (n & 1)));
    }
    return ~n;
  };
  card = {};
  for (uint32_t segment = 0; segment < 782; ++segment) {
    const uint32_t rows = std::min(64U, 50000 - segment * 64);
    std::string bytes(16 + rows * 64, '\0');
    memcpy(bytes.data(), "BSP1", 4);
    put(bytes.data() + 4, segment, 4);
    put(bytes.data() + 8, rows, 4);
    for (uint32_t row = 0; row < rows; ++row) {
      const auto n = segment * 64 + row;
      char* p = bytes.data() + 16 + row * 64;
      put(p, 1, 8);
      put(p + 8, 1800000000ULL + n, 8);
      put(p + 16, n + 1, 4);
      put(p + 20, 10, 4);
      put(p + 28, n, 4);
      put(p + 32, 50000, 4);
      put(p + 40, n, 4);
      put(p + 44, 100000, 4);
      put(p + 60, crc(p, 60), 4);
    }
    char path[64];
    snprintf(path, sizeof(path), "/pages/%06u.bin", segment);
    card.disk[path] = bytes;
  }
  card.restart();
  PageJournal history{"/pages"};
  ASSERT_EQ(history.recover(), JournalResult::Ok);
  ASSERT_EQ(history.count(), 50000);
  size_t operations = 0;
  for (uint32_t i = 0; i < 50000; ++i) {
    card.events.clear();
    PageEvent e;
    ASSERT_EQ(history.read(i, e), JournalResult::Ok);
    EXPECT_EQ(e.page, i);
    operations += card.events.size();
  }
  EXPECT_LT(operations, 4000000);
  EXPECT_LE(sizeof(PageJournal), 432);
  EXPECT_EQ(history.append(event(0)), JournalResult::Capacity);
  EXPECT_TRUE(history.capped());
  EXPECT_EQ(history.count(), 50001);
  PageEvent e;
  ASSERT_EQ(history.read(50000, e), JournalResult::Ok);
  EXPECT_EQ(e.flags, PageEvent::Gap);
}

TEST_F(PageJournalTest, TornStagingRowsAndFullCardNeverReplaceTheCommittedPrefix) {
  ASSERT_EQ(journal.append(event(0)), JournalResult::Ok);
  const auto seed = card.disk;
  for (int write : {0, 1, 2})
    for (int prefix : {0, 1, 8}) {
      card.disk = seed;
      card.restart();
      PageJournal writer{"/pages"};
      ASSERT_EQ(writer.recover(), JournalResult::Ok);
      card.writes = 0;
      card.cutWrite = write;
      card.prefix = prefix;
      EXPECT_THROW(writer.append(event(1)), PowerCut);
      card.restart();
      PageJournal reboot{"/pages"};
      ASSERT_EQ(reboot.recover(), JournalResult::Ok);
      ASSERT_EQ(reboot.count(), 1);
      ASSERT_EQ(reboot.append(event(1)), JournalResult::Ok);
      EXPECT_EQ(reboot.count(), 2);
    }
  card.disk = seed;
  card.restart();
  PageJournal writer{"/pages"};
  ASSERT_EQ(writer.recover(), JournalResult::Ok);
  card.full = true;
  EXPECT_EQ(writer.append(event(1)), JournalResult::IoError);
  card.full = false;
  card.restart();
  PageJournal reboot{"/pages"};
  ASSERT_EQ(reboot.recover(), JournalResult::Ok);
  EXPECT_EQ(reboot.count(), 1);
}

TEST_F(PageJournalTest, FutureBackupBlocksOlderWriterEvenWhenCurrentIsReadable) {
  ASSERT_EQ(journal.append(event(0)), JournalResult::Ok);
  ASSERT_EQ(journal.append(event(1)), JournalResult::Ok);
  for (auto& [path, bytes] : card.disk)
    if (path.ends_with(".bak")) bytes[3] = '9';
  const auto source = card.disk;
  card.restart();
  PageJournal reboot{"/pages"};
  EXPECT_EQ(reboot.recover(), JournalResult::RecoveryRequired);
  EXPECT_NE(reboot.append(event(2)), JournalResult::Ok);
  EXPECT_EQ(card.disk, source);
}

TEST_F(PageJournalTest, VisibleButUnflushedAppendIsNotAcknowledgedByReadOnlyDedup) {
  for (bool cap : {false, true}) {
    SCOPED_TRACE(cap);
    card = {};
    const uint32_t limit = cap ? 1 : PageJournal::MaxEvents;
    PageJournal source{"/pages", limit};
    ASSERT_EQ(source.recover(), JournalResult::Ok);
    ASSERT_EQ(source.append(event(0)), JournalResult::Ok);
    const auto seed = card.disk;
    card.events.clear();
    ASSERT_EQ(source.append(event(1)), cap ? JournalResult::Capacity : JournalResult::Ok);
    size_t fail = 0;
    for (size_t i = 0; i < card.events.size(); ++i)
      if (card.events[i] == "fs-sync:before") fail = i;
    card.disk = seed;
    card.restart();
    card.eager = false;
    PageJournal writer{"/pages", limit};
    ASSERT_EQ(writer.recover(), JournalResult::Ok);
    card.events.clear();
    card.fail = fail;
    ASSERT_EQ(writer.append(event(1)), JournalResult::IoError);
    card.fail = -1;
    ASSERT_EQ(writer.append(event(1)), cap ? JournalResult::Capacity : JournalResult::Ok);
    card.restart();
    PageJournal reboot{"/pages", limit};
    ASSERT_EQ(reboot.recover(), JournalResult::Ok);
    EXPECT_EQ(reboot.count(), 2);
    EXPECT_EQ(reboot.capped(), cap);
  }
}

TEST(PageReadRecovery, MissingDirectoryIsReadOnlyAndRemainsUnknown) {
  card = {};
  PageJournal source{"/missing"};
  EXPECT_EQ(source.beginReadRecovery(), JournalResult::NotFound);
  EXPECT_FALSE(source.available());
  EXPECT_TRUE(card.files.empty());
  EXPECT_TRUE(card.events.empty());
  EXPECT_EQ(source.readRecoveryStep(), JournalResult::Invalid);
}
TEST_F(PageJournalTest, ReadOnlyRecoveryYieldsBetweenSegmentsAndRetainsOriginalBytes) {
  for (unsigned i = 0; i < 70; ++i) ASSERT_EQ(journal.append(event(i)), JournalResult::Ok);
  card.files["/pages"] = "";
  const auto original = card.files;
  card.readOnly = true;
  card.events.clear();
  PageJournal source{"/pages"};
  ASSERT_EQ(source.beginReadRecovery(), JournalResult::Incomplete);
  ASSERT_EQ(source.readRecoveryStep(), JournalResult::Incomplete);
  EXPECT_FALSE(source.available());
  EXPECT_EQ(card.handles, 0);
  EXPECT_LT(std::count(card.events.begin(), card.events.end(), "read"), 140);
  unsigned ticks = 1;
  auto result = JournalResult::Incomplete;
  while (result == JournalResult::Incomplete && ticks < 1000) {
    card.events.clear();
    result = source.readRecoveryStep();
    ++ticks;
    EXPECT_EQ(card.handles, 0);
    EXPECT_LT(std::count(card.events.begin(), card.events.end(), "read"), 140);
  }
  ASSERT_EQ(result, JournalResult::Ok);
  EXPECT_GT(ticks, 700u);
  EXPECT_EQ(source.count(), 70u);
  EXPECT_EQ(card.files, original);
  PageEvent value;
  ASSERT_EQ(source.read(69, value), JournalResult::Ok);
  EXPECT_EQ(value, event(69));
}
TEST_F(PageJournalTest, ReadRecoveryCannotSkipAHoleOrRepairAFutureCurrent) {
  ASSERT_EQ(journal.append(event(0)), JournalResult::Ok);
  card.files["/pages"] = "";
  const auto original = card.files.at("/pages/000000.bin");
  card.files["/pages/000002.bin"] = original;
  PageJournal hole{"/pages"};
  ASSERT_EQ(hole.beginReadRecovery(), JournalResult::Incomplete);
  ASSERT_EQ(hole.readRecoveryStep(), JournalResult::Incomplete);
  ASSERT_EQ(hole.readRecoveryStep(), JournalResult::Incomplete);
  EXPECT_EQ(hole.readRecoveryStep(), JournalResult::RecoveryRequired);
  EXPECT_FALSE(hole.available());
  card.files.erase("/pages/000002.bin");
  card.files["/pages/000000.bin.bak"] = original;
  card.files["/pages/000000.bin"][3] = '2';
  const auto retained = card.files;
  PageJournal future{"/pages"};
  ASSERT_EQ(future.beginReadRecovery(), JournalResult::Incomplete);
  EXPECT_EQ(future.readRecoveryStep(), JournalResult::RecoveryRequired);
  EXPECT_FALSE(future.available());
  EXPECT_EQ(card.files, retained);
}
TEST_F(PageJournalTest, ReadRecoveryRechecksMissingStorageAndClosesShortReads) {
  ASSERT_EQ(journal.append(event(0)), JournalResult::Ok);
  card.files["/pages"] = "";
  PageJournal source{"/pages"};
  ASSERT_EQ(source.beginReadRecovery(), JournalResult::Incomplete);
  card.present = false;
  EXPECT_EQ(source.readRecoveryStep(), JournalResult::IoError);
  EXPECT_FALSE(source.available());
  EXPECT_EQ(card.handles, 0);
  card.present = true;
  ASSERT_EQ(source.beginReadRecovery(), JournalResult::Incomplete);
  card.files["/pages/000000.bin"].resize(18);
  EXPECT_EQ(source.readRecoveryStep(), JournalResult::RecoveryRequired);
  EXPECT_FALSE(source.available());
  EXPECT_EQ(card.handles, 0);
}
TEST(PageReadRecovery, EmptyExistingDirectoryAndPermanentCapAreDistinct) {
  card = {};
  card.files["/empty"] = "";
  PageJournal empty{"/empty", 2};
  ASSERT_EQ(empty.beginReadRecovery(), JournalResult::Incomplete);
  EXPECT_EQ(empty.readRecoveryStep(), JournalResult::Ok);
  EXPECT_TRUE(empty.available());
  EXPECT_EQ(empty.count(), 0u);
  PageJournal writer{"/cap", 2};
  ASSERT_EQ(writer.recover(), JournalResult::Ok);
  ASSERT_EQ(writer.append(event(0)), JournalResult::Ok);
  ASSERT_EQ(writer.append(event(1)), JournalResult::Ok);
  ASSERT_EQ(writer.append(event(2)), JournalResult::Capacity);
  card.files["/cap"] = "";
  card.readOnly = true;
  PageJournal capped{"/cap", 2};
  ASSERT_EQ(capped.beginReadRecovery(), JournalResult::Incomplete);
  ASSERT_EQ(capped.readRecoveryStep(), JournalResult::Ok);
  EXPECT_TRUE(capped.capped());
  EXPECT_EQ(capped.count(), 3u);
  PageEvent value;
  ASSERT_EQ(capped.read(2, value), JournalResult::Ok);
  EXPECT_EQ(value.flags, PageEvent::Gap);
}

TEST_F(PageJournalTest, ReadVersionEvidenceDoesNotLatchNativeReadsAfterExternalRestoration) {
  ASSERT_EQ(journal.append(event(0)), JournalResult::Ok);
  const auto original = card.files.at("/pages/000000.bin");
  card.files["/pages/000000.bin"][3] = '2';
  PageEvent value;
  EXPECT_EQ(journal.read(0, value), JournalResult::RecoveryRequired);
  EXPECT_TRUE(journal.unsupportedReadVersion());
  card.files["/pages/000000.bin"] = original;
  ASSERT_EQ(journal.read(0, value), JournalResult::Ok);
  EXPECT_EQ(value, event(0));
  card.files["/pages"] = "";
  ASSERT_EQ(journal.beginReadRecovery(), JournalResult::Incomplete);
  EXPECT_FALSE(journal.unsupportedReadVersion());
}
