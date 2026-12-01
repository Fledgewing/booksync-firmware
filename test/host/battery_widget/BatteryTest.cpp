// SPDX-License-Identifier: GPL-3.0-or-later
#include <gtest/gtest.h>

#include <limits>

#include "booksync/services/widgets/Battery.h"
#include "booksync/ui/widgets/Battery.h"
using namespace booksync;
namespace {
BatteryProjection live() {
  BatteryProjection o;
  o.percentage = 72;
  o.percentageKnown = o.clockKnown = true;
  o.now = 1795824000;
  return o;
}
BatteryEvidence saved() {
  BatteryEvidence v;
  v.saved = true;
  v.measured.reading = v.measured.standby = v.measured.timeLeft = v.measured.pctKnown = true;
  v.measured.readingPctH = 4;
  v.measured.standbyPctH = 0.5;
  v.measured.timeLeftH = 54;
  v.measured.pct = 72;
  return v;
}
}  // namespace
TEST(BatteryProjection, MeasuredRatesProduceConditionalReadingStandbyAndUsualValues) {
  BatteryWidgetValue out;
  projectBatteryWidget(saved(), live(), out);
  EXPECT_EQ(out.state, StatsCardState::Ready);
  EXPECT_EQ(out.percentage, 72);
  EXPECT_EQ(out.readingRemaining.value, 18u * 3600);
  EXPECT_EQ(out.standbyRemaining.value, 144u * 3600);
  EXPECT_EQ(out.usualSeconds.value, 54u * 3600);
  EXPECT_EQ(out.readingRate.value, 400u);
  EXPECT_EQ(out.standbyRate.value, 50u);
}
TEST(BatteryProjection, KnownZeroStaysZeroAndUnknownTelemetryStaysMissing) {
  auto o = live();
  o.percentage = 0;
  auto s = saved();
  s.measured.pct = 0;
  s.measured.timeLeftH = 0;
  BatteryWidgetValue out;
  projectBatteryWidget(s, o, out);
  EXPECT_EQ(out.state, StatsCardState::Ready);
  EXPECT_TRUE(out.percentageKnown);
  EXPECT_TRUE(out.readingRemaining.known);
  EXPECT_EQ(out.readingRemaining.value, 0u);
  o.percentageKnown = false;
  projectBatteryWidget({}, o, out);
  EXPECT_EQ(out.state, StatsCardState::NotSaved);
  projectBatteryWidget(s, o, out);
  EXPECT_EQ(out.state, StatsCardState::Empty);
}
TEST(BatteryProjection, MissingMeasurementsStillShowOnlyProvenLivePercentage) {
  BatteryWidgetValue out;
  projectBatteryWidget({}, live(), out);
  EXPECT_EQ(out.state, StatsCardState::Ready);
  EXPECT_TRUE(out.percentageKnown);
  EXPECT_FALSE(out.usualSeconds.known);
  EXPECT_FALSE(out.readingRate.known);
}
TEST(BatteryProjection, ChangedPercentageCannotBorrowTheOldUsualEstimate) {
  auto o = live();
  o.percentage = 71;
  BatteryWidgetValue out;
  projectBatteryWidget(saved(), o, out);
  EXPECT_FALSE(out.usualSeconds.known);
  EXPECT_TRUE(out.readingRemaining.known);
}
TEST(BatteryProjection, ChargingAndUnknownClockCannotPromiseTimeRemaining) {
  for (unsigned i = 0; i < 2; ++i) {
    auto o = live();
    o.charging = i == 0;
    o.clockKnown = i == 0;
    BatteryWidgetValue out;
    projectBatteryWidget(saved(), o, out);
    EXPECT_EQ(out.state, StatsCardState::Ready);
    EXPECT_FALSE(out.usualSeconds.known);
    EXPECT_FALSE(out.readingRemaining.known);
    EXPECT_FALSE(out.standbyRemaining.known);
  }
}
TEST(BatteryProjection, InvalidRatesDoNotInventEstimates) {
  for (float rate : {0.f, -1.f, std::numeric_limits<float>::infinity(), std::numeric_limits<float>::quiet_NaN()}) {
    auto s = saved();
    s.measured.readingPctH = s.measured.standbyPctH = rate;
    s.measured.timeLeftH = rate;
    BatteryWidgetValue out;
    projectBatteryWidget(s, live(), out);
    EXPECT_FALSE(out.readingRemaining.known);
    EXPECT_FALSE(out.standbyRemaining.known);
    EXPECT_FALSE(out.usualSeconds.known);
  }
}
TEST(BatteryProjection, WeeklyDropAndChargeAgeRequireIndependentProof) {
  auto s = saved();
  s.weekKnown = true;
  s.weekUsedHundredths = 1234;
  s.lastChargeKnown = true;
  s.lastChargeUtc = live().now - 6 * 86400;
  BatteryWidgetValue out;
  projectBatteryWidget(s, live(), out);
  EXPECT_EQ(out.weekUsed.value, 1234u);
  EXPECT_EQ(out.lastChargeAge.value, 6u * 86400);
  s.weekKnown = s.lastChargeKnown = false;
  projectBatteryWidget(s, live(), out);
  EXPECT_FALSE(out.weekUsed.known);
  EXPECT_FALSE(out.lastChargeAge.known);
}
TEST(BatteryProjection, FutureChargeAndAbsurdDurationsStayUnknown) {
  auto s = saved();
  s.lastChargeKnown = true;
  s.lastChargeUtc = live().now + 1;
  s.measured.timeLeftH = 1e20f;
  BatteryWidgetValue out;
  projectBatteryWidget(s, live(), out);
  EXPECT_FALSE(out.lastChargeAge.known);
  EXPECT_FALSE(out.usualSeconds.known);
}
TEST(BatteryProjection, UnsupportedAndInvalidPercentageCannotMasqueradeAsEmpty) {
  auto o = live();
  o.supported = false;
  BatteryWidgetValue out;
  projectBatteryWidget(saved(), o, out);
  EXPECT_EQ(out.state, StatsCardState::Unsupported);
  o = live();
  o.percentage = 101;
  projectBatteryWidget(saved(), o, out);
  EXPECT_EQ(out.state, StatsCardState::Unavailable);
}
TEST(BatteryProjection, StaleKeepsKnownValuesWithOnlyProvenAge) {
  auto o = live();
  o.stale = o.ageKnown = true;
  o.ageDays = 2;
  BatteryWidgetValue out;
  projectBatteryWidget(saved(), o, out);
  EXPECT_EQ(out.percentage, 72);
  EXPECT_EQ(out.ageDays, 2u);
  EXPECT_TRUE(out.stale);
  o.ageKnown = false;
  projectBatteryWidget(saved(), o, out);
  EXPECT_FALSE(out.ageKnown);
  EXPECT_EQ(out.ageDays, 0u);
}
class BatteryStates : public testing::TestWithParam<StatsCardState> {};
TEST_P(BatteryStates, IndependentStatesRetireAllPreviousMeasurements) {
  auto o = live();
  o.availability = GetParam();
  BatteryWidgetValue out;
  projectBatteryWidget(saved(), o, out);
  EXPECT_EQ(out.state, GetParam());
  if (GetParam() != StatsCardState::Ready) {
    EXPECT_FALSE(out.percentageKnown);
    EXPECT_FALSE(out.usualSeconds.known);
  }
}
INSTANTIATE_TEST_SUITE_P(Approved, BatteryStates,
                         testing::Values(StatsCardState::Ready, StatsCardState::Empty, StatsCardState::NotSaved,
                                         StatsCardState::Off, StatsCardState::Unsupported, StatsCardState::Unavailable,
                                         StatsCardState::Oversize));
