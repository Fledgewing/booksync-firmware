// SPDX-License-Identifier: GPL-3.0-or-later
#include <gtest/gtest.h>

#include "booksync/ui/WidgetHost.h"
using namespace booksync;
namespace {
class TextLibrary final : public Library {
 public:
  WindowBatchRequest batch{};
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
    return true;
  }
};
TEST(WidgetProfileTextHost, ProductionHostLinksWithOnlyRetainedRenderers) {
  static_assert(sizeof(WidgetHost) < 10000);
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
}
}  // namespace
