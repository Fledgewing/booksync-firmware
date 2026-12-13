#include <gtest/gtest.h>

#include "SwitchClock.h"

namespace {
SwitchClock::Panel panel(uint32_t calls, uint32_t ms, uint32_t bus = 0) {
  SwitchClock::Panel p;
  p.calls = calls;
  p.ms = ms;
  p.busWaitMs = bus;
  return p;
}
}  // namespace

TEST(SwitchClock, SplitsInputToFrameIntoPhases) {
  SwitchClock clock;
  clock.input(1000);
  clock.admissionWait(300, 1300);
  clock.navigation(120, 1420);
  clock.renderBegin(1500, 1530, panel(10, 5000, 40));
  SwitchClock::Report r;
  ASSERT_TRUE(clock.renderEnd(2400, panel(12, 5600, 90), r));
  EXPECT_EQ(r.totalMs, 1400u);
  EXPECT_EQ(r.admitMs, 300u);
  EXPECT_EQ(r.navMs, 120u);
  EXPECT_EQ(r.lockMs, 30u);
  EXPECT_EQ(r.queueMs, 530u - 300u - 120u - 30u);
  EXPECT_EQ(r.panelMs, 600u);
  EXPECT_EQ(r.busMs, 50u);
  EXPECT_EQ(r.passes, 2u);
  EXPECT_EQ(r.paintMs, 870u - 600u);
}

TEST(SwitchClock, ReportsOncePerInput) {
  SwitchClock clock;
  clock.input(0);
  clock.renderBegin(10, 10, panel(0, 0));
  SwitchClock::Report r;
  ASSERT_TRUE(clock.renderEnd(50, panel(1, 30), r));
  clock.renderBegin(60, 60, panel(1, 30));
  EXPECT_FALSE(clock.renderEnd(90, panel(2, 50), r));
}

TEST(SwitchClock, IgnoresFramesWithoutInputAndStaleInputs) {
  SwitchClock clock;
  SwitchClock::Report r;
  clock.renderBegin(0, 0, panel(0, 0));
  EXPECT_FALSE(clock.renderEnd(10, panel(1, 5), r));
  clock.input(100);
  clock.renderBegin(100 + SwitchClock::staleMs, 100 + SwitchClock::staleMs, panel(1, 5));
  EXPECT_FALSE(clock.renderEnd(200 + SwitchClock::staleMs, panel(2, 9), r));
}

TEST(SwitchClock, KeepsFirstInputOfABurst) {
  SwitchClock clock;
  clock.input(100);
  clock.navigation(20, 120);
  clock.input(400);  // a second touch before the first frame does not restart the clock
  clock.renderBegin(500, 500, panel(0, 0));
  SwitchClock::Report r;
  ASSERT_TRUE(clock.renderEnd(800, panel(1, 200), r));
  EXPECT_EQ(r.totalMs, 700u);
  EXPECT_EQ(r.navMs, 20u);
}

TEST(SwitchClock, NavigationReportsTheDestinationFrame) {
  SwitchClock clock;
  SwitchClock::Report r;
  clock.input(1000);
  clock.renderBegin(1010, 1010, panel(0, 0));  // pressed-state feedback on the old screen
  ASSERT_TRUE(clock.renderEnd(1100, panel(1, 80), r));
  EXPECT_EQ(r.totalMs, 100u);
  clock.admissionWait(4000, 5100);  // navigation held behind network teardown
  clock.navigation(50, 5150);
  clock.renderBegin(5150, 5160, panel(1, 80));
  ASSERT_TRUE(clock.renderEnd(5800, panel(2, 680), r));
  EXPECT_EQ(r.totalMs, 4800u);
  EXPECT_EQ(r.admitMs, 4000u);
  EXPECT_EQ(r.navMs, 50u);
  EXPECT_EQ(r.panelMs, 600u);
  // Navigation long after the input is not attributed to it.
  clock.navigation(10, 1000 + SwitchClock::staleMs);
  clock.renderBegin(0, 1000 + SwitchClock::staleMs, panel(2, 680));
  EXPECT_FALSE(clock.renderEnd(1010 + SwitchClock::staleMs, panel(3, 700), r));
}

TEST(SwitchClock, StorageCountsRunFromTheInput) {
  SwitchClock clock;
  SwitchClock::Panel at;
  at.storageCalls = 4000000000u;  // counters wrap; deltas stay exact
  at.storageUs = 4294000000u;
  clock.input(100, at);
  SwitchClock::Panel begin = at;
  begin.storageCalls += 30;  // SD work during activity enter, before the frame
  begin.storageUs += 90000;
  clock.renderBegin(300, 300, begin);
  SwitchClock::Panel end = begin;
  end.calls = 1;
  end.storageCalls += 5;
  end.storageUs += 1500000;  // wraps past 2^32
  SwitchClock::Report r;
  ASSERT_TRUE(clock.renderEnd(900, end, r));
  EXPECT_EQ(r.sdOps, 35u);
  EXPECT_EQ(r.sdMs, 1590u);
}

TEST(SwitchClock, FrameWithoutPanelKeepsTheInputArmed) {
  SwitchClock clock;
  clock.input(1000);
  SwitchClock::Report r;
  // A deferred catalog frame paints nothing to the panel.
  clock.renderBegin(1100, 1100, panel(4, 900));
  EXPECT_FALSE(clock.renderEnd(1101, panel(4, 900), r));
  clock.renderBegin(1300, 1300, panel(4, 900));
  ASSERT_TRUE(clock.renderEnd(2600, panel(7, 2350), r));
  EXPECT_EQ(r.totalMs, 1600u);
  EXPECT_EQ(r.passes, 3u);
  EXPECT_EQ(r.panelMs, 1450u);
}
