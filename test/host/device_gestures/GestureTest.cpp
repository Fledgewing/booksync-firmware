#include <gtest/gtest.h>

#include "booksync/interface/DeviceMetrics.h"
#include "booksync/ui/HomeGesture.h"
using booksync::HomeGesture;
using A = HomeGesture::Action;
// Logical points after GT911 portrait-coordinate swap and renderer orientation.
// Release carries no fresh point, exactly like HalGPIO::wasTouchReleased().
A stroke(int sx, int sy, int ex, int ey, unsigned duration, unsigned period, bool multi = false) {
  HomeGesture g;
  g.trackHomeContact(true, true, false, false, sx, sy, 0, 800, 77);
  for (unsigned t = period; t < duration; t += period) {
    const int jitter = int(t / period % 5) - 2;
    g.trackHomeContact(false, true, false, multi, sx + (ex - sx) * int(t) / int(duration),
                       sy + (ey - sy) * int(t) / int(duration) + jitter, t, 800, 77);
  }
  g.trackHomeContact(false, true, false, multi, ex, ey, duration, 800, 77);
  return g.trackHomeContact(false, false, true, false, 0, 0, duration + period, 800, 77);
}
TEST(DeviceGesture, GT911SamplingAndJitter) {
  for (auto period : {8u, 10u, 16u, 20u, 33u}) {
    EXPECT_EQ(stroke(420, 330, 110, 340, 450, period), A::Next);
    EXPECT_EQ(stroke(100, 330, 400, 320, 950, period), A::Previous);
    EXPECT_EQ(stroke(240, 780, 245, 570, 1100, period), A::Settings);
    EXPECT_EQ(stroke(240, 400, 245, 190, 900, period), A::Up);
    EXPECT_EQ(stroke(240, 250, 245, 450, 650, period), A::Down);
  }
}
TEST(DeviceGesture, RejectsTapNoiseDiagonalLongHoldAndMultiTouch) {
  EXPECT_EQ(stroke(200, 300, 204, 296, 240, 16), A::None);
  EXPECT_EQ(stroke(200, 300, 290, 390, 400, 16), A::None);
  EXPECT_EQ(stroke(420, 300, 100, 300, 2200, 16), A::None);
  EXPECT_EQ(stroke(420, 300, 100, 300, 400, 16, true), A::None);
}
TEST(DeviceGesture, ReleaseIsOnceOnlyAndTimestampWrapIsSafe) {
  HomeGesture g;
  g.trackHomeContact(true, true, false, false, 420, 300, UINT32_MAX - 200, 800, 77);
  g.trackHomeContact(false, true, false, false, 100, 300, 100, 800, 77);
  EXPECT_EQ(g.trackHomeContact(false, false, true, false, 0, 0, 116, 800, 77), A::Next);
  EXPECT_EQ(g.trackHomeContact(false, false, true, false, 0, 0, 132, 800, 77), A::None);
}
TEST(DeviceMetrics, MatchesRestoredNative011RowsAndSpacing) {
  // aa1cb4925 restored the native 0.11 sizing on both device profiles.
  EXPECT_EQ(booksync::DeviceMetrics::target(false), 44);
  EXPECT_EQ(booksync::DeviceMetrics::target(true), 44);
  EXPECT_EQ(booksync::DeviceMetrics::padding, 12);
  EXPECT_EQ(booksync::DeviceMetrics::gap, 8);
}
