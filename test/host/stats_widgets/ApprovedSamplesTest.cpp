// SPDX-License-Identifier: GPL-3.0-or-later
#include <gtest/gtest.h>

#include <algorithm>

#include "test/simulator/ApprovedWidgetSamples.h"
TEST(ApprovedSamples, CapturesPreserveAuthoredEvidence) {
  using namespace approvedWidgetSamples;
  EXPECT_EQ(std::count(YearMarks.begin(), YearMarks.end(), 2), 257);
  EXPECT_EQ(std::count(YearMarks.begin(), YearMarks.end(), 0), 9);
  EXPECT_EQ(std::count(YearMarks.begin(), YearMarks.end(), 6), 35);
  EXPECT_EQ(HourMinutes[20], 18);
  EXPECT_EQ(After18, 64);  // Authored label, independent of the drawn sample bars.
  EXPECT_EQ(MoonIllumination, 24);
  EXPECT_EQ(MoonNextDays, 3);
  EXPECT_EQ(Glyph, 'A');
  EXPECT_STREQ(Highlight, "“The path was clear after the rain. For once, there was no hurry.”");
  EXPECT_STREQ(HighlightBook, YearAgoBook);
  EXPECT_STREQ(HighlightSource, ""); // The approved attribution has no chapter/source suffix.
  EXPECT_EQ(YearAgoPercent, 42);
  EXPECT_EQ(YearAgoChapter, 4);
}
