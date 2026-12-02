#include <gtest/gtest.h>
#include "test/host/WidgetGeometryAssertions.h"

#include "booksync/services/Layout.h"
#include "booksync/services/LayoutEditor.h"
#include "booksync/services/LayoutGeometry.h"
#include "booksync/ui/widgets/YearAgo.h"
using namespace booksync;
namespace {
YearAgoWidget known() {
  YearAgoWidget v;
  v.status.bytes = sizeof(v);
  v.status.state = PersonalCardState::Ready;
  v.status.origin = PersonalOrigin::ThisReader;
  v.status.total = 1;
  std::snprintf(v.book.title.data(), v.book.title.size(), "Saved reading");
  v.year = 2025;
  v.month = 11;
  v.day = 27;
  v.secondsKnown = v.daysKnown = v.stopKnown = true;
  v.seconds = 1080;
  v.days = 1;
  v.stop = 7;
  v.pages = 20;
  return v;
}
TEST(YearAgoValue, KnownNativeTimeAndStopKeepHistoricalEvidence) {
  auto v = known();
  EXPECT_EQ(widgets::YearAgo::datedState(v), PersonalCardState::Ready);
  EXPECT_EQ(widgets::YearAgo::historicalPercent(v), 35);
}
TEST(YearAgoValue, CurrentBookProgressCannotReplaceUnknownHistoricalStop) {
  auto v = known();
  v.stopKnown = false;
  v.book.readingKnown = true;
  v.book.page = 90;
  v.book.pages = 100;
  EXPECT_EQ(widgets::YearAgo::historicalPercent(v), 255);
  EXPECT_EQ(widgets::YearAgo::datedState(v), PersonalCardState::Ready);
}
TEST(YearAgoValue, KnownZeroFactsStayKnown) {
  auto v = known();
  v.seconds = v.days = v.stop = 0;
  EXPECT_EQ(widgets::YearAgo::datedState(v), PersonalCardState::Ready);
  EXPECT_EQ(widgets::YearAgo::historicalPercent(v), 0);
}
TEST(YearAgoValue, UnknownMetricsKeepTheirAbsence) {
  auto v = known();
  v.secondsKnown = v.daysKnown = v.stopKnown = false;
  EXPECT_EQ(widgets::YearAgo::datedState(v), PersonalCardState::Ready);
  EXPECT_EQ(widgets::YearAgo::historicalPercent(v), 255);
}
TEST(YearAgoValue, CompleteHistoricalStopHasNoDivisionOverflow) {
  auto v = known();
  v.stop = v.pages = UINT32_MAX;
  EXPECT_EQ(widgets::YearAgo::historicalPercent(v), 100);
}
TEST(YearAgoValue, StopBeyondProvenExtentIsRejected) {
  auto v = known();
  v.stop = 21;
  EXPECT_EQ(widgets::YearAgo::datedState(v), PersonalCardState::Unavailable);
}
TEST(YearAgoValue, UnknownExtentDoesNotGuessPercentage) {
  auto v = known();
  v.pages = 0;
  EXPECT_EQ(widgets::YearAgo::historicalPercent(v), 255);
  EXPECT_EQ(widgets::YearAgo::datedState(v), PersonalCardState::Ready);
}
TEST(YearAgoValue, LeapDayIsValidated) {
  auto v = known();
  v.month = 2;
  v.day = 29;
  EXPECT_EQ(widgets::YearAgo::datedState(v), PersonalCardState::Unavailable);
  v.year = 2024;
  EXPECT_EQ(widgets::YearAgo::datedState(v), PersonalCardState::Ready);
}
TEST(YearAgoValue, InvalidDateCannotShowAnInventedAnniversary) {
  for (auto month : {0, 13}) {
    auto v = known();
    v.month = month;
    EXPECT_EQ(widgets::YearAgo::datedState(v), PersonalCardState::Unavailable);
  }
  auto v = known();
  v.month = 4;
  v.day = 31;
  EXPECT_EQ(widgets::YearAgo::datedState(v), PersonalCardState::Unavailable);
}
TEST(YearAgoValue, MissingOrUnterminatedTitleIsNotReady) {
  auto v = known();
  v.book.title.fill('x');
  EXPECT_EQ(widgets::YearAgo::datedState(v), PersonalCardState::Unavailable);
  v.book.title.fill(0);
  EXPECT_EQ(widgets::YearAgo::datedState(v), PersonalCardState::Unavailable);
}
TEST(YearAgoValue, ExcessiveOrMalformedDataHasDistinctFailure) {
  auto v = known();
  v.status.bytes++;
  EXPECT_EQ(widgets::YearAgo::datedState(v), PersonalCardState::Oversize);
  v.status.bytes = 1;
  EXPECT_EQ(widgets::YearAgo::datedState(v), PersonalCardState::Unavailable);
}
TEST(YearAgoValue, UnknownOriginCannotAcquireSavedAuthority) {
  auto v = known();
  v.status.origin = PersonalOrigin::Unknown;
  EXPECT_EQ(widgets::YearAgo::datedState(v), PersonalCardState::Unavailable);
}
TEST(YearAgoLayout, OptionalLargerSizesAreNotInvented) {
  EXPECT_TRUE(supportedGeometry(WidgetKind::YearAgo, 1, 1));
  EXPECT_FALSE(supportedGeometry(WidgetKind::YearAgo, 2, 1));
  EXPECT_FALSE(supportedGeometry(WidgetKind::YearAgo, 2, 2));
}
TEST(YearAgoLayout, StaleAgeFitsWithoutCoveringTheSavedStop) {
  auto v = known();
  v.status.stale = true;
  widgets::YearAgoDrawing d;
  ASSERT_TRUE(widgets::YearAgo::layoutDated(v, {220, 104}, d));
  EXPECT_EQ(d.datedCaptionCell.y, 80);
  EXPECT_GE(d.stale.width, 86);
  EXPECT_LT(d.stale.y + d.stale.height, d.book.y);
  EXPECT_EQ(d.retryTarget.width, 0);
}
TEST(YearAgoLayout, UnsupportedSmallOrTextOnlyTilesExposeNoAction) {
  widgets::YearAgoDrawing d;
  auto v = known();
  EXPECT_FALSE(widgets::YearAgo::layoutDated(v, {220, 103}, d));
  EXPECT_FALSE(widgets::YearAgo::layoutDated(v, {179, 108}, d));
  EXPECT_FALSE(widgets::YearAgo::layoutDated(v, {220, 108, 0, true}, d));
  EXPECT_EQ(d.retryTarget.width, 0);
}
class YearAgoStates : public testing::TestWithParam<PersonalCardState> {};
TEST_P(YearAgoStates, IndependentSavedStatesFitMainSizeAndRetryOnlyErrors) {
  auto v = known();
  v.status.state = GetParam();
  widgets::YearAgoDrawing d;
  ASSERT_TRUE(widgets::YearAgo::layoutDated(v, {224, 108}, d));
  EXPECT_EQ(widgets::YearAgo::datedState(v), GetParam());
  const bool error = GetParam() == PersonalCardState::Oversize || GetParam() == PersonalCardState::Unavailable;
  EXPECT_EQ(d.retryTarget.height, error ? 40 : 0);
  if (error) test::expectRetryBelowMessage({224,108}, d.message, d.retryTarget);
}
INSTANTIATE_TEST_SUITE_P(Approved, YearAgoStates,
                         testing::Values(PersonalCardState::Ready, PersonalCardState::Empty,
                                         PersonalCardState::NotSaved, PersonalCardState::Off,
                                         PersonalCardState::Unsupported, PersonalCardState::Unavailable,
                                         PersonalCardState::Oversize));
}  // namespace
TEST(YearAgoValue, ValuesBeyondTheCompactMetricWidthBecomeExplicitlyOversize) {
  auto value = known();
  value.seconds = UINT64_MAX;
  EXPECT_EQ(widgets::YearAgo::datedState(value), PersonalCardState::Oversize);
  value = known();
  value.days = 10000;
  EXPECT_EQ(widgets::YearAgo::datedState(value), PersonalCardState::Oversize);
}

TEST(YearAgoValue, CapturedWholeBookFractionSurvivesUnknownEpubPage) {
  auto v = known();
  v.stopKnown = false;
  v.percentKnown = true;
  v.percent = 37;
  EXPECT_EQ(widgets::YearAgo::datedState(v), PersonalCardState::Ready);
  EXPECT_EQ(widgets::YearAgo::historicalPercent(v), 37);
  v.percent = 0;
  EXPECT_EQ(widgets::YearAgo::historicalPercent(v), 0);
}
TEST(YearAgoValue, ImpossibleCapturedPercentageIsUnavailable) {
  auto v = known();
  v.percentKnown = true;
  v.percent = 101;
  EXPECT_EQ(widgets::YearAgo::datedState(v), PersonalCardState::Unavailable);
}
