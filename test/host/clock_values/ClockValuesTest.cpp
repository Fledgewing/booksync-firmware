#include <gtest/gtest.h>
#include <limits>
#include "booksync/system/ClockLabel.h"
#include <ctime>
#include <cstdlib>
#include <CrossPointSettings.h>
#include "booksync/services/Clock.h"
#include "booksync/system/ClockRuntime.h"
TestClockSettings testClockSettings;
booksync::ClockStatus publishedClock;
namespace booksync { void publishClockStatus(ClockStatus value){publishedClock=value;} }
time_t testClockEpoch=1796540040;
extern "C" time_t time(time_t* out)
#if defined(__linux__)
noexcept
#endif
{ if(out)*out=testClockEpoch;return testClockEpoch; }
using namespace booksync;
// Independent UTC fixtures: 2026-11-27 14:32:00 and 2028-02-29 00:00:00.
constexpr int64_t November = 1795789920, Leap = 1835395200;
TEST(ClockValues, UnknownNeverPublishesPlausibleNativeFloor) {
  const auto value = projectClock(ClockEvidence::Unknown, November, {2026, 11, 27, 0, 14, 32, 0});
  EXPECT_FALSE(value.known()); EXPECT_FALSE(value.hasDateTime()); EXPECT_EQ(value.utcSeconds, 0);
  EXPECT_EQ(value.local.year, 0);
}
TEST(ClockValues, EveryKnownProvenanceRetainsUtcAndLocalCalendar) {
  for (auto evidence : {ClockEvidence::Synchronized, ClockEvidence::LiveRtc, ClockEvidence::Retained}) {
    const auto value = projectClock(evidence, November, {2026, 11, 27, 0, 14, 32, 0});
    EXPECT_EQ(value.evidence, evidence); EXPECT_TRUE(value.hasDateTime()); EXPECT_EQ(value.utcSeconds, November);
    EXPECT_EQ(value.local.weekday, 5); EXPECT_EQ(value.utcOffsetSeconds, 0);
  }
}
TEST(ClockValues, KnownMidnightIsNotAbsence) {
  const auto value = projectClock(ClockEvidence::LiveRtc, Leap, {2028, 2, 29});
  EXPECT_TRUE(value.hasDateTime()); EXPECT_EQ(value.local.hour, 0); EXPECT_EQ(value.local.weekday, 2);
}
TEST(ClockValues, PositiveNegativeAndFractionalTimezoneOffsetsRemainExplicit) {
  const auto west = projectClock(ClockEvidence::Synchronized, November, {2026, 11, 27, 0, 6, 32, 0});
  EXPECT_EQ(west.utcOffsetSeconds, -28800); EXPECT_TRUE(west.hasDateTime());
  const auto east = projectClock(ClockEvidence::Synchronized, November, {2026, 11, 27, 0, 20, 17, 0});
  EXPECT_EQ(east.utcOffsetSeconds, 20700); EXPECT_TRUE(east.hasDateTime());
}
TEST(ClockValues, DateBoundaryAndChangedOffsetAreReprojected) {
  const auto a = projectClock(ClockEvidence::Retained, Leap, {2028, 2, 28, 0, 16, 0, 0});
  const auto b = projectClock(ClockEvidence::Retained, Leap, {2028, 2, 28, 0, 17, 0, 0});
  EXPECT_EQ(a.local.weekday, 1); EXPECT_EQ(a.utcOffsetSeconds, -28800); EXPECT_EQ(b.utcOffsetSeconds, -25200);
  EXPECT_NE(a.utcOffsetSeconds, b.utcOffsetSeconds);
}
TEST(ClockValues, InvalidCivilFieldsNeverBecomeKnown) {
  for (ClockDateTime bad : {ClockDateTime{2026, 2, 29}, {2100, 2, 29}, {2026, 0, 1}, {2026, 13, 1},
       {2026, 11, 0}, {2026, 11, 31}, {2026, 11, 27, 0, 24}, {2026, 11, 27, 0, 14, 60},
       {2026, 11, 27, 0, 14, 32, 60}})
    EXPECT_FALSE(projectClock(ClockEvidence::LiveRtc, November, bad).known());
}
TEST(ClockValues, InvalidEpochAndMismatchedDateCannotOverflowOrPublish) {
  for (auto bad : {int64_t{0}, int64_t{-1}, std::numeric_limits<int64_t>::min(), std::numeric_limits<int64_t>::max()})
    EXPECT_FALSE(projectClock(ClockEvidence::LiveRtc, bad, {2026, 11, 27}).known());
  EXPECT_FALSE(projectClock(ClockEvidence::LiveRtc, November, {2028, 2, 29}).known());
  EXPECT_FALSE(projectClock(static_cast<ClockEvidence>(255), November, {2026, 11, 27}).known());
}

TEST(ClockValues, ConfiguredOffsetAppliesToUtcRatherThanProcessTimezone) {
  setenv("TZ", "UTC0", 1);tzset();
  testClockSettings.clockUtcOffsetQ = 16;
  sampleRuntimeClock();
  const auto value = publishedClock;
  EXPECT_EQ(value.local.year, 2026);
  EXPECT_EQ(value.local.month, 12);
  EXPECT_EQ(value.local.day, 5);
  EXPECT_EQ(value.local.hour, 22);
  EXPECT_EQ(value.local.minute, 54);
  EXPECT_EQ(value.utcOffsetSeconds, -28800);
}

TEST(ClockValues, HeaderUsesTheSamePublishedLocalTimeAndFormatAsWidgets) {
  char text[9];
  auto clock = projectClock(ClockEvidence::Synchronized, 1796540040, {2026, 12, 5, 0, 22, 54, 0});
  ASSERT_TRUE(clockLabel(clock, text, sizeof(text), false)); EXPECT_STREQ(text, "22:54");
  ASSERT_TRUE(clockLabel(clock, text, sizeof(text), true)); EXPECT_STREQ(text, "10:54 PM");
  ASSERT_FALSE(clockLabel({}, text, sizeof(text), false)); EXPECT_STREQ(text, "");
}

TEST(ClockValues, ExplicitPacificOffsetsAcrossDstTransitionsKeepUtcUnchanged) {
  struct Row {time_t utc;uint8_t offset;uint8_t hour,minute;};
  for (const auto row : {Row{1772963940,16,1,59}, Row{1772964000,20,3,0},
                         Row{1793523540,20,1,59}, Row{1793523600,16,1,0}}) {
    testClockEpoch = row.utc;
    testClockSettings.clockUtcOffsetQ = row.offset;
    sampleRuntimeClock();
    EXPECT_EQ(publishedClock.utcSeconds, row.utc);
    EXPECT_EQ(publishedClock.local.hour, row.hour);
    EXPECT_EQ(publishedClock.local.minute, row.minute);
    EXPECT_EQ(publishedClock.utcOffsetSeconds, (int(row.offset)-48)*900);
  }
  testClockEpoch = 1796540040;
}
