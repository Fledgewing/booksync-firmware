// SPDX-License-Identifier: GPL-3.0-or-later
#include <gtest/gtest.h>

#include "booksync/services/Layout.h"
#include "booksync/services/LayoutGeometry.h"
#include "booksync/ui/WidgetHost.h"
#include "booksync/ui/widgets/Word.h"
using namespace booksync;
namespace {
class WordLibrary final : public Library {
 public:
  HomePage page{};
  LibraryWindow window{};
  WordWidget wordValue{};
  unsigned batches = 0, commands = 0;
  mutable unsigned copies = 0, reads = 0;
  WordLibrary() {
    page.revision = 1;
    page.pages = 1;
    page.cols = 2;
    page.rows = 6;
    page.count = 2;
    page.widgets[0] = {WidgetKind::Word, WindowSource::Unknown, 0, 0, 1, 1};
    page.widgets[1] = {WidgetKind::Browse, WindowSource::OnDevice, 0, 1, 2, 1};
    wordValue.state = StatsCardState::Ready;
    wordValue.canLookup = true;
    wordValue.revision = 7;
    wordValue.total = 3;
    std::snprintf(wordValue.word.data(), wordValue.word.size(), "luminous");
  }
  Capabilities capabilities() const override { return {}; }
  Snapshot snapshot() const override { return {}; }
  CommandStatus lookupWord(uint64_t revision) override {
    ++commands;
    EXPECT_EQ(revision, 7u);
    return CommandStatus::Accepted;
  }
  CommandStatus submit(Intent) override {
    ++commands;
    return CommandStatus::Accepted;
  }
  HomePage homePage() const override { return page; }
  bool requestHomePage(uint8_t) override { return true; }
  Subscription subscribe() const override { return {window.publication, 1, true}; }
  bool requestBatch(WindowBatchRequest request) override {
    ++batches;
    EXPECT_EQ(request.word, !page.textOnly);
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
  void readWordWidget(WordWidget& out) const override {
    ++copies;
    out = wordValue;
  }
};
}  // namespace
TEST(WordHost, OneCachedCopyServesRepeatedPaintAndPreservesSiblingBooks) {
  WordLibrary lib;
  WidgetHost host(lib);
  host.enter();
  host.pollWidgets();
  for (unsigned i = 0; i < 50; ++i) {
    EXPECT_EQ(host.view(0).viewState, WidgetState::Known);
    EXPECT_EQ(host.wordCard(0)->revision, 7u);
    EXPECT_EQ(host.widgetRows(0, {224, 108, 16, false, true}), 1);
    EXPECT_EQ(host.hitWidgetRow(0, {224, 108, 16, false, true}, 12, 35), 255);
    host.pollWidgets();
  }
  EXPECT_EQ(lib.batches, 1u);
  EXPECT_EQ(lib.copies, 1u);
  EXPECT_EQ(lib.reads, 1u);
  EXPECT_EQ(lib.commands, 0u);
  EXPECT_EQ(host.dispatchWidget(0), CommandStatus::Accepted);
  EXPECT_EQ(lib.commands, 1u);
  EXPECT_EQ(host.view(1).total, 7u);
}
TEST(WordHost, ErrorRetryIsLimitedToItsVisibleTargetAndDoesNotDispatch) {
  WordLibrary lib;
  lib.wordValue.state = StatsCardState::Unavailable;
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
TEST(WordHost, ReplacementAndX3CannotRetainThePreviousNativeTime) {
  WordLibrary lib;
  WidgetHost host(lib);
  host.enter();
  host.pollWidgets();
  lib.wordValue.clear();
  ++lib.window.publication;
  host.pollWidgets();
  EXPECT_EQ(host.view(0).viewState, WidgetState::NotSaved);
  EXPECT_FALSE(host.wordCard(0)->canLookup);
  lib.page.textOnly = true;
  ++lib.page.revision;
  host.pollWidgets();
  EXPECT_EQ(host.wordCard(0), nullptr);
  EXPECT_EQ(lib.copies, 2u);
}
TEST(WordLayout, ApprovedMainSizeAndProfileExclusion) {
  EXPECT_TRUE(supportedGeometry(WidgetKind::Word, 1, 1));
  EXPECT_FALSE(supportedGeometry(WidgetKind::Word, 2, 1));
  EXPECT_FALSE(supportedGeometry(WidgetKind::Word, 2, 2));
  WidgetKind kind;
  EXPECT_TRUE(Layout::installedKind("word", false, kind));
  EXPECT_EQ(kind, WidgetKind::Word);
  EXPECT_FALSE(Layout::installedKind("word", true, kind));
}

TEST(WordHost, VisibleLookupRowIsClickableWithOrWithoutContextOnBothProfiles) {
  for (bool context : {false,true}) for (bool touch : {false,true}) {
    WordLibrary lib;
    if (context) lib.wordValue.definition[0] = 'A';
    WidgetHost host(lib);
    host.enter();
    ASSERT_TRUE(host.pollWidgets());
    const WidgetBox box{224,108,16,false,touch};
    widgets::WordDrawing drawing;
    ASSERT_TRUE(widgets::Word::layoutWord(lib.wordValue, box, drawing));
    const auto source = drawing.source;
    for (int x : {source.x, source.x + source.width - 1})
      for (int y : {source.y, source.y + source.height - 1})
        EXPECT_EQ(host.hitWidgetRow(0, box, x,y), 0);
    EXPECT_EQ(host.hitWidgetRow(0, box, drawing.lookup.x, drawing.lookup.y - 1), 255);
    EXPECT_EQ(host.hitWidgetRow(0, box, drawing.lookup.x, drawing.lookup.y + drawing.lookup.height), 255);
    EXPECT_EQ(lib.commands, 0u);
    EXPECT_EQ(host.dispatchWidget(0), CommandStatus::Accepted);
    EXPECT_EQ(lib.commands, 1u);
  }
}
