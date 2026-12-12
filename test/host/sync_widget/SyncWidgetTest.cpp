#include <gtest/gtest.h>

#include "booksync/services/Layout.h"
#include "booksync/services/LayoutEditor.h"
#include "booksync/services/LayoutGeometry.h"
#include "booksync/services/widgets/Sync.h"
#include "booksync/ui/widgets/Sync.h"
#include "test/host/WidgetGeometryAssertions.h"
using namespace booksync;
namespace {
SyncInput connected() {
  SyncInput in;
  in.account.available = in.account.signedIn = in.account.syncSupported = in.account.syncReady = true;
  in.account.ticket = {7, 9};
  in.account.selectedService = 1;
  in.resultOwner = {7, 9};
  in.checkKnown = true;
  in.lastCheckUtc = 1795768320;
  in.clock = {ClockEvidence::Synchronized, 1795789920, 0, {2026, 11, 27, 5, 14, 32, 0}};
  return in;
}
TEST(SyncProjection, SixHourSavedResultUsesKnownClock) {
  SyncWidget out;
  projectSyncWidget(connected(), {}, out);
  EXPECT_EQ(out.status.state, TimeCardState::Ready);
  EXPECT_TRUE(out.ageKnown);
  EXPECT_EQ(out.ageSeconds, 21600u);
  EXPECT_TRUE(out.canSync);
}
TEST(SyncProjection, KnownZeroAgeIsNotEmpty) {
  auto in = connected();
  in.lastCheckUtc = in.clock.utcSeconds;
  SyncWidget out;
  projectSyncWidget(in, {}, out);
  EXPECT_EQ(out.status.state, TimeCardState::Ready);
  EXPECT_TRUE(out.ageKnown);
  EXPECT_EQ(out.ageSeconds, 0u);
}
TEST(SyncProjection, NoSavedCheckIsCompleteEmpty) {
  auto in = connected();
  in.checkKnown = false;
  SyncWidget out;
  projectSyncWidget(in, {}, out);
  EXPECT_EQ(out.status.state, TimeCardState::Empty);
  EXPECT_FALSE(out.ageKnown);
  EXPECT_TRUE(out.canSync);
  EXPECT_EQ(out.issue, SyncIssue::NoSavedResult);
}
TEST(SyncProjection, ProductionUntilLiveSyncIsNotConnectedYet) {
  SyncWidget out;
  projectSyncWidget({}, {}, out);
  EXPECT_EQ(out.status.state, TimeCardState::NotSaved);
  EXPECT_EQ(out.issue, SyncIssue::NotConnected);
  EXPECT_FALSE(out.canSync);
  EXPECT_FALSE(out.ageKnown);
}
TEST(SyncProjection, ExplicitUnsupportedSourceKeepsReason) {
  auto in = connected();
  in.account.syncSupported = false;
  SyncWidget out;
  projectSyncWidget(in, {}, out);
  EXPECT_EQ(out.status.state, TimeCardState::Unsupported);
  EXPECT_FALSE(out.canSync);
}
TEST(SyncProjection, WrongAccountOrOldEpochCannotDonateAResult) {
  for (auto ticket : {DeliveryTicket{8, 9}, DeliveryTicket{7, 8}, DeliveryTicket{7, 0}}) {
    auto in = connected();
    in.resultOwner = ticket;
    SyncWidget out;
    projectSyncWidget(in, {}, out);
    EXPECT_EQ(out.status.state, TimeCardState::Empty);
    EXPECT_FALSE(out.ageKnown);
  }
}
TEST(SyncProjection, UnknownClockKeepsSavedResultWithoutGuessedAge) {
  auto in = connected();
  in.clock = {};
  SyncWidget out;
  projectSyncWidget(in, {}, out);
  EXPECT_EQ(out.status.state, TimeCardState::Ready);
  EXPECT_FALSE(out.ageKnown);
  EXPECT_EQ(out.issue, SyncIssue::ClockUnknown);
}
TEST(SyncProjection, FutureOrInvalidResultCannotClaimSuccessAge) {
  for (auto stamp : {uint64_t(1795789921), uint64_t(1)}) {
    auto in = connected();
    in.lastCheckUtc = stamp;
    SyncWidget out;
    projectSyncWidget(in, {}, out);
    EXPECT_EQ(out.status.state, TimeCardState::Unavailable);
    EXPECT_FALSE(out.ageKnown);
    EXPECT_FALSE(out.canSync);
  }
}
TEST(SyncProjection, StaleRetainsActualSavedResultAndAgeLabel) {
  SyncWidget out;
  projectSyncWidget(connected(), {TimeCardState::Ready, 2, true, true}, out);
  EXPECT_EQ(out.status.state, TimeCardState::Ready);
  EXPECT_EQ(out.ageSeconds, 21600u);
  EXPECT_TRUE(out.status.stale);
  EXPECT_EQ(out.status.ageDays, 2u);
}
TEST(SyncDrawing, AllStatesBothProfilesAndMainSize) {
  for (bool touch : {false, true})
    for (auto state : {TimeCardState::Ready, TimeCardState::Empty, TimeCardState::NotSaved, TimeCardState::Off,
                       TimeCardState::Unsupported, TimeCardState::Unavailable, TimeCardState::Oversize}) {
      SyncWidget out;
      projectSyncWidget(connected(), {state}, out);
      widgets::SyncDrawing drawing;
      ASSERT_TRUE(widgets::Sync::layoutSync(out, {224, 108, 18, false, touch}, drawing));
      EXPECT_EQ(widgets::Sync::syncState(out), state);
      EXPECT_LE(sizeof(drawing), 256u);
      for (unsigned i = 0; i < drawing.count; ++i) {
        auto c = drawing.marks[i].cell;
        EXPECT_GE(c.x, 0);
        EXPECT_GE(c.y, 0);
        EXPECT_LE(c.x + c.width, 224);
        EXPECT_LE(c.y + c.height, 108);
      }
      if (state == TimeCardState::Ready || state == TimeCardState::Empty) {
        EXPECT_GE(drawing.action.width, 50);
        EXPECT_GE(drawing.action.height, 50);
      }
    }
}
TEST(SyncDrawing, OversizeAndMalformedDeliveryAreIsolated) {
  SyncWidget out;
  projectSyncWidget(connected(), {}, out);
  ++out.status.bytes;
  EXPECT_EQ(widgets::Sync::syncState(out), TimeCardState::Oversize);
  out.status.bytes = sizeof(out);
  out.issue = static_cast<SyncIssue>(255);
  EXPECT_EQ(widgets::Sync::syncState(out), TimeCardState::Unavailable);
}
TEST(SyncDrawing, X3AndInsufficientGeometryRefuseNewFace) {
  SyncWidget out;
  projectSyncWidget(connected(), {}, out);
  widgets::SyncDrawing drawing;
  EXPECT_FALSE(widgets::Sync::layoutSync(out, {224, 108, 18, true, false}, drawing));
  EXPECT_FALSE(widgets::Sync::layoutSync(out, {224, 90}, drawing));
}
}  // namespace
namespace {
struct FixtureLibrary final : Library {
  HomePage page{};
  LibraryWindow data{};
  SyncWidget sync{};
  AccountView account{};
  unsigned requests = 0, commands = 0;
  mutable unsigned reads = 0, syncReads = 0;
  Intent last = Intent::Refresh;
  FixtureLibrary() {
    page.revision = 1;
    page.cols = 2;
    page.rows = 6;
    page.count = 2;
    page.widgets[0] = {WidgetKind::Sync, WindowSource::Unknown, 0, 0, 1, 1};
    page.widgets[1] = {WidgetKind::Browse, WindowSource::OnDevice, 0, 1, 2, 1};
    account = connected().account;
    projectSyncWidget(connected(), {}, sync);
  }
  Capabilities capabilities() const override { return {}; }
  Snapshot snapshot() const override { return {}; }
  HomePage homePage() const override { return page; }
  bool requestHomePage(uint8_t) override { return true; }
  Subscription subscribe() const override { return {data.publication, 1, true}; }
  void readWindow(LibraryWindow& out) const override {
    ++reads;
    out = data;
  }
  SyncWidget syncWidget() const override {
    ++syncReads;
    return sync;
  }
  AccountView accountView() const override { return account; }
  CommandStatus submit(Intent i) override {
    ++commands;
    last = i;
    return CommandStatus::Accepted;
  }
  bool requestBatch(WindowBatchRequest r) override {
    ++requests;
    EXPECT_TRUE(r.syncWidget);
    ++data.publication;
    data.count = 0;
    data.windowCount = r.count;
    for (unsigned i = 0; i < r.count; ++i) {
      auto& span = data.windows[i];
      span = {};
      span.request = r.windows[i];
      span.availability = Availability::Ready;
      span.bytes = sizeof(WindowSpan);
      span.first = data.count;
      if (r.windows[i].source == WindowSource::OnDevice) {
        span.count = 1;
        span.total = 8;
        span.bytes += sizeof(BookRow);
        data.rows[data.count++] = {};
      }
    }
    return true;
  }
};
TEST(SyncHost, OneBatchCopiesOnceAndPaintReadsNothing) {
  FixtureLibrary lib;
  WidgetHost host(lib);
  host.enter();
  ASSERT_TRUE(host.pollWidgets());
  EXPECT_EQ(lib.requests, 1u);
  EXPECT_EQ(lib.syncReads, 1u);
  for (unsigned i = 0; i < 20; ++i) {
    EXPECT_EQ(host.view(0).viewState, WidgetState::Known);
    EXPECT_EQ(host.view(1).total, 8u);
    widgets::SyncDrawing d;
    ASSERT_NE(host.syncCard(0), nullptr);
    EXPECT_TRUE(widgets::Sync::layoutSync(*host.syncCard(0), {224, 108}, d));
  }
  EXPECT_EQ(lib.syncReads, 1u);
  EXPECT_EQ(lib.reads, 1u);
  EXPECT_EQ(lib.commands, 0u);
}
TEST(SyncHost, DispatchSeparatesQuickAndFullIntentAndRejectsOldAccountView) {
  FixtureLibrary lib;
  WidgetHost host(lib);
  host.enter();
  host.pollWidgets();
  EXPECT_EQ(host.dispatchWidget(0), CommandStatus::Accepted);
  EXPECT_EQ(lib.last, Intent::QuickSync);
  EXPECT_EQ(host.dispatchWidget(0, 0, true), CommandStatus::Accepted);
  EXPECT_EQ(lib.last, Intent::Sync);
  ++lib.account.ticket.epoch;
  EXPECT_EQ(host.dispatchWidget(0), CommandStatus::Unavailable);
  lib.account.ticket.owner = 8;
  EXPECT_EQ(host.dispatchWidget(0), CommandStatus::Unavailable);
  lib.account.ticket.owner = 7;
  EXPECT_EQ(host.dispatchWidget(0), CommandStatus::Unavailable);
  EXPECT_EQ(lib.commands, 2u);
}
TEST(SyncHost, ExplicitActionTargetAndOversizeRetryLeaveSiblingUsable) {
  FixtureLibrary lib;
  WidgetHost host(lib);
  host.enter();
  host.pollWidgets();
  EXPECT_EQ(host.hitWidgetRow(0, {224, 108}, 20, 80), 0);
  EXPECT_EQ(host.hitWidgetRow(0, {224, 108}, 20, 10), 255);
  ++lib.sync.status.bytes;
  ++lib.data.publication;
  host.pollWidgets();
  EXPECT_EQ(host.view(0).viewState, WidgetState::Oversize);
  EXPECT_EQ(host.view(1).viewState, WidgetState::Known);
  EXPECT_EQ(host.dispatchWidget(0), CommandStatus::Unavailable);
  EXPECT_EQ(host.hitWidgetRow(0, {224, 108}, 20, 80), 255);
  EXPECT_EQ(host.hitWidgetRow(0, {224, 108}, 190, 80), 0);
  EXPECT_TRUE(host.retryWidget(0));
  EXPECT_EQ(lib.commands, 0u);
}
TEST(SyncHost, EmptyResultStillAllowsManualSyncAndDisconnectedNeverDoes) {
  FixtureLibrary lib;
  auto in = connected();
  in.checkKnown = false;
  projectSyncWidget(in, {}, lib.sync);
  WidgetHost host(lib);
  host.enter();
  host.pollWidgets();
  EXPECT_EQ(host.view(0).viewState, WidgetState::Empty);
  EXPECT_EQ(host.widgetRows(0, {224, 108}), 1);
  EXPECT_EQ(host.dispatchWidget(0), CommandStatus::Accepted);
  projectSyncWidget({}, {}, lib.sync);
  ++lib.data.publication;
  host.pollWidgets();
  EXPECT_EQ(host.view(0).viewState, WidgetState::NotSaved);
  EXPECT_EQ(host.dispatchWidget(0), CommandStatus::Unavailable);
  EXPECT_EQ(lib.commands, 1u);
}
}  // namespace

