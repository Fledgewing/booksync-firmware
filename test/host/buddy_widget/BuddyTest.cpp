// SPDX-License-Identifier: GPL-3.0-or-later
#include <gtest/gtest.h>
#include "test/host/WidgetGeometryAssertions.h"

#include "booksync/services/widgets/Buddy.h"
#include "booksync/ui/widgets/Buddy.h"
using namespace booksync;
namespace {
constexpr int64_t Day = 20785;
StatsSnapshot saved(uint64_t seconds = 1440) {
  StatsSnapshot s;
  s.firstDay = Day - ReadingStats::Days + 1;
  s.nativeToday = {seconds, true};
  s.nativeTodayCoverage = {ReadingOrigin::ThisReader, {}, 0, 1795800000, true, false};
  return s;
}
BuddyProjection options() {
  BuddyProjection o;
  o.localDay = Day;
  o.dateKnown = true;
  return o;
}
}  // namespace
TEST(BuddyProjection, UsesOnlyProvenTimeOnThisReader) {
  auto s = saved();
  s.accountToday = {50000, true};
  s.today = {50000, true};
  s.streak = {100, true};
  s.target = {90000, true};
  BuddyWidget out;
  projectBuddyWidget(s, options(), out);
  EXPECT_EQ(out.state, StatsCardState::Ready);
  EXPECT_EQ(out.seconds, 1440u);
}
TEST(BuddyProjection, KnownZeroIsEmptyAndUnknownTimeIsNotSaved) {
  auto s = saved(0);
  BuddyWidget out;
  projectBuddyWidget(s, options(), out);
  EXPECT_EQ(out.state, StatsCardState::Empty);
  EXPECT_TRUE(out.timeKnown);
  EXPECT_EQ(out.seconds, 0u);
  s.nativeToday.known = false;
  projectBuddyWidget(s, options(), out);
  EXPECT_EQ(out.state, StatsCardState::NotSaved);
  EXPECT_FALSE(out.timeKnown);
}
TEST(BuddyProjection, PositiveSubMinuteReadingStillMeetsTheBuddy) {
  BuddyWidget out;
  projectBuddyWidget(saved(1), options(), out);
  EXPECT_EQ(out.state, StatsCardState::Ready);
  EXPECT_EQ(out.seconds, 1u);
}
TEST(BuddyProjection, AccountStatisticsCannotMasqueradeAsLocalActivity) {
  auto s = saved();
  s.nativeTodayCoverage.origin = ReadingOrigin::Account;
  BuddyWidget out;
  projectBuddyWidget(s, options(), out);
  EXPECT_EQ(out.state, StatsCardState::Unsupported);
  EXPECT_FALSE(out.timeKnown);
  s = saved();
  s.nativeTodayCoverage.saved = false;
  projectBuddyWidget(s, options(), out);
  EXPECT_EQ(out.state, StatsCardState::NotSaved);
}
TEST(BuddyProjection, UnknownClockAndAChangedLocalDayRetireTodaysCount) {
  auto o = options();
  o.dateKnown = false;
  BuddyWidget out;
  projectBuddyWidget(saved(), o, out);
  EXPECT_EQ(out.state, StatsCardState::NotSaved);
  o = options();
  ++o.localDay;
  projectBuddyWidget(saved(), o, out);
  EXPECT_EQ(out.state, StatsCardState::NotSaved);
  EXPECT_FALSE(out.timeKnown);
}
TEST(BuddyProjection, StaleKeepsASavedCountWithItsHistoricDayAndAge) {
  auto o = options();
  o.localDay += 2;
  o.stale = true;
  BuddyWidget out;
  projectBuddyWidget(saved(), o, out);
  EXPECT_EQ(out.state, StatsCardState::Ready);
  EXPECT_TRUE(out.stale);
  EXPECT_TRUE(out.ageKnown);
  EXPECT_EQ(out.ageDays, 2u);
  EXPECT_EQ(out.sourceDay, Day);
  EXPECT_EQ(out.seconds, 1440u);
}
TEST(BuddyProjection, ImpossibleDailyDurationsFailClosed) {
  BuddyWidget out;
  projectBuddyWidget(saved(86401), options(), out);
  EXPECT_EQ(out.state, StatsCardState::Unavailable);
  EXPECT_FALSE(out.timeKnown);
}
class BuddyStates : public testing::TestWithParam<StatsCardState> {};
TEST_P(BuddyStates, EachApprovedStateIsIndependentAndDoesNotRetainOldTime) {
  auto o = options();
  o.availability = GetParam();
  BuddyWidget out;
  projectBuddyWidget(saved(), o, out);
  EXPECT_EQ(out.state, GetParam());
  if (GetParam() != StatsCardState::Ready) {
    EXPECT_FALSE(out.timeKnown);
    EXPECT_EQ(out.seconds, 0u);
  }
}
INSTANTIATE_TEST_SUITE_P(Approved, BuddyStates,
                         testing::Values(StatsCardState::Ready, StatsCardState::Empty, StatsCardState::NotSaved,
                                         StatsCardState::Off, StatsCardState::Unsupported, StatsCardState::Unavailable,
                                         StatsCardState::Oversize));
TEST(BuddyDrawing, MainSizeKeepsTheStaticPetAndSavedFooterSeparate) {
  BuddyWidget v;
  auto o = options();
  o.stale = true;
  projectBuddyWidget(saved(), o, v);
  widgets::BuddyDrawing d;
  ASSERT_TRUE(widgets::Buddy::layoutBuddy(v, {220, 104, 16, false, true}, d));
  EXPECT_GT(d.owl.width, 0);
  EXPECT_GE(d.message.x, d.owl.x + d.owl.width);
  EXPECT_LE(d.owl.x + d.owl.width, d.time.x);
  EXPECT_LE(d.time.y + d.time.height, d.stale.y);
  EXPECT_EQ(d.retryTarget.width, 0);
}
TEST(BuddyDrawing, MalformedPayloadIsIsolatedFromReadyValues) {
  BuddyWidget v;
  projectBuddyWidget(saved(), options(), v);
  ++v.bytes;
  EXPECT_EQ(widgets::Buddy::buddyState(v), StatsCardState::Oversize);
  widgets::BuddyDrawing d;
  ASSERT_TRUE(widgets::Buddy::layoutBuddy(v, {224, 108, 16, false, false}, d));
  EXPECT_EQ(d.owl.width, 0);
  test::expectRetryBelowMessage({224,108,16,false,false}, d.message, d.retryTarget);
}
TEST(BuddyDrawing, X3AndSmallCardsHaveNoInvisibleRetryTarget) {
  BuddyWidget v;
  v.state = StatsCardState::Unavailable;
  widgets::BuddyDrawing d;
  EXPECT_FALSE(widgets::Buddy::layoutBuddy(v, {224, 108, 16, true, false}, d));
  EXPECT_EQ(d.retryTarget.width, 0);
  EXPECT_FALSE(widgets::Buddy::layoutBuddy(v, {224, 90, 16, false, true}, d));
  EXPECT_EQ(d.retryTarget.width, 0);
}
