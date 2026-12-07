// SPDX-License-Identifier: GPL-3.0-or-later
#include <gtest/gtest.h>

#include "booksync/ui/WidgetHost.h"
using namespace booksync;
namespace {
class TextLibrary final : public Library {
 public:
  WindowBatchRequest batch{};
  uint64_t publication = 0;
  mutable unsigned providerReads = 0, windowReads = 0, accountReads = 0;
  Subscription subscribe() const override { return {publication, 1, true}; }
  AccountView accountView() const override {
    ++accountReads;
    return {};
  }
  void readWindow(LibraryWindow& out) const override {
    ++windowReads;
    out.publication = publication;
  }
  void readWordWidget(WordWidget&) const override { ++providerReads; }
  void readBatteryWidget(BatteryWidgetValue&) const override { ++providerReads; }
  void readTimeWidgets(TimeWidgetBatch&) const override { ++providerReads; }
  void readNextStopWidget(NextStopWidget&) const override { ++providerReads; }
  void readDeviceWidgets(DeviceWidgetBatch&) const override { ++providerReads; }
  SyncWidget syncWidget() const override {
    ++providerReads;
    return {};
  }
  Capabilities capabilities() const override { return {}; }
  Snapshot snapshot() const override { return {}; }
  CommandStatus submit(Intent) override { return CommandStatus::Unavailable; }
  bool requestHomePage(uint8_t) override { return true; }
  HomePage homePage() const override {
    HomePage p;
    p.revision = 1;
    p.textOnly = true;
    p.count = 4;
    p.widgets[0].kind = WidgetKind::Continue;
    p.widgets[1].kind = WidgetKind::Shelf;
    p.widgets[2].kind = WidgetKind::Browse;
    p.widgets[3].kind = WidgetKind::Word;
    return p;
  }
  bool requestBatch(WindowBatchRequest value) override {
    batch = value;
    ++publication;
    return true;
  }
};
TEST(WidgetProfileTextHost, ProductionHostLinksWithOnlyRetainedRenderers) {
  // No rich-card storage is needed by this profile: keep Home below the
  // measured 7,200-byte budget after worker/display cache restoration.
  static_assert(sizeof(WidgetHost) <= 7200);
  TextLibrary library;
  WidgetHost host(library);
  host.enter();
  EXPECT_TRUE(host.pollWidgets());
  EXPECT_EQ(host.page().count, 3);
  EXPECT_EQ(library.batch.count, 3);
  EXPECT_EQ(host.statsCard(0), nullptr);
  EXPECT_EQ(host.yearAgoCard(0), nullptr);
  EXPECT_EQ(host.achievementCard(0), nullptr);
  EXPECT_EQ(host.dustCard(0), nullptr);
  EXPECT_EQ(library.batch.personalWidgets, 0);
  EXPECT_FALSE(library.batch.word);
  EXPECT_FALSE(library.batch.battery);
  EXPECT_FALSE(library.batch.statsWidgets);
  EXPECT_EQ(library.windowReads, 1u);
  EXPECT_EQ(library.providerReads, 0u);
  EXPECT_EQ(library.accountReads, 0u);
  EXPECT_EQ(host.wordCard(0), nullptr);
  EXPECT_EQ(host.batteryCard(0), nullptr);
  EXPECT_EQ(host.buddyCard(0), nullptr);
  EXPECT_EQ(host.nextStopCard(0), nullptr);
  EXPECT_EQ(host.clockCard(0), nullptr);
  EXPECT_EQ(host.moonCard(0), nullptr);
  EXPECT_EQ(host.glyphCard(0), nullptr);
  EXPECT_EQ(host.controlsCard(0), nullptr);
  EXPECT_EQ(host.lightCard(0), nullptr);
  EXPECT_EQ(host.syncCard(0), nullptr);
}
}  // namespace
