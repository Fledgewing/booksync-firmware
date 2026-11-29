#include <gtest/gtest.h>

#include <cstring>

#include "booksync/services/Layout.h"
#include "booksync/services/LayoutGeometry.h"
#include "booksync/ui/widgets/Dust.h"
using namespace booksync;
namespace {
struct LibraryFixture : Library {
  HomePage page{};
  DustWidget dust{};
  WindowBatchRequest batch{};
  LibraryWindow window{};
  unsigned batches = 0;
  mutable unsigned windows = 0, dustReads = 0;
  unsigned opens = 0, next = 0, other = 0;
  LibraryFixture() {
    page.revision = 1;
    page.cols = 2;
    page.rows = 6;
    page.count = 2;
    page.widgets[0] = {WidgetKind::Dust, WindowSource::Unknown, 0, 0, 2, 1};
    page.widgets[1] = {WidgetKind::Shelf, WindowSource::Recent, 0, 1, 2, 1};
    dust.status.state = TimeCardState::Ready;
    dust.book.key.provenance = {1, 1, 0, 0};
    std::strcpy(dust.book.title.data(), "The Slow Road");
    dust.files = 12;
    dust.totalBytes = 48ull * 1024 * 1024;
    dust.nextToken = 7;
    window.publication = 1;
  }
  Capabilities capabilities() const override { return {}; }
  Snapshot snapshot() const override { return {}; }
  HomePage homePage() const override { return page; }
  bool requestHomePage(uint8_t) override { return true; }
  Subscription subscribe() const override { return {window.publication, 1, true}; }
  bool requestBatch(WindowBatchRequest request) override {
    ++batches;
    batch = request;
    ++window.publication;
    window.windowCount = request.count;
    window.count = 0;
    for (unsigned i = 0; i < request.count; ++i) {
      auto& span = window.windows[i];
      span = {};
      span.request = request.windows[i];
      span.first = window.count;
      span.bytes = sizeof(WindowSpan);
      span.availability =
          request.windows[i].source == WindowSource::Unknown ? Availability::Unsupported : Availability::Ready;
      if (span.availability == Availability::Ready) {
        span.total = 1;
        span.count = 1;
        span.bytes += sizeof(BookRow);
        auto& row = window.rows[window.count++];
        row = {};
        std::strcpy(row.title.data(), "Sibling book");
      }
    }
    return true;
  }
  void readWindow(LibraryWindow& out) const override {
    ++windows;
    out = window;
  }
  void readDust(DustWidget& out) const override {
    ++dustReads;
    out = dust;
  }
  CommandStatus open(BookKey key) override {
    if (!(key == dust.book.key)) return CommandStatus::Unavailable;
    ++opens;
    return CommandStatus::Accepted;
  }
  bool nextDust(uint64_t token) override {
    if (token != dust.nextToken) return false;
    ++next;
    return true;
  }
  CommandStatus submit(Intent) override {
    ++other;
    return CommandStatus::Accepted;
  }
};
constexpr WidgetBox mainBox{448, 104, 20, false, true};
}  // namespace
TEST(DustHost, OneProjectionAndRequestServeDuplicateWidgetsAndKeepSiblingBooks) {
  LibraryFixture library;
  library.page.count = 3;
  library.page.widgets[2] = library.page.widgets[0];
  WidgetHost host(library);
  host.enter();
  ASSERT_TRUE(host.pollWidgets());
  EXPECT_TRUE(library.batch.dust);
  EXPECT_EQ(library.batches, 1u);
  EXPECT_EQ(library.dustReads, 1u);
  EXPECT_EQ(library.windows, 1u);
  EXPECT_EQ(host.view(0).viewState, WidgetState::Known);
  EXPECT_EQ(host.view(2).viewState, WidgetState::Known);
  EXPECT_EQ(host.view(1).viewState, WidgetState::Known);
  EXPECT_EQ(host.view(1).count, 1);
}
TEST(DustHost, PaintViewsAndGeometryNeverReadLibraryAgain) {
  LibraryFixture library;
  WidgetHost host(library);
  host.enter();
  ASSERT_TRUE(host.pollWidgets());
  for (unsigned i = 0; i < 10; ++i) {
    host.view(0);
    host.dustCard(0);
    host.widgetRows(0, mainBox);
    host.hitWidgetRow(0, mainBox, 330, 60);
  }
  EXPECT_EQ(library.dustReads, 1u);
  EXPECT_EQ(library.windows, 1u);
  EXPECT_EQ(library.batches, 1u);
}
TEST(DustHost, OpenAndNextUseOnlyTheirExistingLibraryCommands) {
  LibraryFixture library;
  WidgetHost host(library);
  host.enter();
  host.pollWidgets();
  EXPECT_EQ(host.widgetRows(0, mainBox), 2);
  EXPECT_EQ(host.dispatchWidget(0, 0), CommandStatus::Accepted);
  EXPECT_EQ(host.dispatchWidget(0, 1), CommandStatus::Accepted);
  EXPECT_EQ(host.dispatchWidget(0, 2), CommandStatus::Unavailable);
  EXPECT_EQ(library.opens, 1u);
  EXPECT_EQ(library.next, 1u);
  EXPECT_EQ(library.other, 0u);
}
TEST(DustHost, OnlyVisibleCoverOpenAndNextTargetsDispatch) {
  LibraryFixture library;
  WidgetHost host(library);
  host.enter();
  host.pollWidgets();
  EXPECT_EQ(host.hitWidgetRow(0, mainBox, 20, 60), 0);
  EXPECT_EQ(host.hitWidgetRow(0, mainBox, 330, 60), 0);
  EXPECT_EQ(host.hitWidgetRow(0, mainBox, 400, 60), 1);
  EXPECT_EQ(host.hitWidgetRow(0, mainBox, 170, 60), 255);
  EXPECT_EQ(host.hitWidgetRow(0, mainBox, 330, 10), 255);
  EXPECT_EQ(host.hitWidgetRow(0, {448, 88, 20, false, true}, 330, 60), 255);
  EXPECT_EQ(host.widgetRows(0, {448, 88, 20, false, true}), 0);
}
TEST(DustHost, OldCachedNextTokenCannotAffectANewerProviderPublication) {
  LibraryFixture library;
  WidgetHost host(library);
  host.enter();
  host.pollWidgets();
  ++library.dust.nextToken;
  EXPECT_EQ(host.dispatchWidget(0, 1), CommandStatus::Unavailable);
  EXPECT_EQ(library.next, 0u);
}
class DustHostStateTest : public testing::TestWithParam<TimeCardState> {};
TEST_P(DustHostStateTest, SourceStateMapsWithoutFabricatedRowsOrListDestinations) {
  const auto state = GetParam();
  LibraryFixture library;
  library.dust.status.state = state;
  WidgetHost host(library);
  host.enter();
  host.pollWidgets();
  const auto expected = state == TimeCardState::Empty         ? WidgetState::Empty
                        : state == TimeCardState::Off         ? WidgetState::Off
                        : state == TimeCardState::Unsupported ? WidgetState::Unsupported
                        : state == TimeCardState::Unavailable ? WidgetState::Error
                        : state == TimeCardState::Oversize    ? WidgetState::Oversize
                                                              : WidgetState::NotSaved;
  EXPECT_EQ(host.view(0).viewState, expected);
  EXPECT_EQ(host.widgetRows(0, mainBox), 0);
  EXPECT_EQ(host.dispatchWidget(0, 0), CommandStatus::Unavailable);
  EXPECT_EQ(library.opens + library.next + library.other, 0u);
  EXPECT_EQ(host.view(1).viewState, WidgetState::Known);
}
INSTANTIATE_TEST_SUITE_P(EveryState, DustHostStateTest,
                         testing::Values(TimeCardState::Empty, TimeCardState::NotSaved, TimeCardState::Off,
                                         TimeCardState::Unsupported, TimeCardState::Unavailable,
                                         TimeCardState::Oversize));
