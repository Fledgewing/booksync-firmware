#include <gtest/gtest.h>
#include "test/host/WidgetGeometryAssertions.h"

#include <cstring>

#include "booksync/services/LayoutEditor.h"
#include "booksync/services/LayoutGeometry.h"
#include "booksync/services/widgets/Highlight.h"
#include "booksync/ui/widgets/Highlight.h"
using namespace booksync;
namespace {
PersonalPick saved() {
  PersonalPick p;
  p.state = PersonalState::Ready;
  p.count = 3;
  p.coverage.saved = true;
  p.coverage.origin = ReadingOrigin::ThisReader;
  std::strcpy(p.record.identity.data(), "native:verified-full-path-and-key");
  std::strcpy(p.record.passage.data(), "A synthetic saved passage, retained exactly from its native capture.");
  std::strcpy(p.record.source.data(), "Synthetic chapter");
  std::strcpy(p.record.book.title.data(), "Synthetic book");
  p.record.book.key = {{9, 1, 0, 4}, 2};
  return p;
}
TEST(HighlightProjection, NativePassageAndBookAreCopiedWithoutInventingAccountOwnership) {
  HighlightWidget out;
  const auto pick = saved();
  projectHighlightWidget(pick, {}, out);
  EXPECT_EQ(out.status.state, PersonalCardState::Ready);
  EXPECT_EQ(out.passage, pick.record.passage);
  EXPECT_EQ(out.source, pick.record.source);
  EXPECT_EQ(out.book.key, pick.record.book.key);
  EXPECT_EQ(out.status.origin, PersonalOrigin::ThisReader);
  EXPECT_EQ(out.status.total, 3u);
  EXPECT_TRUE(out.canOpen);
}
TEST(HighlightProjection, CompleteEmptyClearsPreviousPassageAndOpenTarget) {
  HighlightWidget out;
  auto pick = saved();
  projectHighlightWidget(pick, {}, out);
  pick.state = PersonalState::Empty;
  pick.count = 0;
  projectHighlightWidget(pick, {}, out);
  EXPECT_EQ(out.status.state, PersonalCardState::Empty);
  EXPECT_EQ(out.passage[0], 0);
  EXPECT_FALSE(out.canOpen);
}
TEST(HighlightProjection, NativeEvidenceSurvivesUnrelatedAccountTransitions) {
  HighlightWidget out;
  projectHighlightWidget(saved(), {PersonalCardState::Ready, {77, 9}}, out);
  EXPECT_EQ(out.status.state, PersonalCardState::Ready);
  EXPECT_TRUE(out.canOpen);
}
TEST(HighlightProjection, RetiredAccountEvidenceCannotDonateAPassageOrOpenTarget) {
  auto pick = saved();
  pick.coverage.scope = {7, 9};
  pick.coverage.origin = ReadingOrigin::Account;
  for (ReadingScope current : {ReadingScope{}, ReadingScope{7, 10}, ReadingScope{8, 9}}) {
    HighlightWidget out;
    projectHighlightWidget(pick, {PersonalCardState::Ready, current}, out);
    EXPECT_EQ(out.status.state, PersonalCardState::NotSaved);
    EXPECT_EQ(out.passage[0], 0);
    EXPECT_FALSE(out.canOpen);
  }
}
TEST(HighlightProjection, AccountPassageDoesNotPretendACatalogKeyIsALocalOpen) {
  auto pick = saved();
  pick.coverage.scope = {7, 9};
  pick.coverage.origin = ReadingOrigin::Account;
  pick.record.book.key.provenance.owner = 7;
  HighlightWidget out;
  projectHighlightWidget(pick, {PersonalCardState::Ready, {7, 9}}, out);
  EXPECT_EQ(out.status.state, PersonalCardState::Ready);
  EXPECT_EQ(out.status.origin, PersonalOrigin::Account);
  EXPECT_FALSE(out.canOpen);
}
TEST(HighlightProjection, StaleKeepsTheRealPassageAndKnownAgeIncludingZero) {
  for (unsigned age : {0u, 2u}) {
    HighlightWidget out;
    HighlightProjection options;
    options.stale = true;
    options.ageKnown = true;
    options.ageDays = age;
    projectHighlightWidget(saved(), options, out);
    EXPECT_EQ(out.status.state, PersonalCardState::Ready);
    EXPECT_TRUE(out.status.stale);
    EXPECT_EQ(out.status.ageDays, age);
    EXPECT_EQ(out.passage, saved().record.passage);
  }
}
TEST(HighlightProjection, DisabledSourceDoesNotBecomeEmptyHistory) {
  HighlightWidget out;
  HighlightProjection options;
  options.enabled = false;
  projectHighlightWidget(saved(), options, out);
  EXPECT_EQ(out.status.state, PersonalCardState::Off);
  EXPECT_FALSE(out.canOpen);
  EXPECT_EQ(out.passage[0], 0);
}
TEST(HighlightProjection, UnterminatedOrEmptyNativeValuesNeverBecomeAReadyCaption) {
  for (unsigned n = 0; n < 4; ++n) {
    auto pick = saved();
    if (n == 0) pick.record.passage.fill('a');
    if (n == 1) pick.record.book.title.fill('a');
    if (n == 2) pick.record.passage.fill(0);
    if (n == 3) pick.record.identity.fill(0);
    HighlightWidget out;
    projectHighlightWidget(pick, {}, out);
    EXPECT_NE(out.status.state, PersonalCardState::Ready);
    EXPECT_FALSE(out.canOpen);
  }
}
TEST(HighlightProjection, PoolCapAndInconsistentKnownCountAreRefused) {
  for (unsigned count : {0u, 10001u}) {
    auto pick = saved();
    pick.count = count;
    HighlightWidget out;
    projectHighlightWidget(pick, {}, out);
    EXPECT_EQ(out.status.state, count ? PersonalCardState::Oversize : PersonalCardState::Unavailable);
    EXPECT_EQ(out.passage[0], 0);
  }
}
class HighlightStates : public testing::TestWithParam<PersonalState> {};
TEST_P(HighlightStates, EverySavedSourceStateMapsExplicitly) {
  auto p = saved();
  p.state = GetParam();
  HighlightWidget out;
  projectHighlightWidget(p, {}, out);
  const auto expected = GetParam() == PersonalState::NotSaved      ? PersonalCardState::NotSaved
                        : GetParam() == PersonalState::Ready       ? PersonalCardState::Ready
                        : GetParam() == PersonalState::Empty       ? PersonalCardState::Empty
                        : GetParam() == PersonalState::Off         ? PersonalCardState::Off
                        : GetParam() == PersonalState::Unsupported ? PersonalCardState::Unsupported
                        : GetParam() == PersonalState::Oversized   ? PersonalCardState::Oversize
                                                                   : PersonalCardState::Unavailable;
  EXPECT_EQ(out.status.state, expected);
  if (expected != PersonalCardState::Ready) {
    EXPECT_FALSE(out.canOpen);
    EXPECT_EQ(out.passage[0], 0);
  }
}
INSTANTIATE_TEST_SUITE_P(All, HighlightStates,
                         testing::Values(PersonalState::NotSaved, PersonalState::Ready, PersonalState::Empty,
                                         PersonalState::Off, PersonalState::Unsupported, PersonalState::Unavailable,
                                         PersonalState::Oversized));
TEST(HighlightDrawing, MainSizeHasTwoExcerptLinesAttributionAndAnIsolatedFiftyPixelOpenTarget) {
  HighlightWidget v;
  projectHighlightWidget(saved(), {}, v);
  widgets::HighlightDrawing d;
  ASSERT_TRUE(widgets::Highlight::layoutHighlight(v, {456, 108}, d));
  EXPECT_GE(d.passage.height, 36);
  EXPECT_GT(d.attribution.width, 0);
  EXPECT_GE(d.openTarget.height, 50);
  EXPECT_GE(d.openTarget.width, 50);
  // Inline Open book belongs to attribution; its full-row hit band contains it.
  EXPECT_LE(d.openTarget.x, d.attribution.x);
  EXPECT_GE(d.openTarget.x + d.openTarget.width, d.attribution.x + d.attribution.width);
  EXPECT_LE(d.openTarget.y, d.attribution.y);
  EXPECT_GE(d.openTarget.y + d.openTarget.height, d.attribution.y + d.attribution.height);
  EXPECT_LE(d.openTarget.x + d.openTarget.width, 456);
  EXPECT_LE(d.openTarget.y + d.openTarget.height, 108);
}
TEST(HighlightDrawing, SmallOrTextOnlyCardsExposeNoTarget) {
  HighlightWidget v;
  projectHighlightWidget(saved(), {}, v);
  widgets::HighlightDrawing d;
  for (WidgetBox box : {WidgetBox{224, 108}, WidgetBox{456, 90}, WidgetBox{456, 108, 0, true}}) {
    EXPECT_FALSE(widgets::Highlight::layoutHighlight(v, box, d));
    EXPECT_EQ(d.openTarget.width, 0);
  }
}
TEST(HighlightDrawing, OversizeAndMalformedValuesShowOnlyRetry) {
  for (bool oversize : {false, true}) {
    HighlightWidget v;
    projectHighlightWidget(saved(), {}, v);
    if (oversize)
      ++v.status.bytes;
    else
      --v.status.bytes;
    widgets::HighlightDrawing d;
    ASSERT_TRUE(widgets::Highlight::layoutHighlight(v, {456, 108}, d));
    EXPECT_EQ(d.openTarget.width, 0);
    test::expectRetryBelowMessage({456,108}, d.message, d.retryTarget);
    EXPECT_EQ(d.passage.width, 0);
  }
}
}  // namespace

