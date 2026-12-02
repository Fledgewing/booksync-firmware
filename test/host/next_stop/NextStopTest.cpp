// SPDX-License-Identifier: GPL-3.0-or-later
#include <gtest/gtest.h>
#include "test/host/WidgetGeometryAssertions.h"

#include <cstring>

#include "booksync/services/Layout.h"
#include "booksync/services/LayoutEditor.h"
#include "booksync/services/LayoutGeometry.h"
#include "booksync/services/widgets/NextStop.h"
#include "booksync/ui/EditorAddRemove.h"
#include "booksync/ui/widgets/NextStop.h"
using namespace booksync;
namespace {
reader::ChapterValue route() {
  reader::ChapterValue v;
  v.open = 7;
  v.revision = 9;
  v.state = reader::ChapterState::Ready;
  v.format = 1;
  std::strcpy(v.book.data(), "Synthetic book");
  std::strcpy(v.current.data(), "River paths");
  std::strcpy(v.next.data(), "Across the water");
  v.chapter = 2;
  v.remaining = 4;
  v.toNextKnown = v.toEndKnown = true;
  v.toNextSeconds = 720;
  v.toEndSeconds = 7200;
  return v;
}
}  // namespace
TEST(NextStopProjection, PreservesNativeRouteAndIndependentPaceEvidence) {
  auto r = route();
  NextStopWidget v;
  projectNextStopWidget(r, {}, v);
  EXPECT_EQ(v.state, RouteCardState::Ready);
  EXPECT_EQ(v.chapter, 3);
  EXPECT_EQ(v.remaining, 4);
  EXPECT_STREQ(v.current.data(), "River paths");
  EXPECT_STREQ(v.next.data(), "Across the water");
  EXPECT_EQ(v.nextSeconds, 720u);
  EXPECT_EQ(v.endSeconds, 7200u);
  r.toNextKnown = false;
  projectNextStopWidget(r, {}, v);
  EXPECT_FALSE(v.nextKnown);
  EXPECT_EQ(v.nextSeconds, 0u);
  EXPECT_TRUE(v.endKnown);
}
TEST(NextStopProjection, KnownZeroIsDifferentFromUnknownPace) {
  auto r = route();
  r.toNextSeconds = r.toEndSeconds = 0;
  NextStopWidget v;
  projectNextStopWidget(r, {}, v);
  EXPECT_TRUE(v.nextKnown);
  EXPECT_TRUE(v.endKnown);
  EXPECT_EQ(v.nextSeconds, 0u);
  r.toNextKnown = r.toEndKnown = false;
  projectNextStopWidget(r, {}, v);
  EXPECT_EQ(v.state, RouteCardState::Ready);
  EXPECT_FALSE(v.nextKnown);
  EXPECT_FALSE(v.endKnown);
}
TEST(NextStopProjection, LastChapterDoesNotInventANextChapterOrSeriesBook) {
  auto r = route();
  r.remaining = 0;
  r.next.fill(0);
  r.toNextKnown = false;
  NextStopWidget v;
  projectNextStopWidget(r, {}, v);
  EXPECT_EQ(v.state, RouteCardState::Ready);
  EXPECT_EQ(v.remaining, 0);
  EXPECT_EQ(v.next[0], 0);
  EXPECT_FALSE(v.nextKnown);
  EXPECT_TRUE(v.endKnown);
}
TEST(NextStopProjection, StaleRetainsTheSavedRouteAndKnownAge) {
  NextStopWidget v;
  RouteProjection o;
  o.stale = o.ageKnown = true;
  o.ageDays = 2;
  projectNextStopWidget(route(), o, v);
  EXPECT_EQ(v.state, RouteCardState::Ready);
  EXPECT_TRUE(v.stale);
  EXPECT_TRUE(v.ageKnown);
  EXPECT_EQ(v.ageDays, 2u);
  EXPECT_STREQ(v.current.data(), "River paths");
}
TEST(NextStopProjection, NativeAbsenceAndUnsupportedStatesAreDistinctAndRetireCaptions) {
  auto r = route();
  NextStopWidget v;
  for (auto [source, want] : {std::pair{reader::ChapterState::NotSaved, RouteCardState::NotSaved},
                              {reader::ChapterState::NoContents, RouteCardState::Empty},
                              {reader::ChapterState::Unsupported, RouteCardState::Unsupported},
                              {reader::ChapterState::Unavailable, RouteCardState::Unavailable},
                              {reader::ChapterState::Oversize, RouteCardState::Oversize}}) {
    projectNextStopWidget(r, {}, v);
    r.state = source;
    projectNextStopWidget(r, {}, v);
    EXPECT_EQ(v.state, want);
    EXPECT_EQ(v.current[0], 0);
    EXPECT_EQ(v.next[0], 0);
    EXPECT_FALSE(v.nextKnown);
    r = route();
  }
}
TEST(NextStopProjection, OffAndExplicitProviderStatesCannotExposePriorValues) {
  NextStopWidget v;
  RouteProjection o;
  o.enabled = false;
  projectNextStopWidget(route(), o, v);
  EXPECT_EQ(v.state, RouteCardState::Off);
  EXPECT_EQ(v.current[0], 0);
  for (auto state : {RouteCardState::Empty, RouteCardState::NotSaved, RouteCardState::Unsupported,
                     RouteCardState::Unavailable, RouteCardState::Oversize}) {
    o = {};
    o.availability = state;
    projectNextStopWidget(route(), o, v);
    EXPECT_EQ(v.state, state);
    EXPECT_EQ(v.current[0], 0);
  }
}
TEST(NextStopProjection, MalformedSavedRouteFailsClosed) {
  for (unsigned bad = 0; bad < 6; ++bad) {
    auto r = route();
    if (bad == 0) r.open = 0;
    if (bad == 1) r.current.fill('x');
    if (bad == 2) r.next.fill(0);
    if (bad == 3) r.chapter = 4096;
    if (bad == 4) r.toNextSeconds = 7776001;
    if (bad == 5) r.state = static_cast<reader::ChapterState>(255);
    NextStopWidget v;
    projectNextStopWidget(r, {}, v);
    EXPECT_EQ(v.state, RouteCardState::Unavailable);
    EXPECT_EQ(v.current[0], 0);
  }
}
TEST(NextStopDrawing, ThreeColumnsAndArrowsFitMainSizeWithoutActions) {
  NextStopWidget v;
  projectNextStopWidget(route(), {}, v);
  widgets::NextStopDrawing d;
  ASSERT_TRUE(widgets::NextStop::layoutNextStop(v, {456, 108, 16, false, true}, d));
  EXPECT_LT(d.current.x, d.next.x);
  EXPECT_LT(d.next.x, d.endCaption.x);
  EXPECT_EQ(d.retryTarget.width, 0);
  for (auto c : {d.current, d.next, d.endCaption, d.currentHeading, d.nextHeading, d.endHeading}) {
    EXPECT_GE(c.x, 0);
    EXPECT_GE(c.y, 0);
    EXPECT_LE(c.x + c.width, 456);
    EXPECT_LE(c.y + c.height, 108);
  }
}
TEST(NextStopDrawing, StaleFooterDoesNotOverlapRouteAndMalformedPayloadIsIsolated) {
  NextStopWidget v;
  RouteProjection o;
  o.stale = true;
  projectNextStopWidget(route(), o, v);
  widgets::NextStopDrawing d;
  ASSERT_TRUE(widgets::NextStop::layoutNextStop(v, {448, 104, 16, false, false}, d));
  EXPECT_LE(d.current.y + d.current.height, d.stale.y);
  ++v.bytes;
  EXPECT_EQ(widgets::NextStop::routeState(v), RouteCardState::Oversize);
  ASSERT_TRUE(widgets::NextStop::layoutNextStop(v, {448, 104, 16, false, false}, d));
  test::expectRetryBelowMessage({448,104,16,false,false}, d.message, d.retryTarget);
  EXPECT_EQ(d.current.width, 0);
}
TEST(NextStopDrawing, TextOnlyAndUndersizedCardsNeverExposeInvisibleRetry) {
  NextStopWidget v;
  v.state = RouteCardState::Unavailable;
  widgets::NextStopDrawing d;
  EXPECT_FALSE(widgets::NextStop::layoutNextStop(v, {456, 108, 16, true, false}, d));
  EXPECT_EQ(d.retryTarget.width, 0);
  EXPECT_FALSE(widgets::NextStop::layoutNextStop(v, {456, 90, 16, false, false}, d));
  EXPECT_EQ(d.retryTarget.width, 0);
}
namespace {
struct RouteLibrary final : Library {
  HomePage page{};
  LibraryWindow windowValue{};
  NextStopWidget routeValue{};
  unsigned requests = 0, commands = 0;
  mutable unsigned copies = 0, routeCopies = 0;
  WindowBatchRequest last{};
  RouteLibrary() {
    page.revision = 1;
    page.cols = 2;
    page.rows = 6;
    page.count = 2;
    page.widgets[0] = {WidgetKind::NextStop, WindowSource::Unknown, 0, 0, 2, 1};
    page.widgets[1] = {WidgetKind::Browse, WindowSource::OnDevice, 0, 1, 2, 1};
    projectNextStopWidget(route(), {}, routeValue);
  }
  Capabilities capabilities() const override { return {}; }
  Snapshot snapshot() const override { return {}; }
  HomePage homePage() const override { return page; }
  bool requestHomePage(uint8_t) override { return true; }
  Subscription subscribe() const override { return {windowValue.publication, 1, true}; }
  CommandStatus submit(Intent) override {
    ++commands;
    return CommandStatus::Accepted;
  }
  bool requestBatch(WindowBatchRequest b) override {
    last = b;
    ++requests;
    ++windowValue.publication;
    windowValue.windowCount = b.count;
    return true;
  }
  void readWindow(LibraryWindow& out) const override {
    ++copies;
    out = windowValue;
  }
  void readNextStopWidget(NextStopWidget& out) const override {
    ++routeCopies;
    out = routeValue;
  }
};
}  // namespace
TEST(NextStopHost, OneConcreteCopyServesRepeatedPaintAndTheCardIsReadOnly) {
  RouteLibrary lib;
  WidgetHost host(lib);
  host.enter();
  ASSERT_TRUE(host.pollWidgets());
  EXPECT_TRUE(lib.last.nextStop);
  EXPECT_EQ(lib.requests, 1u);
  EXPECT_EQ(lib.routeCopies, 1u);
  for (unsigned i = 0; i < 20; ++i) {
    EXPECT_EQ(host.view(0).viewState, WidgetState::Known);
    EXPECT_NE(host.nextStopCard(0), nullptr);
    EXPECT_EQ(host.widgetRows(0, {456, 108, 16, false, true}), 0);
    EXPECT_EQ(host.dispatchWidget(0), CommandStatus::Unavailable);
  }
  EXPECT_EQ(lib.routeCopies, 1u);
  EXPECT_EQ(lib.copies, 1u);
  EXPECT_EQ(lib.commands, 0u);
  EXPECT_FALSE(host.pollWidgets());
}
TEST(NextStopHost, ANewNativeCaptureRetiresCachedCaptionsOnTheNextPublication) {
  RouteLibrary lib;
  WidgetHost host(lib);
  host.enter();
  host.pollWidgets();
  lib.routeValue.clear();
  ++lib.windowValue.publication;
  ASSERT_TRUE(host.pollWidgets());
  EXPECT_EQ(host.view(0).viewState, WidgetState::NotSaved);
  EXPECT_EQ(host.nextStopCard(0)->current[0], 0);
  EXPECT_EQ(lib.routeCopies, 2u);
}
TEST(NextStopHost, OversizeRetryIsIsolatedAndUndrawnOrReadOnlyTargetsAreNotRows) {
  RouteLibrary lib;
  ++lib.routeValue.bytes;
  WidgetHost host(lib);
  host.enter();
  host.pollWidgets();
  EXPECT_EQ(host.view(0).viewState, WidgetState::Oversize);
  EXPECT_EQ(host.hitWidgetRow(0, {456, 90, 16, false, false}, 420, 70), 255);
  EXPECT_EQ(host.hitWidgetRow(0, {456, 108, 16, false, true}, 20, 50), 255);
  EXPECT_EQ(host.hitWidgetRow(0, {456, 108, 16, false, true}, 420, 80), 0);
  EXPECT_TRUE(host.retryWidget(0));
  EXPECT_EQ(lib.requests, 2u);
  EXPECT_EQ(lib.commands, 0u);
}

