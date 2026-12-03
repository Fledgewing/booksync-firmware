#include <gtest/gtest.h>

#include "booksync/services/SettingsControls.h"
#include "booksync/ui/settings/DeviceControls.h"
using namespace booksync;
namespace {
struct Source : Library {
  SettingsControls service;
  SettingsValues live{};
  Source() {
    live.defaultEdges = {9, 3, 3, 3};
    service.enterControls(live);
  }
  Capabilities capabilities() const override { return {}; }
  Snapshot snapshot() const override { return {}; }
  CommandStatus submit(Intent) override { return CommandStatus::Unsupported; }
  SettingsControlView settingsControlView() const override { return service.controlView(); }
  CommandStatus saveSettingsControl(SettingsControlRequest r) override { return service.submitControls(r); }
  void retireSettingsControl(uint64_t e) override { service.retireControls(e); }
  void work(bool ok = true) {
    service.workControls(live,
                         {&ok, [](void* c, SettingsGroup, const SettingsValues&) { return *static_cast<bool*>(c); }});
    live = service.controlView().saved;
  }
};
}  // namespace
TEST(ControlPanel, CancelAndChildBackPreserveSavedEdges) {
  Source s;
  ControlPanel p(s);
  p.enterControlsPanel();
  p.activateControlPanel(0);
  p.activateControlPanel(0);
  p.activateControlPanel(0);
  ASSERT_EQ(p.scene(), ControlScene::CalibrationEdit);
  p.adjust(1);
  p.activateControlPanel(3);
  EXPECT_EQ(p.draft().edges[0], 1);
  p.back();
  EXPECT_EQ(p.draft().edges[0], 0);
  EXPECT_EQ(s.service.controlView().saved.edges[0], 0);
}
TEST(ControlPanel, RealCalibrationFailureAndRetryRoutes) {
  Source s;
  ControlPanel p(s);
  p.enterControlsPanel();
  p.activateControlPanel(0);
  p.activateControlPanel(0);
  p.activateControlPanel(0);
  p.adjust(2);
  p.activateControlPanel(3);
  p.activateControlPanel(6);
  s.work(false);
  p.pollControlsPanel();
  ASSERT_EQ(p.scene(), ControlScene::CalibrationFailed);
  EXPECT_EQ(s.service.controlView().saved.edges[0], 0);
  p.activateControlPanel(0);
  s.work();
  p.pollControlsPanel();
  EXPECT_EQ(p.scene(), ControlScene::Display);
  EXPECT_EQ(s.service.controlView().saved.edges[0], 2);
}
TEST(ControlPanel, DefaultResetIsDraftUntilSave) {
  Source s;
  ControlPanel p(s);
  p.enterControlsPanel();
  p.activateControlPanel(0);
  p.activateControlPanel(0);
  p.activateControlPanel(5);
  p.activateControlPanel(1);
  EXPECT_EQ(p.scene(), ControlScene::Calibration);
  EXPECT_EQ(p.draft().edges[0], 9);
  EXPECT_EQ(s.service.controlView().saved.edges[0], 0);
  p.activateControlPanel(7);
  EXPECT_EQ(p.draft().edges[0], 0);
}
TEST(ControlPanel, LightAbsentAndUnknownClockAndTimeWrap) {
  Source s;
  ControlPanel p(s);
  p.enterControlsPanel();
  p.activateControlPanel(3);
  EXPECT_EQ(p.scene(), ControlScene::LightSchedule);
  p.activateControlPanel(0);
  EXPECT_EQ(p.scene(), ControlScene::Hub);
  EXPECT_EQ(s.service.controlView().write, SettingsWrite::None);
  s.live.lightSupported = true;
  s.service.enterControls(s.live);
  ControlPanel light(s);
  light.enterControlsPanel();
  light.activateControlPanel(3);
  light.activateControlPanel(0);
  EXPECT_EQ(light.scene(), ControlScene::LightClock);
  light.back();
  light.activateControlPanel(3);
  light.activateControlPanel(1);
  light.adjust(-1);
  EXPECT_EQ(light.draft().lightStart, 1439);
  light.back();
  light.back();
  EXPECT_EQ(light.draft().lightStart, 0xffff);
}
TEST(ControlPanel, ClosedViewCannotWriteOrRevive) {
  Source s;
  ControlPanel p(s);
  p.enterControlsPanel();
  p.activateControlPanel(1);
  p.activateControlPanel(3);
  p.activateControlPanel(4);
  p.retireControlsPanel();
  s.work();
  EXPECT_FALSE(p.live());
  EXPECT_EQ(s.service.controlView().epoch, 0u);
}
TEST(ControlPanel, ShortcutsEditButtonUsesReadingMenuAction) {
  Source s;
  ControlPanel p(s);
  p.enterControlsPanel();
  p.activateControlPanel(2);
  p.activateControlPanel(3);
  ASSERT_EQ(p.scene(), ControlScene::ShortcutChoice);
  p.activateControlPanel(1);
  p.activateControlPanel(3);
  s.work();
  p.pollControlsPanel();
  EXPECT_EQ(s.service.controlView().saved.backAction, 30);
}

