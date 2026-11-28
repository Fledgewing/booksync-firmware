// SPDX-License-Identifier: GPL-3.0-or-later
#include <gtest/gtest.h>

#include "booksync/services/Layout.h"
#include "booksync/services/LayoutGeometry.h"
#include "booksync/ui/WidgetHost.h"
#include "booksync/ui/widgets/Buddy.h"
using namespace booksync;
namespace {
class BuddyLibrary final : public Library {
 public:
  HomePage page{};
  LibraryWindow window{};
  BuddyWidget buddy{};
  unsigned batches = 0, commands = 0;
  mutable unsigned copies = 0, reads = 0;
  BuddyLibrary() {
    page.revision = 1;
    page.pages = 1;
    page.cols = 2;
    page.rows = 6;
    page.count = 2;
    page.widgets[0] = {WidgetKind::Buddy, WindowSource::Unknown, 0, 0, 1, 1};
    page.widgets[1] = {WidgetKind::Browse, WindowSource::OnDevice, 0, 1, 2, 1};
    buddy.state = StatsCardState::Ready;
    buddy.timeKnown = true;
    buddy.seconds = 1440;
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
    EXPECT_EQ(request.buddy, !page.textOnly);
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
  void readBuddyWidget(BuddyWidget& out) const override {
    ++copies;
    out = buddy;
  }
};
}  // namespace
TEST(BuddyHost, OneCachedCopyServesRepeatedPaintAndPreservesSiblingBooks) {
  BuddyLibrary lib;
  WidgetHost host(lib);
  host.enter();
  host.pollWidgets();
  for (unsigned i = 0; i < 50; ++i) {
    EXPECT_EQ(host.view(0).viewState, WidgetState::Known);
    EXPECT_EQ(host.buddyCard(0)->seconds, 1440u);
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
TEST(BuddyHost, ErrorRetryIsLimitedToItsVisibleTargetAndDoesNotDispatch) {
  BuddyLibrary lib;
  lib.buddy.state = StatsCardState::Unavailable;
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
TEST(BuddyHost, ReplacementAndX3CannotRetainThePreviousNativeTime) {
  BuddyLibrary lib;
  WidgetHost host(lib);
  host.enter();
  host.pollWidgets();
  lib.buddy.clear();
  ++lib.window.publication;
  host.pollWidgets();
  EXPECT_EQ(host.view(0).viewState, WidgetState::NotSaved);
  EXPECT_FALSE(host.buddyCard(0)->timeKnown);
  lib.page.textOnly = true;
  ++lib.page.revision;
  host.pollWidgets();
  EXPECT_EQ(host.buddyCard(0), nullptr);
  EXPECT_EQ(lib.copies, 2u);
}
TEST(BuddyLayout, ApprovedMainSizeAndProfileExclusion) {
  EXPECT_TRUE(supportedGeometry(WidgetKind::Buddy, 1, 1));
  EXPECT_FALSE(supportedGeometry(WidgetKind::Buddy, 2, 1));
  EXPECT_FALSE(supportedGeometry(WidgetKind::Buddy, 2, 2));
  WidgetKind kind;
  EXPECT_TRUE(Layout::installedKind("buddy", false, kind));
  EXPECT_EQ(kind, WidgetKind::Buddy);
  EXPECT_FALSE(Layout::installedKind("buddy", true, kind));
}