namespace {
class HighlightFixture final : public Library {
 public:
  HomePage page{};
  LibraryWindow data{};
  PersonalWidgetBatch cards{};
  AccountView account{};
  unsigned batches = 0, opens = 0, commands = 0;
  mutable unsigned reads = 0, personalReads = 0;
  uint32_t currentGeneration = 9;
  BookKey opened{};
  HighlightFixture() {
    page.revision = 1;
    page.cols = 2;
    page.rows = 6;
    page.count = 2;
    page.widgets[0] = {WidgetKind::Highlight, WindowSource::Unknown, 0, 0, 2, 1};
    page.widgets[1] = {WidgetKind::Browse, WindowSource::OnDevice, 0, 1, 2, 1};
    projectHighlightWidget(saved(), {}, cards.highlight);
  }
  Capabilities capabilities() const override { return {}; }
  Snapshot snapshot() const override { return {}; }
  HomePage homePage() const override { return page; }
  bool requestHomePage(uint8_t) override { return true; }
  Subscription subscribe() const override { return {data.publication, 1, true}; }
  AccountView accountView() const override { return account; }
  CommandStatus submit(Intent) override {
    ++commands;
    return CommandStatus::Unavailable;
  }
  CommandStatus open(BookKey key) override {
    if (key.provenance.generation != currentGeneration) return CommandStatus::Unavailable;
    ++opens;
    opened = key;
    return CommandStatus::Accepted;
  }
  void readWindow(LibraryWindow& out) const override {
    ++reads;
    out = data;
  }
  void readPersonalWidgets(PersonalWidgetBatch& out) const override {
    ++personalReads;
    out = cards;
  }
  bool requestBatch(WindowBatchRequest request) override {
    ++batches;
    ++data.publication;
    data.windowCount = request.count;
    data.count = 1;
    cards.requested = request.personalWidgets;
    cards.publication = data.publication;
    for (unsigned i = 0; i < request.count; ++i) {
      auto& s = data.windows[i];
      s = {};
      s.request = request.windows[i];
      s.bytes = sizeof(WindowSpan);
      s.availability = i ? Availability::Ready : Availability::Unsupported;
      if (i) {
        s.count = 1;
        s.total = 7;
        s.bytes += sizeof(BookRow);
      }
    }
    std::strcpy(data.rows[0].title.data(), "Synthetic sibling book");
    return true;
  }
};
TEST(HighlightHost, OneBatchAndOneCachedCopyServeViewsWithoutPaintQueries) {
  HighlightFixture f;
  WidgetHost h(f);
  h.enter();
  h.pollWidgets();
  EXPECT_EQ(f.batches, 1u);
  EXPECT_EQ(f.reads, 1u);
  EXPECT_EQ(f.personalReads, 1u);
  for (unsigned n = 0; n < 4; ++n) {
    EXPECT_EQ(h.view(0).viewState, WidgetState::Known);
    EXPECT_EQ(h.view(1).viewState, WidgetState::Known);
    EXPECT_NE(h.highlightCard(0), nullptr);
    EXPECT_EQ(h.widgetRows(0, {456, 108}), 1);
  }
  EXPECT_EQ(f.reads, 1u);
  EXPECT_EQ(f.personalReads, 1u);
  EXPECT_EQ(f.commands, 0u);
}
TEST(HighlightHost, OnlyTheDrawnOpenBookTargetDispatchesTheExactNativeKey) {
  HighlightFixture f;
  WidgetHost h(f);
  h.enter();
  h.pollWidgets();
  EXPECT_EQ(h.hitWidgetRow(0, {456, 108}, 35, 45), 255);
  EXPECT_EQ(h.hitWidgetRow(0, {456, 108}, 400, 60), 0);
  EXPECT_EQ(h.dispatchWidget(0), CommandStatus::Accepted);
  EXPECT_EQ(f.opens, 1u);
  EXPECT_EQ(f.opened, saved().record.book.key);
  EXPECT_EQ(f.commands, 0u);
}
TEST(HighlightHost, RetiredIndexAndSmallGeometryCannotOpenAnotherBook) {
  HighlightFixture f;
  WidgetHost h(f);
  h.enter();
  h.pollWidgets();
  f.currentGeneration = 10;
  EXPECT_EQ(h.dispatchWidget(0), CommandStatus::Unavailable);
  EXPECT_EQ(f.opens, 0u);
  EXPECT_EQ(h.widgetRows(0, {456, 98}), 0);
  EXPECT_EQ(h.hitWidgetRow(0, {456, 98}, 400, 60), 255);
}
TEST(HighlightHost, OversizeOnlyOffersRetryAndLeavesTheSiblingUsable) {
  HighlightFixture f;
  ++f.cards.highlight.status.bytes;
  WidgetHost h(f);
  h.enter();
  h.pollWidgets();
  EXPECT_EQ(h.view(0).viewState, WidgetState::Oversize);
  EXPECT_EQ(h.view(1).viewState, WidgetState::Known);
  EXPECT_EQ(h.hitWidgetRow(0, {456, 108}, 20, 45), 255);
  EXPECT_EQ(h.hitWidgetRow(0, {456, 108}, 400, 80), 0);
  EXPECT_EQ(h.dispatchWidget(0), CommandStatus::Unavailable);
  EXPECT_TRUE(h.retryWidget(0));
  EXPECT_EQ(f.batches, 2u);
  EXPECT_EQ(f.opens, 0u);
  EXPECT_EQ(f.commands, 0u);
}
TEST(HighlightHost, RetiredAccountCaptionClearsWithoutExtraLibraryReads) {
  HighlightFixture f;
  f.cards.highlight.status.owner = 7;
  f.cards.highlight.status.accountEpoch = 9;
  f.cards.highlight.status.origin = PersonalOrigin::Account;
  f.cards.highlight.canOpen = false;
  f.account.ticket = {7, 9};
  WidgetHost h(f);
  h.enter();
  h.pollWidgets();
  EXPECT_EQ(h.view(0).viewState, WidgetState::Known);
  f.account.ticket.epoch = 10;
  h.pollWidgets();
  EXPECT_EQ(h.view(0).viewState, WidgetState::NotSaved);
  EXPECT_EQ(h.highlightCard(0)->passage[0], 0);
  EXPECT_EQ(f.personalReads, 1u);
  EXPECT_EQ(h.dispatchWidget(0), CommandStatus::Unavailable);
}
TEST(HighlightHost, X3NeverRequestsOrCopiesTheNewPersonalWidget) {
  HighlightFixture f;
  f.page.textOnly = true;
  WidgetHost h(f);
  h.enter();
  h.pollWidgets();
  EXPECT_EQ(f.cards.requested, 0);
  EXPECT_EQ(f.personalReads, 0u);
  EXPECT_EQ(h.highlightCard(0), nullptr);
  ASSERT_EQ(h.page().count, 1);
  EXPECT_EQ(h.page().widgets[0].kind, WidgetKind::Browse);
  EXPECT_EQ(h.widgetRows(0, {456, 108}), 1);
  EXPECT_EQ(h.dispatchWidget(0), CommandStatus::Unavailable);
}
}  // namespace