TEST(DustHost, RetryOnlyHasAVisibleErrorTargetAndSmallTilesHaveNone) {
  LibraryFixture library;
  library.dust.status.state = TimeCardState::Oversize;
  WidgetHost host(library);
  host.enter();
  host.pollWidgets();
  EXPECT_EQ(host.hitWidgetRow(0, mainBox, 410, 80), 0);
  EXPECT_EQ(host.hitWidgetRow(0, mainBox, 10, 80), 255);
  EXPECT_EQ(host.hitWidgetRow(0, {448, 88, 20, false, true}, 410, 80), 255);
  EXPECT_TRUE(host.retryWidget(0));
  EXPECT_EQ(library.batches, 2u);
}
TEST(DustHost, TextProfileNeverRequestsOrReadsLocalEligibility) {
  LibraryFixture library;
  library.page.textOnly = true;
  WidgetHost host(library);
  host.enter();
  host.pollWidgets();
  EXPECT_FALSE(library.batch.dust);
  EXPECT_EQ(library.dustReads, 0u);
  ASSERT_EQ(host.page().count, 1);
  EXPECT_EQ(host.page().widgets[0].kind, WidgetKind::Shelf);
  EXPECT_EQ(host.dustCard(0), nullptr);
  EXPECT_EQ(host.widgetRows(0, {448, 104, 20, true, false}), 1);
  EXPECT_EQ(host.dispatchWidget(0, 0), CommandStatus::Unavailable);
}
TEST(DustHost, EnteringAnotherPageRetiresThePriorCachedAction) {
  LibraryFixture library;
  WidgetHost host(library);
  host.enter();
  host.pollWidgets();
  host.enter(1);
  EXPECT_EQ(host.dispatchWidget(0, 1), CommandStatus::Unavailable);
  const auto* value = host.dustCard(0);
  EXPECT_TRUE(!value || value->nextToken == 0);
}
TEST(DustSizes, OnlyApprovedMainGeometryIsInstalledOnX4) {
  WidgetKind kind;
  EXPECT_TRUE(Layout::installedKind("dust", false, kind));
  EXPECT_EQ(kind, WidgetKind::Dust);
  EXPECT_FALSE(Layout::installedKind("dust", true, kind));
  EXPECT_TRUE(supportedGeometry(WidgetKind::Dust, 2, 1));
  EXPECT_FALSE(supportedGeometry(WidgetKind::Dust, 1, 1));
  EXPECT_FALSE(supportedGeometry(WidgetKind::Dust, 2, 2));
}
