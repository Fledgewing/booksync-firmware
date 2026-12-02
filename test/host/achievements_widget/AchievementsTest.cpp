#include <gtest/gtest.h>
#include "test/host/WidgetGeometryAssertions.h"

#include <cstring>

#include "booksync/services/widgets/Achievements.h"
#include "booksync/ui/widgets/Achievements.h"
using namespace booksync;
namespace {
AchievementSummary saved() {
  AchievementSummary v;
  v.availability = AchievementAvailability::Ready;
  v.earned = 3;
  v.total = 12;
  std::strcpy(v.latest.data(), "A steady week");
  std::strcpy(v.next.data(), "Ten reading days");
  v.progressKnown = true;
  v.progress = 7;
  v.threshold = 10;
  return v;
}
TEST(Achievements, OnlySavedAccountFactsSupplyTheCard) {
  auto s = saved();
  AchievementWidget out;
  projectAchievements(s, {7, 3}, {}, false, out);
  EXPECT_EQ(out.status.state, TimeCardState::Ready);
  EXPECT_EQ(out.earned, 3);
  EXPECT_EQ(out.total, 12);
  EXPECT_EQ(out.account.owner, 7);
  EXPECT_FALSE(out.dateKnown);
  EXPECT_EQ(out.unit, AchievementUnit::Unknown);
  EXPECT_TRUE(out.progressKnown);
}
TEST(Achievements, KnownZeroIsDistinctFromAnEmptySummary) {
  auto s = saved();
  s.earned = 0;
  AchievementWidget out;
  projectAchievements(s, {7, 3}, {}, false, out);
  EXPECT_EQ(out.status.state, TimeCardState::Ready);
  EXPECT_EQ(out.earned, 0);
  s.total = 0;
  s.availability = AchievementAvailability::Empty;
  projectAchievements(s, {7, 3}, {}, false, out);
  EXPECT_EQ(out.status.state, TimeCardState::Empty);
}
TEST(Achievements, UnownedSummaryCannotImpersonateAnAccount) {
  AchievementWidget out;
  projectAchievements(saved(), {}, {}, false, out);
  EXPECT_EQ(out.status.state, TimeCardState::NotSaved);
  EXPECT_EQ(out.earned, 0);
}
TEST(Achievements, UnknownClockNeverInventsAnAwardDate) {
  auto s = saved();
  std::strcpy(s.awardedAt.data(), "2026-11-24T12:00:00Z");
  AchievementWidget out;
  projectAchievements(s, {7, 3}, {}, false, out);
  EXPECT_FALSE(out.dateKnown);
}
TEST(Achievements, ImpossibleCountsAreUnavailable) {
  auto s = saved();
  s.earned = 13;
  AchievementWidget out;
  projectAchievements(s, {7, 3}, {}, false, out);
  EXPECT_EQ(out.status.state, TimeCardState::Unavailable);
  EXPECT_EQ(out.earned, 0);
}
TEST(Achievements, IncompleteProgressNeverBecomesZeroProgress) {
  auto s = saved();
  s.progressKnown = false;
  AchievementWidget out;
  projectAchievements(s, {7, 3}, {}, false, out);
  EXPECT_FALSE(out.progressKnown);
}
TEST(Achievements, FractionalSavedProgressHasAnIndependentMeter) {
  AchievementWidget v;
  v.status.state = TimeCardState::Ready;
  v.account = {7, 3};
  v.total = 12;
  v.progressKnown = true;
  v.progress = 1.5;
  v.threshold = 2.5;
  widgets::AchievementDrawing drawing;
  ASSERT_TRUE(widgets::Achievements::layoutAwards(v, {448, 104}, drawing));
  EXPECT_EQ(drawing.fillPercent, 60);
}
TEST(Achievements, StaleKnownFactsRemainVisible) {
  AchievementWidget out;
  projectAchievements(saved(), {7, 3}, {}, true, out);
  EXPECT_EQ(out.status.state, TimeCardState::Ready);
  EXPECT_EQ(out.earned, 3);
  EXPECT_TRUE(out.status.stale);
  EXPECT_FALSE(out.ageKnown);
}
class AwardStates : public testing::TestWithParam<AchievementAvailability> {};
TEST_P(AwardStates, EachStateRetiresThePreviousAccountFacts) {
  AchievementWidget out;
  projectAchievements(saved(), {7, 3}, {}, false, out);
  auto missing = AchievementSummary{};
  missing.availability = GetParam();
  projectAchievements(missing, {7, 3}, {}, false, out);
  EXPECT_NE(out.status.state, TimeCardState::Ready);
  EXPECT_EQ(out.earned, 0);
  widgets::AchievementDrawing drawing;
  ASSERT_TRUE(widgets::Achievements::layoutAwards(out, {448, 104}, drawing));
  const bool error = out.status.state == TimeCardState::Unavailable || out.status.state == TimeCardState::Oversize;
  EXPECT_EQ(drawing.retryTarget.height, error ? 40 : 0);
  if (error) test::expectRetryBelowMessage({448,104}, drawing.message, drawing.retryTarget);
}
INSTANTIATE_TEST_SUITE_P(Independent, AwardStates,
                         testing::Values(AchievementAvailability::NotSaved, AchievementAvailability::Empty,
                                         AchievementAvailability::Off, AchievementAvailability::Unsupported,
                                         AchievementAvailability::Unavailable, AchievementAvailability::Oversize));
TEST(AchievementGeometry, MainSizeAndX3NeverHaveInvisibleActions) {
  auto s = saved();
  AchievementWidget out;
  projectAchievements(s, {7, 3}, {}, false, out);
  widgets::AchievementDrawing d;
  EXPECT_TRUE(widgets::Achievements::layoutAwards(out, {448, 104}, d));
  EXPECT_EQ(d.retryTarget.width, 0);
  EXPECT_FALSE(widgets::Achievements::layoutAwards(out, {224, 104}, d));
  EXPECT_FALSE(widgets::Achievements::layoutAwards(out, {448, 90}, d));
  WidgetBox x3{448, 104};
  x3.textOnly = true;
  EXPECT_FALSE(widgets::Achievements::layoutAwards(out, x3, d));
}
}  // namespace