TEST(ControlPanel, UnsupportedSunlightIsSkippedAndRefreshUsesItsVisibleIndex) {
  Source s;
  ControlPanel p(s);
  p.enterControlsPanel();
  p.activateControlPanel(0);
  p.activateControlPanel(1);
  s.work();
  p.pollControlsPanel();
  EXPECT_EQ(p.scene(), ControlScene::Display);
  EXPECT_FALSE(s.service.controlView().saved.sunlight);
  EXPECT_EQ(s.service.controlView().saved.refresh, 1);
}

TEST(ControlPanel, SupportedSunlightRemainsBeforeRefresh) {
  Source s;
  s.live.sunlightSupported = true;
  s.service.enterControls(s.live);
  ControlPanel p(s);
  p.enterControlsPanel();
  p.activateControlPanel(0);
  p.activateControlPanel(1);
  s.work();
  p.pollControlsPanel();
  EXPECT_TRUE(s.service.controlView().saved.sunlight);
  EXPECT_EQ(s.service.controlView().saved.refresh, 0);
  p.activateControlPanel(2);
  s.work();
  p.pollControlsPanel();
  EXPECT_EQ(s.service.controlView().saved.refresh, 1);
}

TEST(ControlPanel, DirectHubCalibrationBackAndSaveReturnToHub) {
  Source s;
  ControlPanel panel(s);
  panel.enterControlsPanel();
  panel.openCalibration();
  EXPECT_EQ(panel.scene(), ControlScene::Calibration);
  panel.back();
  EXPECT_EQ(panel.scene(), ControlScene::Hub);
  EXPECT_TRUE(panel.live());
  // A later visit through Display must use that parent rather than the earlier
  // direct-hub destination.
  panel.activateControlPanel(0);
  panel.activateControlPanel(0);
  panel.back();
  EXPECT_EQ(panel.scene(), ControlScene::Display);
  panel.back();
  panel.openCalibration();
  panel.activateControlPanel(0);
  panel.adjust(2);
  panel.activateControlPanel(3);
  panel.activateControlPanel(6);
  s.work();
  panel.pollControlsPanel();
  EXPECT_EQ(panel.scene(), ControlScene::Hub);
  EXPECT_TRUE(panel.live());
  EXPECT_EQ(s.service.controlView().saved.edges[0], 2);
}
TEST(ControlPanel, NativeCalibrationCancelAndSaveRetireTheLeaf) {
  Source s;
  ControlPanel panel(s);
  panel.enterControlsPanel(SettingsControlEntry::Calibration);
  ASSERT_EQ(panel.scene(), ControlScene::Calibration);
  panel.back();
  EXPECT_FALSE(panel.live());
  s.service.enterControls(s.live);
  panel.enterControlsPanel(SettingsControlEntry::Calibration);
  panel.activateControlPanel(0);
  panel.adjust(3);
  panel.activateControlPanel(3);
  panel.activateControlPanel(6);
  s.work();
  panel.pollControlsPanel();
  EXPECT_FALSE(panel.live());
  EXPECT_EQ(s.live.edges[0], 3);
}
TEST(ControlPanel, NativeTimePickerDonePersistsOnlyAfterWorkAndCancelDoesNotWrite) {
  Source s;
  s.live.lightSupported = true;
  s.live.clockKnown = true;
  s.live.lightStart = 60;
  s.live.lightEnd = 120;
  s.service.enterControls(s.live);
  ControlPanel panel(s);
  panel.enterControlsPanel(SettingsControlEntry::LightEnd);
  ASSERT_EQ(panel.scene(), ControlScene::LightTime);
  EXPECT_EQ(panel.field(), 1);
  panel.adjust(1);
  panel.back();
  EXPECT_FALSE(panel.live());
  EXPECT_EQ(s.live.lightEnd, 120);
  s.service.enterControls(s.live);
  panel.enterControlsPanel(SettingsControlEntry::LightStart);
  panel.adjust(60);
  panel.activateControlPanel(2);
  EXPECT_TRUE(panel.live());
  EXPECT_EQ(s.live.lightStart, 60);
  s.work();
  panel.pollControlsPanel();
  EXPECT_FALSE(panel.live());
  EXPECT_EQ(s.live.lightStart, 120);
  EXPECT_EQ(s.live.lightEnd, 120);
}
TEST(ControlPanel, NativeScheduleNoLightBackRetiresWithoutWriting) {
  Source s;
  ControlPanel panel(s);
  panel.enterControlsPanel(SettingsControlEntry::LightSchedule);
  EXPECT_EQ(panel.scene(), ControlScene::LightSchedule);
  panel.back();
  EXPECT_FALSE(panel.live());
  EXPECT_EQ(s.service.controlView().epoch, 0u);
}