TEST(SyncLayout, MainSizeOnlyAndExplicitlyHiddenOnX3) {
  const auto input = Layout::defaults();
  std::string raw(input.bytes, '\0');
  ASSERT_TRUE(input.read(input.context, 0, raw.data(), raw.size()));
  LayoutEditor editor;
  LayoutEdit edit;
  edit.kind = LayoutEditKind::Add;
  edit.widget = WidgetKind::Sync;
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
  EXPECT_EQ(x4.widgets[3].kind, WidgetKind::Sync);
  EXPECT_EQ(x4.widgets[3].w, 1);
  EXPECT_EQ(x4.widgets[3].h, 1);
  EXPECT_EQ(x3.count, 3);
  EXPECT_TRUE(supportedGeometry(WidgetKind::Sync, 1, 1));
  EXPECT_FALSE(supportedGeometry(WidgetKind::Sync, 2, 2));
  EXPECT_EQ(editor.prepare(LayoutInput::memory(raw.data(), raw.size()), "x3", edit), LayoutEditStatus::Invalid);
}

TEST(SyncHost, TooSmallCustomGeometryCannotExposeAnInvisibleAction) {
  FixtureLibrary lib;
  WidgetHost host(lib);
  host.enter();
  host.pollWidgets();
  EXPECT_EQ(host.widgetRows(0, {224, 90}), 0);
  EXPECT_EQ(host.hitWidgetRow(0, {224, 90}, 20, 80), 255);
  EXPECT_EQ(host.widgetRows(0, {160, 108}), 0);
  EXPECT_EQ(lib.commands, 0u);
}