TEST(AchievementGeometry, LargeInlineCountsBecomeExplicitlyOversize) {
  AchievementWidget value;
  value.status.state = TimeCardState::Ready;
  value.account = {7, 3};
  value.earned = 999;
  value.total = 9999;
  EXPECT_EQ(widgets::Achievements::awardState(value), TimeCardState::Oversize);
}
#include <cstdlib>
#include <ctime>

#include "booksync/services/Layout.h"
#include "booksync/services/LayoutEditor.h"
#include "booksync/services/LayoutGeometry.h"
struct AwardDateTest : testing::Test {
  std::string previous;
  bool had = false;
  void SetUp() override {
    if (auto* p = std::getenv("TZ")) {
      previous = p;
      had = true;
    }
    setenv("TZ", "UTC0", 1);
    tzset();
  }
  void TearDown() override {
    if (had)
      setenv("TZ", previous.c_str(), 1);
    else
      unsetenv("TZ");
    tzset();
  }
};
TEST_F(AwardDateTest, ValidSavedTimestampUsesKnownClockCalendar) {
  auto source = saved();
  std::strcpy(source.awardedAt.data(), "2026-11-24T12:00:00Z");
  AchievementWidget out;
  projectAchievements(source, {7, 3}, {ClockEvidence::Synchronized, 1795867200, 0, {2026, 11, 28, 6, 12, 0, 0}}, false,
                      out);
  EXPECT_TRUE(out.dateKnown);
  EXPECT_EQ(out.year, 2026);
  EXPECT_EQ(out.month, 11);
  EXPECT_EQ(out.day, 24);
}
TEST_F(AwardDateTest, ImpossibleAndTrailingDatesStayUnknown) {
  for (auto* stamp : {"2026-02-30T12:00:00Z", "2026-11-24T12:00:00Z trailing", "2026-11-24"}) {
    auto source = saved();
    std::strcpy(source.awardedAt.data(), stamp);
    AchievementWidget out;
    projectAchievements(source, {7, 3}, {ClockEvidence::Synchronized, 1795867200, 0, {2026, 11, 28, 6, 12, 0, 0}},
                        false, out);
    EXPECT_FALSE(out.dateKnown);
    EXPECT_EQ(out.status.state, TimeCardState::Ready);
  }
}
TEST_F(AwardDateTest, SavedAgeNeedsAnActualKnownTimestamp) {
  auto source = saved();
  source.snapshotAt = 1795694400;
  AchievementWidget out;
  projectAchievements(source, {7, 3}, {ClockEvidence::Synchronized, 1795867200, 0, {2026, 11, 28, 6, 12, 0, 0}}, true,
                      out);
  EXPECT_TRUE(out.ageKnown);
  EXPECT_EQ(out.status.ageDays, 2);
  source.snapshotAt = 1795867201;
  projectAchievements(source, {7, 3}, {ClockEvidence::Synchronized, 1795867200, 0, {2026, 11, 28, 6, 12, 0, 0}}, true,
                      out);
  EXPECT_FALSE(out.ageKnown);
}
TEST(AwardLayout, OnlyTheApprovedWideSizeIsInstalled) {
  EXPECT_TRUE(supportedGeometry(WidgetKind::Achievements, 2, 1));
  EXPECT_FALSE(supportedGeometry(WidgetKind::Achievements, 1, 1));
  EXPECT_FALSE(supportedGeometry(WidgetKind::Achievements, 2, 2));
  WidgetKind kind{};
  EXPECT_TRUE(Layout::installedKind("achievements", false, kind));
  EXPECT_EQ(kind, WidgetKind::Achievements);
  EXPECT_FALSE(Layout::installedKind("achievements", true, kind));
}

TEST(AchievementGeometry, ApprovedGridAndMeterDoNotMoveWhenAgeAppears) {
  // Pinned mockup: 75px earned column, 16px gaps, then 1fr / 1.2fr.
  // DOM bounds at 456px: latest x102, next/bar x266.625, bar y79.75.
  for (bool stale : {false, true}) {
    AchievementWidget value;
    value.status.state = TimeCardState::Ready;
    value.status.stale = stale;
    value.account = {7, 3};
    value.earned = 3;
    value.total = 12;
    value.progressKnown = true;
    value.progress = 7;
    value.threshold = 10;
    widgets::AchievementDrawing d;
    ASSERT_TRUE(widgets::Achievements::layoutAwards(value, {456, 108}, d));
    EXPECT_EQ(d.earnedCell.width, 75);
    EXPECT_NEAR(d.latestCell.x, 102, 1);
    EXPECT_NEAR(d.nextCell.x, 267, 1);
    EXPECT_EQ(d.trackCell.x, d.nextCell.x);
    EXPECT_NEAR(d.trackCell.width, 178, 2);
    EXPECT_EQ(d.trackCell.y, 80);
    EXPECT_EQ(d.fillPercent, 70);
  }
}
