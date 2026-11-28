// SPDX-License-Identifier: GPL-3.0-or-later
#include <gtest/gtest.h>

#include "booksync/services/Layout.h"
#include "booksync/services/LayoutGeometry.h"
#include "booksync/ui/WidgetHost.h"
#include "booksync/ui/widgets/Battery.h"
using namespace booksync;
namespace {
class BatteryLibrary final : public Library {
 public:
  HomePage page{};
  LibraryWindow window{};
  BatteryWidgetValue battery{};
  unsigned batches = 0, commands = 0;
  mutable unsigned copies = 0, reads = 0;
  BatteryLibrary() {
    page.revision = 1;
    page.pages = 1;
    page.cols = 2;
    page.rows = 6;
    page.count = 2;
    page.widgets[0] = {WidgetKind::Battery, WindowSource::Unknown, 0, 0, 1, 1};
    page.widgets[1] = {WidgetKind::Browse, WindowSource::OnDevice, 0, 1, 2, 1};
    battery.state = StatsCardState::Ready;
    battery.percentageKnown = true;
    battery.percentage = 72;
  }
  Capabilities capabilities() const override { return {}; }
  Snapshot snapshot() const override { return {}; }
  CommandStatus submit(Intent) override {
    ++commands;
    return CommandStatus::Accepted;
  }
  HomePage homePage() const override { return page; }
  bool requestHomePage(uint8_t) override { return true; }
  Subscription subscribe() const override { return {window.publication, 1, true}; }
  bool requestBatch(WindowBatchRequest request) override {
    ++batches;
    EXPECT_EQ(request.battery, !page.textOnly);
    ++window.publication;
    window.windowCount = request.count;
    window.count = 1;
    window.rows[0].title[0] = 'B';
    for (unsigned i = 0; i < request.count; ++i) {
      auto& span = window.windows[i];
      span = {};
      span.request = request.windows[i];
      span.bytes = sizeof(WindowSpan);
      span.availability = Availability::Unsupported;
      if (i == 1) {
        span.availability = Availability::Ready;
        span.count = 1;
        span.total = 7;
        span.bytes += sizeof(BookRow);
      }
    }
    return true;
  }
  void readWindow(LibraryWindow& out) const override {
    ++reads;
    out = window;
  }
  void readBatteryWidget(BatteryWidgetValue& out) const override {
    ++copies;
    out = battery;
  }
};
}  // namespace
TEST(BatteryHost, OneCachedCopyServesRepeatedPaintAndPreservesSiblingBooks) {
  BatteryLibrary lib;
  WidgetHost host(lib);
  host.enter();
  host.pollWidgets();
  for (unsigned i = 0; i < 50; ++i) {
    EXPECT_EQ(host.view(0).viewState, WidgetState::Known);
    EXPECT_EQ(host.batteryCard(0)->percentage, 72u);
    EXPECT_EQ(host.widgetRows(0, {224, 108, 16, false, true}), 0);
    EXPECT_EQ(host.dispatchWidget(0), CommandStatus::Unavailable);
    host.pollWidgets();
  }
  EXPECT_EQ(lib.batches, 1u);
  EXPECT_EQ(lib.copies, 1u);
  EXPECT_EQ(lib.reads, 1u);
  EXPECT_EQ(lib.commands, 0u);
  EXPECT_EQ(host.view(1).total, 7u);
}
TEST(BatteryHost, ErrorRetryIsLimitedToItsVisibleTargetAndDoesNotDispatch) {
  BatteryLibrary lib;
  lib.battery.state = StatsCardState::Unavailable;
  WidgetHost host(lib);
  host.enter();
  host.pollWidgets();
  WidgetBox box{224, 108, 16, false, true};
  EXPECT_EQ(host.hitWidgetRow(0, box, 12, 34), 255);
  EXPECT_EQ(host.hitWidgetRow(0, box, 180, 80), 0);
  EXPECT_TRUE(host.retryWidget(0));
  EXPECT_EQ(lib.batches, 2u);
  EXPECT_EQ(lib.commands, 0u);
  box.height = 80;
  EXPECT_EQ(host.hitWidgetRow(0, box, 180, 70), 255);
}
TEST(BatteryHost, ReplacementAndX3CannotRetainThePreviousPercentage) {
  BatteryLibrary lib;
  WidgetHost host(lib);
  host.enter();
  host.pollWidgets();
  lib.battery.clear();
  ++lib.window.publication;
  host.pollWidgets();
  EXPECT_EQ(host.view(0).viewState, WidgetState::NotSaved);
  EXPECT_FALSE(host.batteryCard(0)->percentageKnown);
  lib.page.textOnly = true;
  ++lib.page.revision;
  host.pollWidgets();
  EXPECT_EQ(host.batteryCard(0), nullptr);
  EXPECT_EQ(lib.copies, 2u);
}
TEST(BatteryLayout, ApprovedMainSizeAndProfileExclusion) {
  EXPECT_TRUE(supportedGeometry(WidgetKind::Battery, 1, 1));
  EXPECT_FALSE(supportedGeometry(WidgetKind::Battery, 2, 1));
  EXPECT_TRUE(supportedGeometry(WidgetKind::Battery, 2, 2));
  WidgetKind kind;
  EXPECT_TRUE(Layout::installedKind("battery", false, kind));
  EXPECT_EQ(kind, WidgetKind::Battery);
  EXPECT_FALSE(Layout::installedKind("battery", true, kind));
}