TEST(SyncLayout, CompactErrorsKeepExplanationOutsideRetryAndHideOnShortTiles) {
  SyncWidget value;
  value.status.bytes = sizeof(value);
  value.status.state = TimeCardState::Oversize;
  widgets::SyncDrawing drawing;
  ASSERT_TRUE(widgets::Sync::layoutSync(value, {220, 104}, drawing));
  test::expectRetryBelowMessage({220, 104}, drawing.marks[1].cell, drawing.action);
  EXPECT_FALSE(widgets::Sync::layoutSync(value, {220, 103}, drawing));
}
TEST(SyncProjection, SelectedRetainedConnectorWorksWithoutWebSignIn) {
  auto in = connected();
  in.account.signedIn = false;
  in.account.selectedService = 1;
  SyncWidget out;
  projectSyncWidget(in, {}, out);
  EXPECT_TRUE(out.canSync);
  EXPECT_EQ(out.status.state, TimeCardState::Ready);
}
TEST(SyncProjection, LocalSelectionDoesNotOfferAnUnavailableSyncIntent) {
  auto in = connected();
  in.account.selectedService = 0;
  in.checkKnown = false;
  SyncWidget out;
  projectSyncWidget(in, {}, out);
  EXPECT_FALSE(out.canSync);
  EXPECT_EQ(out.issue, SyncIssue::NotConnected);
}