TEST(BatteryDrawing, MainSizeComesBeforeOptionalDetailedSize) {
  BatteryWidgetValue out;
  projectBatteryWidget(saved(), live(), out);
  widgets::BatteryDrawing d;
  ASSERT_TRUE(widgets::Battery::layoutBattery(out, {220, 104, 16, false, true}, d));
  EXPECT_FALSE(d.expanded);
  EXPECT_EQ(d.details.width, 0);
  ASSERT_TRUE(widgets::Battery::layoutBattery(out, {456, 224, 16, false, false}, d));
  EXPECT_TRUE(d.expanded);
  EXPECT_LE(d.details.y + d.details.height, 224);
}
TEST(BatteryDrawing, X3SmallAndMalformedPayloadsCannotCreateInvisibleRetry) {
  BatteryWidgetValue out;
  projectBatteryWidget(saved(), live(), out);
  ++out.bytes;
  EXPECT_EQ(widgets::Battery::batteryCardState(out), StatsCardState::Oversize);
  widgets::BatteryDrawing d;
  EXPECT_FALSE(widgets::Battery::layoutBattery(out, {224, 108, 16, true, true}, d));
  EXPECT_EQ(d.retryTarget.width, 0);
  EXPECT_FALSE(widgets::Battery::layoutBattery(out, {224, 90, 16, false, false}, d));
  EXPECT_EQ(d.retryTarget.height, 0);
}

