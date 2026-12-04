#include <HalStorage.h>
#include <gtest/gtest.h>

#include "booksync/storage/ServiceChoice.h"
using namespace booksync::storage;
namespace {
constexpr PublishPaths paths{"/choice", "/choice.tmp", "/choice.bak"};
}
TEST(NativeServiceChoice, MissingIsLocalAndSelectedChoiceSurvivesRestart) {
  card = {};
  NativeServiceChoice choice(paths);
  uint16_t selected = 9;
  ASSERT_TRUE(choice.load(selected));
  EXPECT_EQ(selected, 0);
  ASSERT_TRUE(choice.save(1));
  card.restart();
  ASSERT_TRUE(choice.load(selected));
  EXPECT_EQ(selected, 1);
  ASSERT_TRUE(choice.save(0));
  card.restart();
  ASSERT_TRUE(choice.load(selected));
  EXPECT_EQ(selected, 0);
}
TEST(NativeServiceChoice, UnknownOrCorruptCurrentIsRetainedWithoutOverwriting) {
  card = {};
  NativeServiceChoice choice(paths);
  ASSERT_TRUE(choice.save(1));
  card.files[paths.current][4] = 2;
  const auto before = card.files;
  uint16_t selected = 9;
  EXPECT_FALSE(choice.load(selected));
  EXPECT_EQ(selected, 0);
  EXPECT_FALSE(choice.save(0));
  EXPECT_EQ(card.files, before);
}
TEST(NativeServiceChoice, EveryPowerCutLeavesOldOrNewCompleteChoice) {
  card = {};
  NativeServiceChoice choice(paths);
  ASSERT_TRUE(choice.save(0));
  const auto before = card.disk;
  card.events.clear();
  ASSERT_TRUE(choice.save(1));
  const auto operations = card.events.size();
  for (bool eager : {false, true})
    for (size_t cut = 0; cut < operations; ++cut) {
      SCOPED_TRACE(cut);
      card = {};
      card.disk = before;
      card.restart();
      card.eager = eager;
      card.stop = cut;
      EXPECT_THROW(choice.save(1), PowerCut);
      card.restart();
      uint16_t selected = 9;
      ASSERT_TRUE(choice.load(selected));
      EXPECT_LE(selected, 1);
    }
}

TEST(NativeServiceChoice, ImportedLoginSeedsOnlyAnAbsentChoice) {
  card = {};
  NativeServiceChoice choice(paths);
  uint16_t selected = 0;
  ASSERT_TRUE(choice.seedIfMissing(1));
  ASSERT_TRUE(choice.load(selected));
  EXPECT_EQ(selected, 1);
  ASSERT_TRUE(choice.save(0));
  ASSERT_TRUE(choice.seedIfMissing(1));
  ASSERT_TRUE(choice.load(selected));
  EXPECT_EQ(selected, 0);
  card.files[paths.current] = "damaged";
  const auto before = card.files;
  EXPECT_TRUE(choice.seedIfMissing(1));
  EXPECT_EQ(card.files, before);
}
TEST(NativeServiceChoice, PendingChoiceCannotBeReplacedByAnImportDefault) {
  card = {};
  card.files[paths.staging] = "pending";
  NativeServiceChoice choice(paths);
  const auto before = card.files;
  EXPECT_TRUE(choice.seedIfMissing(1));
  EXPECT_EQ(card.files, before);
}
