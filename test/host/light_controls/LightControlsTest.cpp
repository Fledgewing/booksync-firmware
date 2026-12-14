#include <gtest/gtest.h>

#include "booksync/services/DeviceBridge.h"
#include "booksync/services/widgets/Light.h"
#include "booksync/services/widgets/QuickControls.h"
#include "booksync/ui/widgets/Light.h"
#include "booksync/ui/widgets/QuickControls.h"
#include "test/host/WidgetGeometryAssertions.h"
using namespace booksync;
namespace {
DeviceSnapshot device() {
  DeviceSnapshot value;
  value.revision = 7;
  value.controls.known = true;
  value.light = {40, true, true, true};
  return value;
}
AccountView account() {
  AccountView a;
  a.available = a.signedIn = a.syncSupported = a.syncReady = true;
  a.ticket = {5, 9};
  return a;
}
TEST(ControlProjection, KnownFalseValuesAreRealControlsAndTargetsAreAbsolute) {
  QuickControlsWidget out;
  projectQuickControls(device(), {}, account(), {}, out);
  EXPECT_EQ(out.status.state, TimeCardState::Ready);
  EXPECT_EQ(out.revision, 7u);
  EXPECT_EQ(out.enabled, 15);
  EXPECT_EQ(out.targets[0], 1);
  EXPECT_EQ(out.targets[1], 1);
  EXPECT_EQ(out.targets[2], 1);
  EXPECT_FALSE(out.wifi);
  EXPECT_FALSE(out.night);
  EXPECT_EQ(out.orientation, 0);
}
TEST(ControlProjection, RotationUsesEveryNativeOrientationWithoutWrappingPastThree) {
  for (uint8_t n = 0; n < 4; ++n) {
    auto in = device();
    in.controls.orientation = n;
    QuickControlsWidget out;
    projectQuickControls(in, {}, account(), {}, out);
    EXPECT_EQ(out.targets[2], (n + 1) % 4);
  }
}
TEST(ControlProjection, NetworkOwnershipDisablesOnlyWifiAndDoesNotInventSyncReadiness) {
  auto in = device();
  in.controls.networkBusy = true;
  QuickControlsWidget out;
  projectQuickControls(in, {}, {}, {}, out);
  EXPECT_EQ(out.status.state, TimeCardState::Ready);
  EXPECT_EQ(out.enabled, 6);
  EXPECT_FALSE(out.syncReady);
}
TEST(ControlProjection, NoSampleDiffersFromCompleteUnknownControls) {
  QuickControlsWidget out;
  projectQuickControls({}, {}, {}, {}, out);
  EXPECT_EQ(out.status.state, TimeCardState::NotSaved);
  auto in = device();
  in.controls.known = false;
  projectQuickControls(in, {}, account(), {}, out);
  EXPECT_EQ(out.status.state, TimeCardState::Empty);
  EXPECT_EQ(out.enabled, 0);
}
TEST(ControlProjection, CurrentFailedCommandDoesNotPretendTheSwitchChanged) {
  auto in = device();
  DeviceResult result{{7, DeviceAction::Night, 1}, DeviceOutcome::Failed};
  QuickControlsWidget out;
  projectQuickControls(in, result, account(), {}, out);
  EXPECT_EQ(out.status.state, TimeCardState::Unavailable);
  EXPECT_FALSE(out.night);
  EXPECT_EQ(out.enabled, 0);
  result.command.revision = 6;
  projectQuickControls(in, result, account(), {}, out);
  EXPECT_EQ(out.status.state, TimeCardState::Ready);
  result = {{7, DeviceAction::LightLevel, 50}, DeviceOutcome::Failed};
  projectQuickControls(in, result, account(), {}, out);
  EXPECT_EQ(out.status.state, TimeCardState::Ready);
}
TEST(LightProjection, CheckedProLevelAndNativeFivePercentSteps) {
  LightWidget out;
  projectLightWidget(device(), {}, {}, out);
  EXPECT_EQ(out.status.state, TimeCardState::Ready);
  EXPECT_EQ(out.level, 40);
  EXPECT_EQ(out.targets[0], 35);
  EXPECT_EQ(out.targets[1], 45);
  EXPECT_EQ(out.enabled, 3);
  EXPECT_EQ(out.revision, 7u);
}
TEST(LightProjection, OffMeansZeroIntensityAndPlusWakesAtFive) {
  auto in = device();
  in.light.on = false;
  LightWidget out;
  projectLightWidget(in, {}, {}, out);
  EXPECT_EQ(out.status.state, TimeCardState::Off);
  EXPECT_EQ(out.level, 0);
  EXPECT_EQ(out.targets[1], 5);
  EXPECT_EQ(out.enabled, 2);
  in.light.on = true;
  in.light.level = 0;
  projectLightWidget(in, {}, {}, out);
  EXPECT_EQ(out.status.state, TimeCardState::Off);
  EXPECT_EQ(out.level, 0);
}
TEST(LightProjection, LimitsNeverWrapOrPretendZeroIsUnknown) {
  auto in = device();
  in.light.level = 100;
  LightWidget out;
  projectLightWidget(in, {}, {}, out);
  EXPECT_EQ(out.level, 100);
  EXPECT_EQ(out.enabled, 1);
  EXPECT_EQ(out.targets[0], 95);
  EXPECT_EQ(out.targets[1], 100);
  in.light.level = 255;
  projectLightWidget(in, {}, {}, out);
  EXPECT_EQ(out.status.state, TimeCardState::Unavailable);
  EXPECT_EQ(out.enabled, 0);
}
TEST(LightProjection, ClassicHardwareReasonWinsEvenOverSourceOff) {
  auto in = device();
  in.light = {};
  LightWidget out;
  projectLightWidget(in, {}, {TimeCardState::Off}, out);
  EXPECT_EQ(out.status.state, TimeCardState::Unsupported);
  EXPECT_EQ(out.enabled, 0);
  projectLightWidget(in, {}, {}, out);
  EXPECT_EQ(out.status.state, TimeCardState::Unsupported);
}
TEST(LightProjection, MissingSampleAndUnknownReadingAreDifferent) {
  LightWidget out;
  projectLightWidget({}, {}, {}, out);
  EXPECT_EQ(out.status.state, TimeCardState::NotSaved);
  auto in = device();
  in.light.known = false;
  projectLightWidget(in, {}, {}, out);
  EXPECT_EQ(out.status.state, TimeCardState::Empty);
  EXPECT_EQ(out.enabled, 0);
}
TEST(LightProjection, OnlyItsOwnCurrentFailureBlocksTheLight) {
  DeviceResult result{{7, DeviceAction::LightLevel, 50}, DeviceOutcome::Failed};
  LightWidget out;
  projectLightWidget(device(), result, {}, out);
  EXPECT_EQ(out.status.state, TimeCardState::Unavailable);
  EXPECT_EQ(out.enabled, 0);
  result.command.revision = 6;
  projectLightWidget(device(), result, {}, out);
  EXPECT_EQ(out.status.state, TimeCardState::Ready);
  result = {{7, DeviceAction::Night, 1}, DeviceOutcome::Failed};
  projectLightWidget(device(), result, {}, out);
  EXPECT_EQ(out.status.state, TimeCardState::Ready);
}
class DeviceStates : public testing::TestWithParam<std::tuple<bool, TimeCardState>> {};
TEST_P(DeviceStates, IndependentStatesUseBoundedMainGeometryOnBothInputs) {
  const auto [light, state] = GetParam();
  for (bool touch : {false, true}) {
    if (light) {
      LightWidget out;
      projectLightWidget(device(), {}, {state}, out);
      widgets::LightDrawing drawing;
      ASSERT_TRUE(widgets::Light::layoutLight(out, {224, 108, 18, false, touch}, drawing));
      EXPECT_EQ(widgets::Light::lightState(out), state);
      EXPECT_LE(sizeof(drawing), 256u);
      if (state == TimeCardState::Ready || state == TimeCardState::Off)
        for (auto c : drawing.actions) {
          EXPECT_GE(c.width, 50);
          EXPECT_GE(c.height, 50);
          EXPECT_LE(c.x + c.width, 224);
          EXPECT_LE(c.y + c.height, 108);
        }
    } else {
      QuickControlsWidget out;
      projectQuickControls(device(), {}, account(), {state}, out);
      widgets::ControlsDrawing drawing;
      ASSERT_TRUE(widgets::QuickControls::layoutControls(out, {456, 108, 18, false, touch}, drawing));
      EXPECT_EQ(widgets::QuickControls::controlsState(out), state);
      EXPECT_LE(sizeof(drawing), 256u);
      if (state == TimeCardState::Ready)
        for (auto c : drawing.actions) {
          EXPECT_GE(c.width, 50);
          EXPECT_GE(c.height, 50);
          EXPECT_LE(c.x + c.width, 456);
          EXPECT_LE(c.y + c.height, 108);
        }
    }
  }
}
INSTANTIATE_TEST_SUITE_P(AllStates, DeviceStates,
                         testing::Combine(testing::Bool(),
                                          testing::Values(TimeCardState::Ready, TimeCardState::Empty,
                                                          TimeCardState::NotSaved, TimeCardState::Off,
                                                          TimeCardState::Unsupported, TimeCardState::Unavailable,
                                                          TimeCardState::Oversize)));
TEST(DeviceDrawing, StaleKeepsActualValuesAndOversizeIsAnIndependentRefusal) {
  LightWidget light;
  QuickControlsWidget controls;
  projectLightWidget(device(), {}, {TimeCardState::Ready, 2, true, true}, light);
  projectQuickControls(device(), {}, account(), {TimeCardState::Ready, 2, true, true}, controls);
  EXPECT_EQ(light.level, 40);
  EXPECT_TRUE(light.status.stale);
  EXPECT_TRUE(controls.status.stale);
  EXPECT_EQ(controls.status.ageDays, 2u);
  ++light.status.bytes;
  EXPECT_EQ(widgets::Light::lightState(light), TimeCardState::Oversize);
  EXPECT_EQ(widgets::QuickControls::controlsState(controls), TimeCardState::Ready);
}
}  // namespace

