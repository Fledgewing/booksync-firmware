#include <gtest/gtest.h>

#include "booksync/services/Layout.h"
#include "booksync/services/LayoutEditor.h"
#include "booksync/services/LayoutGeometry.h"
#include "booksync/ui/WidgetHost.h"
using namespace booksync;
namespace {
class DatedLibrary final : public Library {
 public:
  HomePage page{};
  LibraryWindow data{};
  PersonalWidgetBatch personal{};
  AccountView account{};
  mutable unsigned reads = 0, personalReads = 0;
  unsigned requests = 0, opens = 0, commands = 0;
  DatedLibrary() {
    page.revision = 1;
    page.rows = 6;
    page.cols = 2;
    page.count = 2;
    for (auto& p : page.widgets) p.kind = WidgetKind::YearAgo;
    personal.yearAgo.status.bytes = sizeof(YearAgoWidget);
    personal.yearAgo.status.state = PersonalCardState::Ready;
    personal.yearAgo.status.origin = PersonalOrigin::ThisReader;
    personal.yearAgo.status.total = 1;
    personal.yearAgo.year = 2025;
    personal.yearAgo.month = 11;
    personal.yearAgo.day = 27;
    std::snprintf(personal.yearAgo.book.title.data(), 96, "Saved history");
  }
  Capabilities capabilities() const override { return {}; }
  Snapshot snapshot() const override { return {}; }
  HomePage homePage() const override { return page; }
  bool requestHomePage(uint8_t) override { return true; }
  AccountView accountView() const override { return account; }
  Subscription subscribe() const override { return {data.publication, 1, true}; }
  bool requestBatch(WindowBatchRequest batch) override {
    ++requests;
    ++data.publication;
    personal.requested = batch.personalWidgets;
    data.windowCount = batch.count;
    return true;
  }
  void readWindow(LibraryWindow& out) const override {
    ++reads;
    out = data;
  }
  void readPersonalWidgets(PersonalWidgetBatch& out) const override {
    ++personalReads;
    out = personal;
  }
  CommandStatus open(BookKey) override {
    ++opens;
    return CommandStatus::Accepted;
  }
  CommandStatus submit(Intent) override {
    ++commands;
    return CommandStatus::Accepted;
  }
};
TEST(YearAgoHost, DuplicateCardsShareOneProviderReadAndPaintUsesOnlyTheCachedBatch) {
  DatedLibrary library;
  WidgetHost host(library);
  host.enter();
  ASSERT_TRUE(host.pollWidgets());
  EXPECT_EQ(library.requests, 1u);
  EXPECT_EQ(library.personalReads, 1u);
  EXPECT_EQ(library.personal.requested, personalWidgetBit(PersonalWidget::YearAgo));
  for (unsigned i = 0; i < 20; ++i) {
    EXPECT_EQ(host.view(i % 2).viewState, WidgetState::Known);
    ASSERT_NE(host.yearAgoCard(i % 2), nullptr);
  }
  EXPECT_EQ(library.personalReads, 1u);
  EXPECT_EQ(library.reads, 1u);
}
TEST(YearAgoHost, ReadOnlyKnownCardNeverDispatchesOpenOrSync) {
  DatedLibrary library;
  WidgetHost host(library);
  host.enter();
  host.pollWidgets();
  EXPECT_EQ(host.widgetRows(0, {224, 108}), 0);
  EXPECT_EQ(host.hitWidgetRow(0, {224, 108}, 80, 70), 255);
  EXPECT_EQ(host.dispatchWidget(0), CommandStatus::Unavailable);
  EXPECT_FALSE(host.retryWidget(0));
  EXPECT_EQ(library.opens, 0u);
  EXPECT_EQ(library.commands, 0u);
}
TEST(YearAgoHost, WrongAccountEpochCannotDonateSavedHistory) {
  DatedLibrary library;
  library.account.ticket = {7, 9};
  library.personal.yearAgo.status.origin = PersonalOrigin::Account;
  library.personal.yearAgo.status.owner = 7;
  library.personal.yearAgo.status.accountEpoch = 8;
  WidgetHost host(library);
  host.enter();
  host.pollWidgets();
  EXPECT_EQ(host.yearAgoCard(0), nullptr);
  EXPECT_EQ(host.view(0).viewState, WidgetState::NotSaved);
}
TEST(YearAgoHost, X3DoesNotRequestOrReadTheNewProvider) {
  DatedLibrary library;
  library.page.textOnly = true;
  WidgetHost host(library);
  host.enter();
  host.pollWidgets();
  EXPECT_EQ(library.personal.requested, 0);
  EXPECT_EQ(library.personalReads, 0u);
  EXPECT_EQ(host.yearAgoCard(0), nullptr);
}
TEST(YearAgoLayout, AddIsOneByOneOnX4AndExplicitlyHiddenOnX3) {
  auto input = Layout::defaults();
  std::string raw(input.bytes, '\0');
  ASSERT_TRUE(input.read(input.context, 0, raw.data(), raw.size()));
  LayoutEditor editor;
  LayoutEdit edit;
  edit.kind = LayoutEditKind::Add;
  edit.widget = WidgetKind::YearAgo;
  edit.revision = 1;
  ASSERT_EQ(editor.prepare(LayoutInput::memory(raw.data(), raw.size()), "x4", edit), LayoutEditStatus::Saved);
  auto output = editor.output();
  std::string saved(output.bytes, '\0');
  ASSERT_TRUE(output.read(output.context, 0, saved.data(), saved.size()));
  Layout parser;
  HomePage x4, x3;
  ASSERT_TRUE(parser.project(LayoutInput::memory(saved.data(), saved.size()), "x4", 0, x4));
  ASSERT_TRUE(parser.project(LayoutInput::memory(saved.data(), saved.size()), "x3", 0, x3));
  ASSERT_EQ(x4.count, 4);
  EXPECT_EQ(x4.widgets[3].kind, WidgetKind::YearAgo);
  EXPECT_EQ(x4.widgets[3].w, 1);
  EXPECT_EQ(x4.widgets[3].h, 1);
  EXPECT_EQ(x3.count, 3);
  EXPECT_EQ(editor.prepare(LayoutInput::memory(raw.data(), raw.size()), "x3", edit), LayoutEditStatus::Invalid);
}
}  // namespace