TEST(SyncProjection, AuthenticationRejectionSurfacesSignInWithoutRetryOrSavedSuccessAge) {
  auto in = connected();
  in.signInRequired = true;
  SyncWidget out;
  projectSyncWidget(in, {}, out);
  EXPECT_EQ(out.status.state, TimeCardState::NotSaved);
  EXPECT_EQ(out.issue, SyncIssue::SignInRequired);
  EXPECT_FALSE(out.canSync);
  EXPECT_FALSE(out.ageKnown);
  EXPECT_EQ(widgets::Sync::syncState(out), TimeCardState::NotSaved);
  widgets::SyncDrawing drawing;
  ASSERT_TRUE(widgets::Sync::layoutSync(out, {224, 108, 18, false, true}, drawing));
  for (unsigned i = 0; i < drawing.count; ++i) {
    EXPECT_NE(drawing.marks[i].line, widgets::SyncLine::Retry);
    EXPECT_NE(drawing.marks[i].line, widgets::SyncLine::Action);
  }
}

TEST(SyncProjection, FirstFailureReplacesSavedSuccessWithDistinctRetryableIssue) {
  for (auto issue : {SyncIssue::Unreachable, SyncIssue::ServerBusy, SyncIssue::Memory, SyncIssue::Quarantined,
                     SyncIssue::WifiFailed, SyncIssue::TunnelUnreachable, SyncIssue::Interrupted}) {
    auto in = connected();
    in.account.signedIn = false;
    in.issue = issue;
    SyncWidget out;
    projectSyncWidget(in, {}, out);
    EXPECT_EQ(out.issue, issue);
    EXPECT_FALSE(out.ageKnown);
    EXPECT_TRUE(out.canSync);
    EXPECT_EQ(widgets::Sync::syncState(out), TimeCardState::Empty);
    widgets::SyncDrawing drawing;
    ASSERT_TRUE(widgets::Sync::layoutSync(out, {224, 108, 18, false, true}, drawing));
    EXPECT_GT(drawing.action.width, 0);
  }
}

TEST(SyncProjection, ConnectingTunnelIsVisibleAndDoesNotOfferAnotherSync) {
  auto in = connected();
  in.issue = SyncIssue::ConnectingTunnel;
  SyncWidget out;
  projectSyncWidget(in, {}, out);
  EXPECT_EQ(out.issue, SyncIssue::ConnectingTunnel);
  EXPECT_EQ(out.status.state, TimeCardState::Empty);
  EXPECT_FALSE(out.canSync);
  EXPECT_EQ(widgets::Sync::syncState(out), TimeCardState::Empty);
  widgets::SyncDrawing drawing;
  ASSERT_TRUE(widgets::Sync::layoutSync(out, {224, 108, 18, false, true}, drawing));
  EXPECT_EQ(drawing.action.width, 0);
  for (unsigned i = 0; i < drawing.count; ++i) {
    EXPECT_NE(drawing.marks[i].line, widgets::SyncLine::Retry);
    EXPECT_NE(drawing.marks[i].line, widgets::SyncLine::Action);
  }
}