namespace {
struct WidgetFixture final : Library {
  HomePage page{};
  LibraryWindow data{};
  DeviceWidgetBatch cards{};
  AccountView accountValue = account();
  DeviceBridge bridge;
  unsigned requests = 0, submissions = 0, syncs = 0;
  mutable unsigned copies = 0, rawReads = 0;
  DeviceCommand submitted{};
  WidgetFixture() {
    bridge.publish(device());
    page.revision = 1;
    page.cols = 2;
    page.rows = 6;
    page.count = 3;
    page.widgets[0] = {WidgetKind::QuickControls, WindowSource::Unknown, 0, 0, 2, 1};
    page.widgets[1] = {WidgetKind::Light, WindowSource::Unknown, 0, 1, 1, 1};
    page.widgets[2] = {WidgetKind::Browse, WindowSource::OnDevice, 0, 2, 2, 1};
    refresh();
  }
  void refresh() {
    cards.requested = 3;
    projectQuickControls(bridge.snapshot(), bridge.result(), accountValue, {}, cards.controls);
    projectLightWidget(bridge.snapshot(), bridge.result(), {}, cards.light);
  }
  Capabilities capabilities() const override { return {}; }
  Snapshot snapshot() const override { return {}; }
  HomePage homePage() const override { return page; }
  bool requestHomePage(uint8_t) override { return true; }
  Subscription subscribe() const override { return {data.publication, 1, true}; }
  void readWindow(LibraryWindow& out) const override { out = data; }
  void readDeviceWidgets(DeviceWidgetBatch& out) const override {
    ++copies;
    out = cards;
  }
  AccountView accountView() const override { return accountValue; }
  DeviceSnapshot deviceStatus() const override {
    ++rawReads;
    return bridge.snapshot();
  }
  CommandStatus deviceCommand(DeviceCommand command) override {
    ++submissions;
    submitted = command;
    return bridge.submit(command);
  }
  CommandStatus submit(Intent intent) override {
    if (intent != Intent::QuickSync && intent != Intent::Sync) return CommandStatus::Unsupported;
    ++syncs;
    return CommandStatus::Accepted;
  }
  bool requestBatch(WindowBatchRequest request) override {
    ++requests;
    EXPECT_EQ(request.deviceWidgets, 3);
    bridge.acknowledgeResult();
    refresh();
    ++data.publication;
    data.count = 0;
    data.windowCount = request.count;
    for (unsigned i = 0; i < request.count; ++i) {
      auto& span = data.windows[i];
      span = {};
      span.request = request.windows[i];
      span.first = data.count;
      span.bytes = sizeof(WindowSpan);
      span.availability = Availability::Ready;
      if (span.request.source == WindowSource::OnDevice) {
        span.count = 1;
        span.total = 9;
        span.bytes += sizeof(BookRow);
        data.rows[data.count++] = {};
      }
    }
    return true;
  }
};
TEST(DeviceHost, OneSharedBatchAndNoNativeReadsOrCommandsInPaint) {
  WidgetFixture lib;
  WidgetHost host(lib);
  host.enter();
  ASSERT_TRUE(host.pollWidgets());
  EXPECT_EQ(lib.requests, 1u);
  EXPECT_EQ(lib.copies, 1u);
  for (unsigned i = 0; i < 20; ++i) {
    EXPECT_EQ(host.view(0).viewState, WidgetState::Known);
    EXPECT_EQ(host.view(1).viewState, WidgetState::Known);
    EXPECT_EQ(host.view(2).total, 9u);
    widgets::ControlsDrawing controls;
    widgets::LightDrawing light;
    ASSERT_TRUE(widgets::QuickControls::layoutControls(*host.controlsCard(0), {456, 108}, controls));
    ASSERT_TRUE(widgets::Light::layoutLight(*host.lightCard(1), {224, 108}, light));
  }
  EXPECT_EQ(lib.copies, 1u);
  EXPECT_EQ(lib.rawReads, 0u);
  EXPECT_EQ(lib.submissions, 0u);
  EXPECT_EQ(lib.syncs, 0u);
}
TEST(DeviceHost, EachTargetUsesTheNativeAbsoluteCommandAndSyncStaysNeutral) {
  for (uint8_t target = 0; target < 3; ++target) {
    WidgetFixture lib;
    WidgetHost host(lib);
    host.enter();
    host.pollWidgets();
    ASSERT_EQ(host.dispatchWidget(0, target), CommandStatus::Accepted);
    EXPECT_EQ(lib.submitted.action, target == 0   ? DeviceAction::Wifi
                                    : target == 1 ? DeviceAction::Night
                                                  : DeviceAction::Orientation);
    EXPECT_EQ(lib.submitted.value, 1);
    EXPECT_EQ(lib.submitted.revision, lib.bridge.snapshot().revision);
  }
  WidgetFixture lib;
  WidgetHost host(lib);
  host.enter();
  host.pollWidgets();
  EXPECT_EQ(host.dispatchWidget(0, 3), CommandStatus::Accepted);
  EXPECT_EQ(lib.syncs, 1u);
  EXPECT_EQ(lib.submissions, 0u);
  ++lib.accountValue.ticket.epoch;
  EXPECT_EQ(host.dispatchWidget(0, 3), CommandStatus::Unavailable);
  lib.accountValue.ticket.owner = 6;
  EXPECT_EQ(host.dispatchWidget(0, 3), CommandStatus::Unavailable);
  lib.accountValue.ticket.owner = 5;
  EXPECT_EQ(host.dispatchWidget(0, 3), CommandStatus::Unavailable);
}
TEST(DeviceHost, LightTargetsClampAndClassicNeverDispatches) {
  WidgetFixture lib;
  auto raw = lib.bridge.snapshot();
  raw.light.on = false;
  lib.bridge.publish(raw);
  lib.refresh();
  WidgetHost host(lib);
  host.enter();
  host.pollWidgets();
  EXPECT_EQ(host.view(1).viewState, WidgetState::Off);
  EXPECT_EQ(host.dispatchWidget(1, 0), CommandStatus::Unavailable);
  ASSERT_EQ(host.dispatchWidget(1, 1), CommandStatus::Accepted);
  EXPECT_EQ(lib.submitted.action, DeviceAction::LightLevel);
  EXPECT_EQ(lib.submitted.value, 5);
  WidgetFixture classic;
  raw = classic.bridge.snapshot();
  raw.light = {};
  classic.bridge.publish(raw);
  classic.refresh();
  WidgetHost other(classic);
  other.enter();
  other.pollWidgets();
  EXPECT_EQ(other.view(1).viewState, WidgetState::Unsupported);
  EXPECT_EQ(other.dispatchWidget(1, 1), CommandStatus::Unavailable);
  EXPECT_EQ(classic.submissions, 0u);
}
TEST(DeviceHost, OldDeviceRevisionCannotChangeNewerNativeState) {
  WidgetFixture lib;
  WidgetHost host(lib);
  host.enter();
  host.pollWidgets();
  auto raw = lib.bridge.snapshot();
  raw.controls.night = true;
  lib.bridge.publish(raw);
  EXPECT_EQ(host.dispatchWidget(0, 1), CommandStatus::Unavailable);
  EXPECT_FALSE(lib.bridge.work({nullptr, [](void*, DeviceCommand) {
                                  ADD_FAILURE();
                                  return true;
                                }}));
}
TEST(DeviceHost, OversizeRetryLeavesControlsAndSiblingUsable) {
  WidgetFixture lib;
  WidgetHost host(lib);
  host.enter();
  host.pollWidgets();
  ++lib.cards.light.status.bytes;
  ++lib.data.publication;
  host.pollWidgets();
  EXPECT_EQ(host.view(1).viewState, WidgetState::Oversize);
  EXPECT_EQ(host.view(0).viewState, WidgetState::Known);
  EXPECT_EQ(host.view(2).viewState, WidgetState::Known);
  EXPECT_EQ(host.hitWidgetRow(1, {224, 108}, 20, 35), 255);
  EXPECT_EQ(host.hitWidgetRow(1, {224, 108}, 190, 80), 0);
  EXPECT_EQ(host.dispatchWidget(1, 0), CommandStatus::Unavailable);
  EXPECT_TRUE(host.retryWidget(1));
  host.pollWidgets();
  EXPECT_EQ(host.view(1).viewState, WidgetState::Known);
  EXPECT_EQ(lib.submissions, 0u);
}
TEST(DeviceBridgeResult, RetryAcknowledgmentCannotDropQueuedWorkOrRepeatAnApply) {
  DeviceBridge bridge;
  bridge.publish(device());
  const auto revision = bridge.snapshot().revision;
  ASSERT_EQ(bridge.submit({revision, DeviceAction::Night, 1}), CommandStatus::Accepted);
  bridge.acknowledgeResult();
  EXPECT_EQ(bridge.result().outcome, DeviceOutcome::Pending);
  ASSERT_FALSE(bridge.work({nullptr, [](void*, DeviceCommand) { return false; }}));
  EXPECT_EQ(bridge.result().outcome, DeviceOutcome::Failed);
  bridge.acknowledgeResult();
  EXPECT_EQ(bridge.result().outcome, DeviceOutcome::None);
  EXPECT_FALSE(bridge.work({nullptr, [](void*, DeviceCommand) {
                              ADD_FAILURE();
                              return true;
                            }}));
}
}  // namespace