class RouteStates : public testing::TestWithParam<RouteCardState> {};
TEST_P(RouteStates, EachApprovedStateHasAnIndependentBoundedProjection) {
  auto source = route();
  RouteProjection options;
  options.availability = GetParam();
  NextStopWidget out;
  projectNextStopWidget(source, options, out);
  EXPECT_EQ(out.state, GetParam());
  EXPECT_EQ(widgets::NextStop::routeState(out), GetParam());
  if (GetParam() != RouteCardState::Ready) {
    EXPECT_EQ(out.current[0], 0);
    EXPECT_FALSE(out.nextKnown);
  }
}
INSTANTIATE_TEST_SUITE_P(Approved, RouteStates,
                         testing::Values(RouteCardState::Ready, RouteCardState::NotSaved, RouteCardState::Empty,
                                         RouteCardState::Off, RouteCardState::Unsupported, RouteCardState::Unavailable,
                                         RouteCardState::Oversize));
TEST(NextStopLayout, MainSizeOnlyAndSavedCustomGridRemainsIntact) {
  EXPECT_TRUE(supportedGeometry(WidgetKind::NextStop, 2, 1));
  EXPECT_FALSE(supportedGeometry(WidgetKind::NextStop, 1, 1));
  EXPECT_FALSE(supportedGeometry(WidgetKind::NextStop, 2, 2));
  EXPECT_FALSE(supportedGeometry(WidgetKind::Count, 2, 2));
  const auto defaults = Layout::defaults();
  std::string raw(defaults.bytes, '\0');
  ASSERT_TRUE(defaults.read(defaults.context, 0, raw.data(), raw.size()));
  const std::string grid = R"("x4":{"cols":2,"rows":6})";
  const auto at = raw.find(grid);
  ASSERT_NE(at, std::string::npos);
  raw.replace(at, grid.size(), R"("x4":{"cols":2,"rows":7})");
  LayoutEditor editor;
  LayoutEdit edit;
  edit.kind = LayoutEditKind::Add;
  edit.widget = WidgetKind::NextStop;
  edit.revision = 1;
  ASSERT_EQ(editor.prepare(LayoutInput::memory(raw.data(), raw.size()), "x4", edit), LayoutEditStatus::Saved);
  auto output = editor.output();
  std::string saved(output.bytes, '\0');
  ASSERT_TRUE(output.read(output.context, 0, saved.data(), saved.size()));
  Layout parser;
  HomePage page;
  ASSERT_TRUE(parser.project(LayoutInput::memory(saved.data(), saved.size()), "x4", 0, page));
  EXPECT_EQ(page.rows, 7);
  bool found = false;
  for (unsigned i = 0; i < page.count; ++i)
    if (page.widgets[i].kind == WidgetKind::NextStop) {
      found = true;
      EXPECT_EQ(page.widgets[i].w, 2);
      EXPECT_EQ(page.widgets[i].h, 1);
    }
  EXPECT_TRUE(found);
  ASSERT_TRUE(parser.project(LayoutInput::memory(saved.data(), saved.size()), "x3", 0, page));
  for (unsigned i = 0; i < page.count; ++i) EXPECT_NE(page.widgets[i].kind, WidgetKind::NextStop);
}
TEST(WidgetCatalogWindow, ThirtyTypesKeepTheFocusedChoiceVisibleWithoutShrinkingTargets) {
  auto w = widgetEditorWindow(30, 0, 10, 0);
  EXPECT_EQ(w.first, 0);
  EXPECT_EQ(w.count, 10);
  w = widgetEditorWindow(30, 29, 10, w.first);
  EXPECT_EQ(w.first, 20);
  EXPECT_EQ(w.count, 10);
  w = widgetEditorWindow(30, 28, 10, w.first);
  EXPECT_EQ(w.first, 20);
  w = widgetEditorWindow(30, 20, 10, w.first);
  EXPECT_EQ(w.first, 20);
  w = widgetEditorWindow(30, 19, 10, w.first);
  EXPECT_EQ(w.first, 19);
  w = widgetEditorWindow(30, 0, 10, w.first);
  EXPECT_EQ(w.first, 0);
}
TEST(WidgetCatalogWindow, CapacityChangesAndEmptyListsNeverExposeAnOffscreenChoice) {
  auto w = widgetEditorWindow(30, 29, 4, 20);
  EXPECT_EQ(w.first, 26);
  EXPECT_EQ(w.count, 4);
  w = widgetEditorWindow(3, 2, 10, w.first);
  EXPECT_EQ(w.first, 0);
  EXPECT_EQ(w.count, 3);
  EXPECT_EQ(widgetEditorWindow(0, 0, 10, 0).count, 0);
  EXPECT_EQ(widgetEditorWindow(30, 0, 0, 0).count, 0);
  w = widgetEditorWindow(30, 255, 10, 255);
  EXPECT_EQ(w.first, 20);
  EXPECT_EQ(w.count, 10);
}
TEST(WidgetCatalogWindow, AddOffersEveryConcreteInstalledKindAndKeepsOnlyThreeOnX3) {
  RouteLibrary lib;
  EditorAddRemove editor(lib);
  editor.enter();
  editor.chooseEditor(lib.page.count);
  ASSERT_EQ(editor.panel(), EditorAddRemove::Panel::Add);
  EXPECT_EQ(editor.rows(), static_cast<unsigned>(WidgetKind::Count) - 1);
  lib.page.textOnly = true;
  EXPECT_EQ(editor.rows(), 3);
}