TEST(BatteryProjection, ChargingKeepsIndependentHistoricalFactsWithoutRemainingTime) {
  auto s = saved();
  s.weekKnown = s.lastChargeKnown = true;
  s.weekUsedHundredths = 1234;
  s.lastChargeUtc = live().now;
  s.lastChargeLocalKnown = true;
  s.lastChargeLocal = {2026, 11, 28, 6, 9, 10, 0};
  auto o = live();
  o.charging = true;
  BatteryWidgetValue out;
  projectBatteryWidget(s, o, out);
  EXPECT_TRUE(out.weekUsed.known);
  EXPECT_TRUE(out.lastChargeAge.known);
  EXPECT_EQ(out.lastChargeAge.value, 0u);
  EXPECT_TRUE(out.lastChargeLocalKnown);
  EXPECT_EQ(out.lastChargeHour, 9);
  EXPECT_FALSE(out.usualSeconds.known);
  EXPECT_FALSE(out.readingRemaining.known);
}
TEST(BatteryProjection, HistoricClockCaptionRequiresItsOwnNormalizedProof) {
  auto s = saved();
  s.lastChargeKnown = true;
  s.lastChargeUtc = live().now - 60;
  s.lastChargeLocalKnown = true;
  s.lastChargeLocal.hour = 24;
  BatteryWidgetValue out;
  projectBatteryWidget(s, live(), out);
  EXPECT_TRUE(out.lastChargeAge.known);
  EXPECT_FALSE(out.lastChargeLocalKnown);
  auto o = live();
  o.clockKnown = false;
  projectBatteryWidget(s, o, out);
  EXPECT_FALSE(out.lastChargeAge.known);
  EXPECT_FALSE(out.lastChargeLocalKnown);
}

TEST(BatteryProjection, UnknownPowerLeavesMeasuredRatesButNeverInventsBatteryOnlyTime) {
  auto o = live();
  o.powerKnown = false;
  BatteryWidgetValue out;
  projectBatteryWidget(saved(), o, out);
  EXPECT_TRUE(out.readingRate.known);
  EXPECT_TRUE(out.standbyRate.known);
  EXPECT_FALSE(out.usualSeconds.known);
  EXPECT_FALSE(out.readingRemaining.known);
  EXPECT_FALSE(out.standbyRemaining.known);
}

TEST(BatteryDrawing, InvalidHistoricClockAndUnboundedValuesAreIsolatedBeforePaint) {
  BatteryWidgetValue out;
  projectBatteryWidget(saved(), live(), out);
  out.lastChargeLocalKnown = true;
  out.lastChargeWeekday = 255;
  EXPECT_EQ(widgets::Battery::batteryCardState(out), StatsCardState::Unavailable);
  out.lastChargeLocalKnown = false;
  out.readingRemaining = {UINT64_MAX, true};
  EXPECT_EQ(widgets::Battery::batteryCardState(out), StatsCardState::Unavailable);
}

TEST(BatteryDrawing, SavedCustomGridsKeepTheRequestedSizeAndCannotExposeAnUndrawnRetry) {
  BatteryWidgetValue out;
  projectBatteryWidget(saved(), live(), out);
  widgets::BatteryDrawing d;
  EXPECT_FALSE(widgets::Battery::layoutBattery(out, {448, 184, 16, false, true, 1, 2, 2}, d));
  EXPECT_EQ(d.retryTarget.width, 0);
  ASSERT_TRUE(widgets::Battery::layoutBattery(out, {448, 104, 16, false, false, 1, 1, 1}, d));
  EXPECT_FALSE(d.expanded);
  EXPECT_FALSE(widgets::Battery::layoutBattery(out, {448, 104, 16, false, true, 1, 2, 1}, d));
}

TEST(BatteryDrawing, ContradictoryKnownZeroEstimateCannotReachPaint) {
  BatteryWidgetValue out;
  projectBatteryWidget(saved(), live(), out);
  out.percentage = 0;
  EXPECT_EQ(widgets::Battery::batteryCardState(out), StatsCardState::Unavailable);
  out.usualSeconds = {0, true};
  out.readingRemaining = {0, true};
  out.standbyRemaining = {0, true};
  EXPECT_EQ(widgets::Battery::batteryCardState(out), StatsCardState::Ready);
}

TEST(BatteryGeometry, ExpandedMetricsUseApprovedRowsAndRetainSource) {
  BatteryWidgetValue value;
  value.state = StatsCardState::Ready;
  value.percentageKnown = true;
  value.percentage = 72;
  widgets::BatteryDrawing d;
  ASSERT_TRUE(widgets::Battery::layoutBattery(value, {456, 224}, d));
  EXPECT_EQ(d.source.y, 109);
  EXPECT_EQ(d.details.y, 47);
  EXPECT_EQ(d.details.height, 125);
  EXPECT_EQ(d.lastCharge.y, 182);
}

TEST(BatteryGeometry, CompactAgeDoesNotMoveTheEstimateOrSource) {
  BatteryWidgetValue value;
  value.state = StatsCardState::Ready;
  value.percentageKnown = true;
  value.percentage = 72;
  widgets::BatteryDrawing ready, stale;
  ASSERT_TRUE(widgets::Battery::layoutBattery(value, {224, 108}, ready));
  value.stale = true;
  ASSERT_TRUE(widgets::Battery::layoutBattery(value, {224, 108}, stale));
  EXPECT_EQ(ready.estimate.y, stale.estimate.y);
  EXPECT_EQ(ready.source.y, stale.source.y);
  EXPECT_LT(stale.saved.y + stale.saved.height, stale.gauge.y);
  EXPECT_GE(stale.saved.width, 90);
}