TEST(DeviceHost, TooSmallGeometryNeverExposesInvisibleControls) {
  WidgetFixture lib;
  WidgetHost host(lib);
  host.enter();
  host.pollWidgets();
  EXPECT_EQ(host.widgetRows(0, {456, 90}), 0);
  EXPECT_EQ(host.widgetRows(1, {224, 90}), 0);
  EXPECT_EQ(host.widgetRows(1, {180, 108}), 0);
  EXPECT_EQ(host.hitWidgetRow(0, {456, 90}, 20, 60), 255);
  EXPECT_EQ(host.hitWidgetRow(1, {224, 90}, 190, 60), 255);
  EXPECT_EQ(lib.submissions, 0u);
}

TEST(DeviceDrawing, MainSizesKeepAllTouchTargetsInsideTheCard) {
  QuickControlsWidget controls;
  LightWidget light;
  projectQuickControls(device(), {}, account(), {}, controls);
  projectLightWidget(device(), {}, {}, light);
  widgets::ControlsDrawing c;
  widgets::LightDrawing l;
  ASSERT_TRUE(widgets::QuickControls::layoutControls(controls, {456, 108}, c));
  ASSERT_TRUE(widgets::Light::layoutLight(light, {224, 108}, l));
  for (const auto target : c.actions) {
    EXPECT_GE(target.width, 50);
    EXPECT_GE(target.height, 50);
    EXPECT_GE(target.x, 0);
    EXPECT_LE(target.x + target.width, 456);
    EXPECT_LE(target.y + target.height, 108);
  }
  for (const auto target : l.actions) {
    EXPECT_GE(target.width, 50);
    EXPECT_GE(target.height, 50);
    EXPECT_GE(target.x, 0);
    EXPECT_LE(target.x + target.width, 224);
    EXPECT_LE(target.y + target.height, 108);
  }
}
TEST(DeviceDrawing, ErrorsOnlyExposeAnIsolatedRetryAndStaleKeepsFiftyPixelTargets) {
  QuickControlsWidget controls;
  LightWidget light;
  projectQuickControls(device(), {}, account(), {TimeCardState::Ready, 2, true, true}, controls);
  projectLightWidget(device(), {}, {TimeCardState::Ready, 2, true, true}, light);
  widgets::ControlsDrawing c;
  widgets::LightDrawing l;
  ASSERT_TRUE(widgets::QuickControls::layoutControls(controls, {456, 108}, c));
  ASSERT_TRUE(widgets::Light::layoutLight(light, {224, 108}, l));
  EXPECT_GT(c.stale.width, 0);
  EXPECT_GT(l.stale.width, 0);
  for (const auto target : c.actions) EXPECT_GE(target.height, 50);
  for (const auto target : l.actions) EXPECT_GE(target.height, 50);
  ++controls.status.bytes;
  ++light.status.bytes;
  ASSERT_TRUE(widgets::QuickControls::layoutControls(controls, {456, 108}, c));
  ASSERT_TRUE(widgets::Light::layoutLight(light, {224, 108}, l));
  EXPECT_EQ(c.retryTarget.width, 60);
  EXPECT_EQ(l.retryTarget.width, 60);
  for (const auto target : c.actions) EXPECT_EQ(target.width, 0);
  for (const auto target : l.actions) EXPECT_EQ(target.width, 0);
}