// Keep the historical case name for external failure references. The approved
// current state layout puts the explanation ABOVE Retry, with eight pixels clear.
TEST(NextStopLayout, ErrorExplanationFitsBesideRetryAtCompactDensity) {
  NextStopWidget value;
  value.bytes = sizeof(value);
  value.state = RouteCardState::Oversize;
  widgets::NextStopDrawing drawing;
  ASSERT_TRUE(widgets::NextStop::layoutNextStop(value, {448, 104}, drawing));
  test::expectRetryBelowMessage({448,104}, drawing.message, drawing.retryTarget);
}

TEST(NextStopDrawing, RouteGroupsUseSpecimenColumnsAndVerticallyCenteredCaptions) {
  NextStopWidget value;
  projectNextStopWidget(route(), {}, value);
  widgets::NextStopDrawing d;
  ASSERT_TRUE(widgets::NextStop::layoutNextStop(value, {456, 108}, d));
  EXPECT_EQ(d.currentHeading.y, 47);
  EXPECT_EQ(d.nextHeading.y, 38);
  EXPECT_EQ(d.endHeading.y, 47);
  EXPECT_EQ(d.next.x, 172);
  EXPECT_EQ(d.endCaption.x, 334);
  EXPECT_EQ(d.firstArrowX, 153);
  EXPECT_EQ(d.secondArrowX, 315);
}
