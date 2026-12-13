#include <HalStorage.h>
#include <gtest/gtest.h>

#include "booksync/storage/BatteryJournal.h"
#include "booksync/storage/PageJournal.h"
#include "booksync/storage/SegmentSlots.h"
using namespace booksync::storage;
namespace {
// Recovery used to probe all 782 page-history slots (~4000 SD lookups, ~6 s on
// device) at every sync start while the UI waited on the SD bus. A directory
// walk now bounds the probe to the slots actually present.
constexpr uint32_t FullProbe = 782 * 4;
PageEvent event(uint32_t n) {
  PageEvent e;
  e.open = 1;
  e.start = 1700000000 + n;
  e.ordinal = n + 1;
  e.seconds = 30;
  e.page = 1;
  e.pages = 10;
  e.fraction = 1;
  e.scale = 10;
  return e;
}
void writePages(uint32_t rows) {
  PageJournal pages{"/pages"};
  ASSERT_EQ(pages.recover(), JournalResult::Ok);
  for (uint32_t i = 0; i < rows; ++i) ASSERT_EQ(pages.append(event(i)), JournalResult::Ok);
}
uint64_t recoverLookups(JournalResult expected, uint32_t rows) {
  PageJournal pages{"/pages"};
  card.lookups = 0;
  EXPECT_EQ(pages.recover(), expected);
  if (expected == JournalResult::Ok) EXPECT_EQ(pages.count(), rows);
  return card.lookups;
}
uint64_t readRecoverLookups(JournalResult expected, uint32_t rows) {
  PageJournal pages{"/pages"};
  card.lookups = 0;
  auto result = pages.beginReadRecovery();
  while (result == JournalResult::Incomplete) result = pages.readRecoveryStep();
  EXPECT_EQ(result, expected);
  if (expected == JournalResult::Ok) EXPECT_EQ(pages.count(), rows);
  return card.lookups;
}
class SegmentSlots : public testing::Test {
 protected:
  void SetUp() override {
    card = {};
    card.recordEvents = false;
    card.directories.insert("/pages");
    card.directories.insert("/battery");
  }
};
}  // namespace
TEST_F(SegmentSlots, CountsOnePastHighestSlotFile) {
  EXPECT_EQ(segmentSlotsInUse("/pages", 782), 0u);
  card.files["/pages/000002.bin.bak"] = "x";
  card.files["/pages/000000.bin"] = "x";
  card.files["/pages/notes.txt"] = "x";
  EXPECT_EQ(segmentSlotsInUse("/pages", 782), 3u);
  card.files["/pages/000900.bin"] = "x";  // Past the cap clamps to the full probe.
  EXPECT_EQ(segmentSlotsInUse("/pages", 782), 782u);
}
TEST_F(SegmentSlots, UnlistableDirectoryFallsBackToFullProbe) {
  card.directories.clear();
  EXPECT_EQ(segmentSlotsInUse("/pages", 782), 782u);
}
TEST_F(SegmentSlots, PageRecoveryProbesOnlyPresentSlots) {
  writePages(130);
  const auto bounded = recoverLookups(JournalResult::Ok, 130);
  const auto boundedRead = readRecoverLookups(JournalResult::Ok, 130);
  EXPECT_LT(bounded, 64u);
  EXPECT_LT(boundedRead, 64u);
  // An unlistable directory still exists: same answer from the old full probe.
  card.directories.clear();
  card.files["/pages"] = "";
  EXPECT_GT(recoverLookups(JournalResult::Ok, 130), FullProbe);
  EXPECT_GT(readRecoverLookups(JournalResult::Ok, 130), FullProbe);
}
TEST_F(SegmentSlots, EmptyPageJournalRecoversWithoutProbing) {
  EXPECT_LT(recoverLookups(JournalResult::Ok, 0), 16u);
  EXPECT_LT(readRecoverLookups(JournalResult::Ok, 0), 16u);
}
TEST_F(SegmentSlots, LaterSegmentAfterHoleStillRequiresRecovery) {
  writePages(130);
  card.files["/pages/000007.bin"] = card.files.at("/pages/000000.bin");
  recoverLookups(JournalResult::RecoveryRequired, 0);
  readRecoverLookups(JournalResult::RecoveryRequired, 0);
}
TEST_F(SegmentSlots, EmptyBatteryJournalRecoversWithoutProbing) {
  BatteryJournal battery{"/battery"};
  card.lookups = 0;
  EXPECT_EQ(battery.recover(), JournalResult::Ok);
  EXPECT_EQ(battery.count(), 0u);
  EXPECT_LT(card.lookups, 16u);
}