TEST(LightControlsLayout, CompactErrorTargetsNeverCoverTheirExplanations) {
  LightWidget light;
  light.status.bytes = sizeof(light);
  light.status.state = TimeCardState::Oversize;
  widgets::LightDrawing l;
  ASSERT_TRUE(widgets::Light::layoutLight(light, {220, 104}, l));
  test::expectRetryBelowMessage({220, 104}, l.message, l.retryTarget);
  EXPECT_FALSE(widgets::Light::layoutLight(light, {220, 103}, l));
  QuickControlsWidget controls;
  controls.status.bytes = sizeof(controls);
  controls.status.state = TimeCardState::Oversize;
  widgets::ControlsDrawing c;
  ASSERT_TRUE(widgets::QuickControls::layoutControls(controls, {448, 104}, c));
  test::expectRetryBelowMessage({448, 104}, c.message, c.retryTarget);
  EXPECT_FALSE(widgets::QuickControls::layoutControls(controls, {448, 103}, c));
}

TEST(DeviceDrawing, SavedAgeUsesReservedHeadingSpaceWithoutChangingControls) {
  QuickControlsWidget v;
  projectQuickControls(device(), {}, account(), {}, v);
  widgets::ControlsDrawing ready, stale;
  ASSERT_TRUE(widgets::QuickControls::layoutControls(v, {456, 108}, ready));
  v.status.stale = true;
  ASSERT_TRUE(widgets::QuickControls::layoutControls(v, {456, 108}, stale));
  EXPECT_LE(stale.title.x + stale.title.width, stale.stale.x);
  for (unsigned n = 0; n < 4; ++n) {
    EXPECT_EQ(ready.actions[n].x, stale.actions[n].x);
    EXPECT_EQ(ready.actions[n].y, stale.actions[n].y);
    EXPECT_EQ(ready.actions[n].width, stale.actions[n].width);
    EXPECT_EQ(ready.actions[n].height, 61);
    EXPECT_EQ(stale.actions[n].height, 61);
    EXPECT_LE(stale.stale.y + stale.stale.height, stale.actions[n].y);
  }
}

TEST(DeviceDrawing, LightAgeDoesNotMoveTheReadyActionsOrMeter) {
  LightWidget value;
  value.status.state = TimeCardState::Ready;
  widgets::LightDrawing ready, stale;
  ASSERT_TRUE(widgets::Light::layoutLight(value, {224, 108}, ready));
  value.status.stale = true;
  ASSERT_TRUE(widgets::Light::layoutLight(value, {224, 108}, stale));
  EXPECT_EQ(ready.actions[0].y, stale.actions[0].y);
  EXPECT_EQ(ready.meter.y, stale.meter.y);
  EXPECT_LT(stale.stale.y + stale.stale.height, stale.actions[0].y);
  EXPECT_GE(stale.stale.width, 90);
}

TEST(ControlProjection, RestoredConnectorCanSyncWithoutAWebAccountSession) {
  auto login = account();
  login.signedIn = false;
  QuickControlsWidget out;
  projectQuickControls(device(), {}, login, {}, out);
  EXPECT_TRUE(out.syncReady);
  EXPECT_TRUE(out.enabled & 8);
}
