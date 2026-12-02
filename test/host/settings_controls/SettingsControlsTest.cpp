#include <gtest/gtest.h>

#include "booksync/services/SettingsControls.h"
using namespace booksync;
namespace {
struct Store {
  unsigned writes = 0;
  bool success = true;
  SettingsValues value{};
  SettingsGroup group{};
  SettingsControlPorts port() {
    return {this, [](void* c, SettingsGroup g, const SettingsValues& v) {
              auto& s = *static_cast<Store*>(c);
              ++s.writes;
              s.value = v;
              s.group = g;
              return s.success;
            }};
  }
};
SettingsControlRequest request(SettingsControls& s, SettingsGroup g) {
  auto v = s.controlView();
  return {v.epoch, v.revision, g, v.saved};
}
}  // namespace
TEST(SettingsControls, WritesOnlyInWorkAndRejectsOverwrite) {
  SettingsControls s;
  Store store;
  ASSERT_TRUE(s.enterControls({}));
  auto r = request(s, SettingsGroup::Lines);
  r.draft.lines = 3;
  EXPECT_EQ(s.submitControls(r), CommandStatus::Accepted);
  EXPECT_EQ(store.writes, 0u);
  EXPECT_EQ(s.submitControls(r), CommandStatus::Unavailable);
  ASSERT_TRUE(s.workControls({}, store.port()));
  EXPECT_EQ(store.writes, 1u);
  EXPECT_EQ(s.controlView().saved.lines, 3);
  EXPECT_EQ(s.controlView().write, SettingsWrite::Saved);
  EXPECT_EQ(s.submitControls(r), CommandStatus::Unavailable);
}
TEST(SettingsControls, RetireAndReenterInvalidateCommands) {
  SettingsControls s;
  Store store;
  s.enterControls({});
  auto r = request(s, SettingsGroup::Lines);
  s.submitControls(r);
  s.retireControls(r.epoch);
  EXPECT_FALSE(s.workControls({}, store.port()));
  s.enterControls({});
  EXPECT_EQ(s.submitControls(r), CommandStatus::Unavailable);
  s.retireControls(r.epoch);
  EXPECT_NE(s.controlView().epoch, 0u);
  EXPECT_EQ(store.writes, 0u);
}
TEST(SettingsControls, FailureKeepsSavedValuesAndAllowsRetry) {
  SettingsControls s;
  Store store;
  s.enterControls({});
  auto r = request(s, SettingsGroup::Calibration);
  r.draft.edges = {32, 0, 8, 12};
  store.success = false;
  ASSERT_EQ(s.submitControls(r), CommandStatus::Accepted);
  s.workControls({}, store.port());
  EXPECT_EQ(s.controlView().write, SettingsWrite::Failed);
  EXPECT_EQ(s.controlView().saved.edges[0], 0);
  store.success = true;
  ASSERT_EQ(s.submitControls(r), CommandStatus::Accepted);
  s.workControls({}, store.port());
  EXPECT_EQ(s.controlView().saved.edges, r.draft.edges);
}
TEST(SettingsControls, BoundsAndCapabilitiesFailClosed) {
  SettingsControls s;
  s.enterControls({});
  for (auto g : {SettingsGroup::Display, SettingsGroup::Lines, SettingsGroup::Shortcuts, SettingsGroup::Calibration}) {
    auto r = request(s, g);
    r.draft.refresh = r.draft.lines = r.draft.backAction = 255;
    r.draft.edges.fill(255);
    EXPECT_NE(s.submitControls(r), CommandStatus::Accepted);
  }
  auto r = request(s, SettingsGroup::LightSchedule);
  EXPECT_NE(s.submitControls(r), CommandStatus::Accepted);
  r = request(s, SettingsGroup::Display);
  r.draft.sunlight = true;
  EXPECT_NE(s.submitControls(r), CommandStatus::Accepted);
}
TEST(SettingsControls, ClockRecheckedAtWriteAndDisabledScheduleRetainsTimes) {
  SettingsControls s;
  Store store;
  SettingsValues live;
  live.lightSupported = live.clockKnown = true;
  s.enterControls(live);
  auto r = request(s, SettingsGroup::LightSchedule);
  r.draft.schedule = true;
  r.draft.lightStart = 1140;
  r.draft.lightEnd = 1320;
  ASSERT_EQ(s.submitControls(r), CommandStatus::Accepted);
  live.clockKnown = false;
  s.workControls(live, store.port());
  EXPECT_EQ(s.controlView().write, SettingsWrite::ClockRequired);
  EXPECT_EQ(store.writes, 0u);
  r.draft.schedule = false;
  ASSERT_EQ(s.submitControls(r), CommandStatus::Accepted);
  s.workControls(live, store.port());
  EXPECT_EQ(s.controlView().saved.lightStart, 1140);
  EXPECT_FALSE(s.controlView().saved.schedule);
}
TEST(SettingsControls, ConcurrentSameGroupChangeRejectsButOtherGroupSurvives) {
  SettingsControls s;
  Store store;
  s.enterControls({});
  auto r = request(s, SettingsGroup::Lines);
  r.draft.lines = 2;
  s.submitControls(r);
  SettingsValues live;
  live.lines = 1;
  s.workControls(live, store.port());
  EXPECT_EQ(s.controlView().write, SettingsWrite::Stale);
  EXPECT_EQ(store.writes, 0u);
  r = request(s, SettingsGroup::Lines);
  r.draft.lines = 3;
  s.submitControls(r);
  live.backAction = 26;
  s.workControls(live, store.port());
  EXPECT_EQ(s.controlView().saved.lines, 3);
  EXPECT_EQ(s.controlView().saved.backAction, 26);
}
TEST(SettingsControls, AllGroupsRoundTripWithoutClobberingOthers) {
  SettingsControls s;
  Store store;
  SettingsValues live;
  live.lightSupported = live.clockKnown = live.sunlightSupported = true;
  s.enterControls(live);
  for (auto group : {SettingsGroup::Display, SettingsGroup::Calibration, SettingsGroup::Lines, SettingsGroup::Shortcuts,
                     SettingsGroup::LightSchedule}) {
    auto r = request(s, group);
    r.draft.refresh = 2;
    r.draft.sunlight = true;
    r.draft.edges = {1, 2, 3, 4};
    r.draft.corners = {95, 96};
    r.draft.lines = 3;
    r.draft.backAction = 26;
    r.draft.lightStart = 1140;
    r.draft.lightEnd = 1320;
    r.draft.schedule = r.draft.restoreLight = true;
    ASSERT_EQ(s.submitControls(r), CommandStatus::Accepted);
    s.workControls(live, store.port());
    live = s.controlView().saved;
    EXPECT_EQ(s.controlView().write, SettingsWrite::Saved);
  }
  EXPECT_EQ(live.edges[3], 4);
  EXPECT_EQ(live.corners[1], 96);
  EXPECT_EQ(live.refresh, 2);
  EXPECT_TRUE(live.sunlight);
  EXPECT_EQ(live.lines, 3);
  EXPECT_EQ(live.backAction, 26);
  EXPECT_EQ(live.lightStart, 1140);
  EXPECT_TRUE(live.restoreLight);
}

TEST(SettingsControls, RoundtripRetainedShortcutOutsideOwnedChoices) {
  SettingsValues live{};
  live.backAction = 16;
  SettingsControls s;
  Store store;
  s.enterControls(live);
  auto r = request(s, SettingsGroup::Shortcuts);
  EXPECT_EQ(s.submitControls(r), CommandStatus::Accepted);
  EXPECT_TRUE(s.workControls(live, store.port()));
  EXPECT_EQ(s.controlView().saved.backAction, 16);
  r = request(s, SettingsGroup::Shortcuts);
  r.draft.backAction = 29;
  EXPECT_NE(s.submitControls(r), CommandStatus::Accepted);
}
