#include <HalStorage.h>
#include <gtest/gtest.h>

#include "booksync/services/Finish.h"
using namespace booksync;
namespace {
constexpr booksync::storage::PublishPaths Paths{"/completion", "/completion.tmp", "/completion.bak"};
struct Native : CompletionNative {
  bool finished = false, failBook = false, failTotals = false;
  uint32_t count = 7;
  unsigned effects = 0;
  bool book(const CompletionPlan& p) override {
    if (failBook) return false;
    finished = p.completed;
    return true;
  }
  bool totals(const CompletionPlan& p) override {
    if (failTotals || (count != p.beforeCount && count != p.afterCount)) return false;
    if (count != p.afterCount) ++effects;
    count = p.afterCount;
    return true;
  }
};
struct IncomingFinishTest : testing::Test {
  Native native;
  std::array<char, IncomingFinish::MaxBytes> bytes{};
  IncomingFinish finish{Paths, native, bytes.data(), bytes.size()};
  CompletionPlan plan;
  void SetUp() override {
    card = {};
    plan.cache = "/.crosspoint/epub_123";
    plan.beforeCount = 7;
    plan.afterCount = 8;
  }
};
}  // namespace
TEST_F(IncomingFinishTest, IncomingHasNoOutgoingPositionDependencyAndIsDurable) {
  ASSERT_TRUE(finish.apply(plan));
  EXPECT_TRUE(native.finished);
  EXPECT_EQ(native.count, 8u);
  EXPECT_EQ(native.effects, 1u);
  card.restart();
  EXPECT_TRUE(finish.recover());
  EXPECT_EQ(native.effects, 1u);
}
TEST_F(IncomingFinishTest, FailedTotalsKeepIntentAndRetryWithoutDoubleCounting) {
  native.failTotals = true;
  EXPECT_FALSE(finish.apply(plan));
  EXPECT_TRUE(native.finished);
  EXPECT_EQ(native.count, 7u);
  card.restart();
  native.failTotals = false;
  ASSERT_TRUE(finish.recover());
  EXPECT_EQ(native.count, 8u);
  EXPECT_EQ(native.effects, 1u);
  EXPECT_TRUE(finish.recover());
  EXPECT_EQ(native.effects, 1u);
}
TEST_F(IncomingFinishTest, EveryPublicationCutConvergesWithoutDuplicateEffects) {
  ASSERT_TRUE(finish.apply(plan));
  const auto operations = card.events.size();
  for (bool eager : {false, true})
    for (size_t cut = 0; cut < operations; ++cut) {
      card = {};
      card.eager = eager;
      native = {};
      card.stop = int(cut);
      try {
        (void)finish.apply(plan);
      } catch (const PowerCut&) {
      }
      card.restart();
      ASSERT_TRUE(finish.recover()) << cut;
      // A cut before intent publication has no native effect. Re-observation
      // can safely recreate that intent; an already applied intent is not resent.
      if (!native.finished) ASSERT_TRUE(finish.apply(plan)) << cut;
      EXPECT_TRUE(native.finished) << cut;
      EXPECT_EQ(native.count, 8u) << cut;
      EXPECT_EQ(native.effects, 1u) << cut;
    }
}
TEST_F(IncomingFinishTest, ConflictingTotalsNeverOverwriteANewerCounter) {
  native.failTotals = true;
  EXPECT_FALSE(finish.apply(plan));
  native.failTotals = false;
  native.count = 20;
  EXPECT_FALSE(finish.recover());
  EXPECT_EQ(native.count, 20u);
}
