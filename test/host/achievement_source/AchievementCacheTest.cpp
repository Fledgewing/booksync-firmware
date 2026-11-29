#include <gtest/gtest.h>

#include <cstring>
#include <memory>

#include "booksync/server/bookorbit/AchievementCache.h"
using namespace booksync;
namespace {
struct AchievementCacheTest : testing::Test {
  void SetUp() override { card = {}; }
  AchievementSummary saved() {
    AchievementSummary s;
    s.earned = 3;
    s.total = 12;
    s.availability = AchievementAvailability::Ready;
    std::strcpy(s.latest.data(), "Saved award");
    s.progressKnown = true;
    s.progress = 7;
    s.threshold = 10;
    return s;
  }
};
TEST_F(AchievementCacheTest, SavedFactsRoundTripWithoutAnyNetwork) {
  auto cache = std::make_unique<server::AchievementCache>("server-token", "account-token");
  auto source = saved();
  ASSERT_TRUE(cache->publish(source));
  source = {};
  AchievementSummary out;
  ASSERT_EQ(cache->load(out), AchievementAvailability::Ready);
  EXPECT_EQ(out.earned, 3);
  EXPECT_STREQ(out.latest.data(), "Saved award");
  EXPECT_EQ(card.handles, 0);
}
TEST_F(AchievementCacheTest, MissingCacheRemainsNotSavedAndReadOnly) {
  auto cache = std::make_unique<server::AchievementCache>("server-token", "account-token");
  card.readOnly = true;
  AchievementSummary out;
  EXPECT_EQ(cache->load(out), AchievementAvailability::NotSaved);
  EXPECT_TRUE(card.files.empty());
}
TEST_F(AchievementCacheTest, HashBucketCannotAuthorizeAForeignAccount) {
  auto a = std::make_unique<server::AchievementCache>("server-token", "account-one");
  auto b = std::make_unique<server::AchievementCache>("server-token", "account-two");
  ASSERT_TRUE(a->publish(saved()));
  card.files[b->currentPath()] = card.files[a->currentPath()];
  AchievementSummary out;
  EXPECT_EQ(b->load(out), AchievementAvailability::Unavailable);
  EXPECT_EQ(out.earned, 0);
}
TEST_F(AchievementCacheTest, CorruptRecordRetiresPreviousFacts) {
  auto cache = std::make_unique<server::AchievementCache>("server-token", "account-token");
  ASSERT_TRUE(cache->publish(saved()));
  card.files[cache->currentPath()][700] ^= 1;
  auto out = saved();
  EXPECT_EQ(cache->load(out), AchievementAvailability::Unavailable);
  EXPECT_EQ(out.earned, 0);
}
TEST_F(AchievementCacheTest, FutureFormatIsUnavailableAndNeverRepaired) {
  auto cache = std::make_unique<server::AchievementCache>("server-token", "account-token");
  ASSERT_TRUE(cache->publish(saved()));
  card.files[cache->currentPath()][3] = '2';
  const auto before = card.files;
  AchievementSummary out;
  EXPECT_EQ(cache->load(out), AchievementAvailability::Unavailable);
  EXPECT_EQ(card.files, before);
}
TEST_F(AchievementCacheTest, InvalidKnownCountsAreNeverPublished) {
  auto cache = std::make_unique<server::AchievementCache>("server-token", "account-token");
  auto s = saved();
  s.earned = 13;
  EXPECT_FALSE(cache->publish(s));
  EXPECT_TRUE(card.files.empty());
}
}  // namespace

TEST_F(AchievementCacheTest, ReplacingACachePublishesTheNewFacts) {
  auto cache = std::make_unique<server::AchievementCache>("server-token", "account-token");
  auto value = saved();
  ASSERT_TRUE(cache->publish(value));
  value.earned = 4;
  ASSERT_TRUE(cache->publish(value));
  AchievementSummary out;
  ASSERT_EQ(cache->load(out), AchievementAvailability::Ready);
  EXPECT_EQ(out.earned, 4);
}

TEST_F(AchievementCacheTest, ForeignBucketCanNeverBeOverwritten) {
  auto a = std::make_unique<server::AchievementCache>("server-token", "account-one");
  auto b = std::make_unique<server::AchievementCache>("server-token", "account-two");
  ASSERT_TRUE(a->publish(saved()));
  card.files[b->currentPath()] = card.files[a->currentPath()];
  const auto before = card.files;
  EXPECT_FALSE(b->publish(saved()));
  EXPECT_EQ(card.files, before);
}