TEST(HighlightLayout, OnlyTheApprovedWideMainSizeIsExposed) {
  EXPECT_TRUE(supportedGeometry(WidgetKind::Highlight, 2, 1));
  EXPECT_FALSE(supportedGeometry(WidgetKind::Highlight, 1, 1));
  EXPECT_FALSE(supportedGeometry(WidgetKind::Highlight, 2, 2));
}
TEST(HighlightLayout, AddPreservesTheGridAndWritesAnExplicitHiddenX3Override) {
  LayoutEditor editor;
  LayoutEdit edit;
  edit.kind = LayoutEditKind::Add;
  edit.widget = WidgetKind::Highlight;
  edit.revision = 1;
  ASSERT_EQ(editor.prepare(Layout::defaults(), "x4", edit), LayoutEditStatus::Saved);
  auto output = editor.output();
  std::string bytes(output.bytes, '\0');
  ASSERT_TRUE(output.read(output.context, 0, bytes.data(), bytes.size()));
  Layout parser;
  HomePage page;
  ASSERT_TRUE(parser.project(LayoutInput::memory(bytes.data(), bytes.size()), "x4", 0, page));
  bool found = false;
  for (unsigned n = 0; n < page.count; ++n)
    if (page.widgets[n].kind == WidgetKind::Highlight) {
      found = true;
      EXPECT_EQ(page.widgets[n].w, 2);
      EXPECT_EQ(page.widgets[n].h, 1);
    }
  EXPECT_TRUE(found);
  EXPECT_EQ(page.rows, 6);
  ASSERT_TRUE(parser.project(LayoutInput::memory(bytes.data(), bytes.size()), "x3", 0, page));
  for (unsigned n = 0; n < page.count; ++n) EXPECT_NE(page.widgets[n].kind, WidgetKind::Highlight);
  EXPECT_EQ(editor.prepare(Layout::defaults(), "x3", edit), LayoutEditStatus::Invalid);
}
