#include <gtest/gtest.h>

#include "../../fixtures/update_install/FakeUpdate.h"
#include "booksync/system/UpdateFlow.h"

namespace {
using namespace booksync;
using namespace booksync::update;
struct FlowFixture {
  update_fixture::FakeUpdate fake;
  Transfer status = Transfer::Pending;
  size_t done = 0, total = 0;
  unsigned checks = 0, downloads = 0, cancels = 0;
  bool begin = true;
  FlowPorts ports{this,
                  [](void* p) {
                    auto& f = *static_cast<FlowFixture*>(p);
                    ++f.checks;
                    return f.begin;
                  },
                  [](void* p, const Feed::Release&) {
                    auto& f = *static_cast<FlowFixture*>(p);
                    ++f.downloads;
                    return f.begin;
                  },
                  [](void* p, Feed::Release* candidate, size_t& done, size_t& total) {
                    auto& f = *static_cast<FlowFixture*>(p);
                    if (candidate) *candidate = f.fake.release;
                    done = f.done;
                    total = f.total;
                    return f.status;
                  },
                  [](void* p) { ++static_cast<FlowFixture*>(p)->cancels; }};
  UpdateFlow flow{fake.service, ports, {"0.11.4", "2.0.0.149"}, update_pick::Channel::Stable};
  bool command(UpdateAction a) { return flow.submit({a, flow.updateValue().revision}); }
  void offer() {
    ASSERT_TRUE(command(UpdateAction::Check));
    EXPECT_EQ(checks, 0u);  // submit is side-effect free
    flow.tick(flow.updateValue().revision);
    status = Transfer::VerifiedFeed;
    flow.tick(flow.updateValue().revision);
    ASSERT_EQ(flow.updateValue().screen, UpdateScreen::Ready);
  }
  void stage() {
    offer();
    ASSERT_TRUE(command(UpdateAction::Download));
    flow.tick(flow.updateValue().revision);
    status = Transfer::Downloaded;
    done = total = fake.release.firmwareSize;
    flow.tick(flow.updateValue().revision);
    ASSERT_EQ(flow.updateValue().screen, UpdateScreen::Check);
    flow.tick(flow.updateValue().revision);
  }
};
}  // namespace
TEST(UpdateFlow, CompleteFlowRequiresConfirmedFreshLockedBytes) {
  FlowFixture f;
  f.stage();
  ASSERT_EQ(f.flow.updateValue().screen, UpdateScreen::Confirm);
  EXPECT_EQ(f.fake.writes, 0u);
  ASSERT_TRUE(f.command(UpdateAction::Confirm));
  f.flow.tick(f.flow.updateValue().revision);
  EXPECT_EQ(f.flow.updateValue().screen, UpdateScreen::Install);
  EXPECT_EQ(f.flow.updateValue().percent, 0);
  EXPECT_FALSE(f.flow.updateValue().canLeave);
  EXPECT_EQ(f.fake.writes, 0u);
  EXPECT_FALSE(f.command(UpdateAction::Back));
  f.fake.image.digest[0] ^= 1;  // invalidate after the offer
  f.flow.tick(f.flow.updateValue().revision);
  EXPECT_EQ(f.flow.updateValue().screen, UpdateScreen::Signature);
  EXPECT_EQ(f.fake.writes, 0u);
}
TEST(UpdateFlow, SuccessfulWriteDoesNotPretendNextBootOrRestartDuringPaint) {
  FlowFixture f;
  f.stage();
  ASSERT_TRUE(f.command(UpdateAction::Confirm));
  f.flow.tick(f.flow.updateValue().revision);
  f.flow.tick(f.flow.updateValue().revision);
  EXPECT_EQ(f.flow.updateValue().screen, UpdateScreen::Restart);
  EXPECT_EQ(f.flow.updateValue().percent, 100);
  EXPECT_EQ(f.fake.writes, 1u);
  EXPECT_EQ(f.fake.restarts, 0u);
  EXPECT_FALSE(f.flow.recover());
  ASSERT_TRUE(f.command(UpdateAction::Restart));
  EXPECT_EQ(f.fake.restarts, 0u);
  f.flow.tick(f.flow.updateValue().revision);
  EXPECT_EQ(f.fake.restarts, 1u);
  f.fake.boot = f.fake.image;
  Update next(f.fake.ports, f.fake.device, f.fake.diagnostics);
  UpdateFlow reboot(next, f.ports, {"0.12.0", ""}, update_pick::Channel::Stable);
  ASSERT_TRUE(reboot.recover());
  EXPECT_EQ(reboot.updateValue().screen, UpdateScreen::Success);
}
TEST(UpdateFlow, RejectsStaleOrRepeatedCommandsAndDrainsCancellation) {
  FlowFixture f;
  f.offer();
  const auto old = f.flow.updateValue().revision;
  ASSERT_TRUE(f.command(UpdateAction::Download));
  EXPECT_FALSE(f.command(UpdateAction::Download));
  f.flow.tick(f.flow.updateValue().revision);
  EXPECT_FALSE(f.flow.submit({UpdateAction::Later, old}));
  ASSERT_TRUE(f.command(UpdateAction::Back));
  f.flow.tick(f.flow.updateValue().revision);
  EXPECT_EQ(f.cancels, 2u);
  EXPECT_EQ(f.flow.updateValue().screen, UpdateScreen::Ready);
  f.status = Transfer::Downloaded;
  f.done = f.total = f.fake.release.firmwareSize;
  f.flow.tick(f.flow.updateValue().revision);
  EXPECT_EQ(f.flow.updateValue().screen, UpdateScreen::Ready);
  EXPECT_EQ(f.fake.writes, 0u);
}
TEST(UpdateFlow, NoFailedFeedCanBecomeAnOfferThroughBack) {
  for (auto status : {Transfer::Network, Transfer::Signature, Transfer::Root, Transfer::Cancelled}) {
    FlowFixture f;
    ASSERT_TRUE(f.command(UpdateAction::Check));
    f.flow.tick(f.flow.updateValue().revision);
    f.status = status;
    f.flow.tick(f.flow.updateValue().revision);
    ASSERT_TRUE(f.command(UpdateAction::Back));
    f.flow.tick(f.flow.updateValue().revision);
    EXPECT_EQ(f.flow.updateValue().screen, UpdateScreen::Unavailable);
    EXPECT_FALSE(f.command(UpdateAction::Download));
  }
}
TEST(UpdateFlow, ProgressIsMonotonicAndNeverAuthorizesInstall) {
  FlowFixture f;
  f.offer();
  ASSERT_TRUE(f.command(UpdateAction::Download));
  f.flow.tick(f.flow.updateValue().revision);
  f.status = Transfer::Pending;
  f.total = 100;
  f.done = 42;
  f.flow.tick(f.flow.updateValue().revision);
  EXPECT_EQ(f.flow.updateValue().percent, 42);
  f.done = 20;
  f.flow.tick(f.flow.updateValue().revision);
  EXPECT_EQ(f.flow.updateValue().percent, 42);
  f.done = 101;
  f.flow.tick(f.flow.updateValue().revision);
  EXPECT_EQ(f.flow.updateValue().percent, 42);
  f.done = 100;
  f.flow.tick(f.flow.updateValue().revision);
  EXPECT_EQ(f.flow.updateValue().percent, 100);
  EXPECT_FALSE(f.command(UpdateAction::Confirm));
  EXPECT_EQ(f.fake.writes, 0u);
}
TEST(UpdateFlow, TransferFailuresAndIncompleteDownloadsAreDistinct) {
  for (auto status : {Transfer::Network, Transfer::Space, Transfer::Layout, Transfer::Root, Transfer::Signature,
                      Transfer::Downloaded}) {
    FlowFixture f;
    f.offer();
    ASSERT_TRUE(f.command(UpdateAction::Download));
    f.flow.tick(f.flow.updateValue().revision);
    f.status = status;
    f.done = 10;
    f.total = 20;
    f.flow.tick(f.flow.updateValue().revision);
    const auto expected = status == Transfer::Network     ? UpdateScreen::Network
                          : status == Transfer::Space     ? UpdateScreen::Space
                          : status == Transfer::Layout    ? UpdateScreen::Layout
                          : status == Transfer::Root      ? UpdateScreen::Root
                          : status == Transfer::Signature ? UpdateScreen::Signature
                                                          : UpdateScreen::Network;
    EXPECT_EQ(f.flow.updateValue().screen, expected);
    EXPECT_EQ(f.fake.writes, 0u);
  }
}
TEST(UpdateFlow, ReadingAdmissionIsRepeatedAfterConfirmation) {
  FlowFixture f;
  f.stage();
  ASSERT_TRUE(f.command(UpdateAction::Confirm));
  f.flow.tick(f.flow.updateValue().revision);
  f.fake.state.presentation.reading = true;
  f.flow.tick(f.flow.updateValue().revision);
  EXPECT_EQ(f.flow.updateValue().screen, UpdateScreen::Deferred);
  EXPECT_EQ(f.fake.writes, 0u);
  f.fake.state.presentation.reading = false;
  ASSERT_TRUE(f.command(UpdateAction::Install));
  f.flow.tick(f.flow.updateValue().revision);
  EXPECT_EQ(f.flow.updateValue().screen, UpdateScreen::Confirm);
  EXPECT_EQ(f.fake.writes, 0u);
}
TEST(UpdateFlow, ReturnOfferDoesNotCacheCompatibility) {
  FlowFixture f;
  ASSERT_EQ(f.fake.install(), Result::Started);
  Update next(f.fake.ports, f.fake.device, f.fake.diagnostics);
  UpdateFlow recovery(next, f.ports, {"0.11.4", ""}, update_pick::Channel::Stable);
  ASSERT_TRUE(recovery.recover());
  EXPECT_EQ(recovery.updateValue().screen, UpdateScreen::Interrupted);
  ASSERT_TRUE(recovery.submit({UpdateAction::Return, recovery.updateValue().revision}));
  recovery.tick(recovery.updateValue().revision);
  EXPECT_EQ(recovery.updateValue().screen, UpdateScreen::NoRollback);
  ASSERT_TRUE(recovery.recover());
  f.fake.compatible = true;
  ASSERT_TRUE(recovery.submit({UpdateAction::Return, recovery.updateValue().revision}));
  recovery.tick(recovery.updateValue().revision);
  EXPECT_EQ(recovery.updateValue().screen, UpdateScreen::Rollback);
  ASSERT_TRUE(recovery.submit({UpdateAction::ConfirmReturn, recovery.updateValue().revision}));
  recovery.tick(recovery.updateValue().revision);
  EXPECT_EQ(recovery.updateValue().percent, 0);
  f.fake.compatible = false;
  recovery.tick(recovery.updateValue().revision);
  EXPECT_EQ(recovery.updateValue().screen, UpdateScreen::NoRollback);
  EXPECT_EQ(f.fake.writes, 1u);
}
TEST(UpdateFlow, BoardLayoutAndRootPreflightDoNotWriteReceipts) {
  for (unsigned which = 0; which < 3; ++which) {
    FlowFixture f;
    if (which == 0) f.fake.image.board = Board::Classic;
    if (which == 1) f.fake.image.layout[0] ^= 1;
    if (which == 2) f.fake.release.firmwareSigned = false;
    f.stage();
    EXPECT_EQ(f.flow.updateValue().screen, which == 0   ? UpdateScreen::Board
                                           : which == 1 ? UpdateScreen::Layout
                                                        : UpdateScreen::Signature);
    EXPECT_EQ(f.fake.writes, 0u);
    EXPECT_TRUE(card.files.empty());
  }
}
TEST(UpdateFlow, UncertainWriterNeverClaimsPreviousImageBooted) {
  FlowFixture f;
  f.stage();
  f.fake.writeOk = false;
  ASSERT_TRUE(f.command(UpdateAction::Confirm));
  f.flow.tick(f.flow.updateValue().revision);
  f.flow.tick(f.flow.updateValue().revision);
  EXPECT_EQ(f.flow.updateValue().screen, UpdateScreen::Unavailable);
  EXPECT_EQ(f.fake.writes, 1u);
  EXPECT_FALSE(f.flow.recover());
}
TEST(UpdateFlow, WholeSizeRangeProgressCannotOverflow) {
  FlowFixture f;
  f.offer();
  ASSERT_TRUE(f.command(UpdateAction::Download));
  f.flow.tick(f.flow.updateValue().revision);
  f.status = Transfer::Pending;
  f.total = SIZE_MAX;
  f.done = SIZE_MAX - 1;
  f.flow.tick(f.flow.updateValue().revision);
  EXPECT_EQ(f.flow.updateValue().percent, 99);
  f.done = SIZE_MAX;
  f.flow.tick(f.flow.updateValue().revision);
  EXPECT_EQ(f.flow.updateValue().percent, 100);
}
TEST(UpdateFlow, UncertainWriteCannotStartAnotherTransfer) {
  FlowFixture f;
  f.stage();
  f.fake.writeOk = false;
  ASSERT_TRUE(f.command(UpdateAction::Confirm));
  f.flow.tick(f.flow.updateValue().revision);
  f.flow.tick(f.flow.updateValue().revision);
  EXPECT_FALSE(f.command(UpdateAction::Check));
  ASSERT_TRUE(f.command(UpdateAction::Back));
  f.flow.tick(f.flow.updateValue().revision);
  EXPECT_EQ(f.flow.updateValue().screen, UpdateScreen::Unavailable);
  EXPECT_FALSE(f.command(UpdateAction::Download));
}
TEST(UpdateInstall, ReadOnlyPreflightPreservesReceiptAndDifferentiatesMissingRoot) {
  update_fixture::FakeUpdate f;
  auto device = f.device;
  device.root = "";
  Update noRoot(f.ports, device, f.diagnostics);
  EXPECT_EQ(noRoot.inspect(f.release, {"0.11.4", ""}, update_pick::Channel::Stable), Result::Root);
  EXPECT_EQ(f.service.inspect(f.release, {"0.11.4", ""}, update_pick::Channel::Stable), Result::Started);
  EXPECT_TRUE(card.files.empty());
  EXPECT_EQ(f.writes, 0u);
  EXPECT_FALSE(f.locked);
  f.readingOnLock = true;
  EXPECT_EQ(f.service.inspect(f.release, {"0.11.4", ""}, update_pick::Channel::Stable), Result::Deferred);
  EXPECT_TRUE(card.files.empty());
  EXPECT_EQ(f.writes, 0u);
  EXPECT_FALSE(f.locked);
}
TEST(UpdateFlow, FlashAndRestartRequireExactPresentedRevision) {
  FlowFixture f;
  f.stage();
  ASSERT_TRUE(f.command(UpdateAction::Confirm));
  f.flow.tick();
  const auto progress = f.flow.updateValue().revision;
  f.flow.tick();
  f.flow.tick(progress - 1);
  EXPECT_EQ(f.fake.writes, 0u);
  EXPECT_EQ(f.flow.updateValue().screen, UpdateScreen::Install);
  f.flow.tick(progress);
  EXPECT_EQ(f.fake.writes, 1u);
  ASSERT_TRUE(f.command(UpdateAction::Restart));
  f.flow.tick(progress);
  EXPECT_EQ(f.fake.restarts, 0u);
  f.flow.tick(f.flow.updateValue().revision);
  EXPECT_EQ(f.fake.restarts, 1u);
}
TEST(UpdateFlow, EmptyVerifiedFeedDoesNotInventAnUpdateOrTrustError) {
  FlowFixture f;
  f.fake.release = {};
  ASSERT_TRUE(f.command(UpdateAction::Check));
  f.flow.tick();
  f.status = Transfer::VerifiedFeed;
  f.flow.tick();
  EXPECT_EQ(f.flow.updateValue().screen, UpdateScreen::Check);
  f.flow.tick(f.flow.updateValue().revision);
  EXPECT_EQ(f.flow.updateValue().screen, UpdateScreen::Unavailable);
  EXPECT_FALSE(f.command(UpdateAction::Download));
  EXPECT_EQ(f.fake.writes, 0u);
}
TEST(UpdateFlow, DeferredRestartKeepsSelectedTargetPending) {
  FlowFixture f;
  f.stage();
  ASSERT_TRUE(f.command(UpdateAction::Confirm));
  f.flow.tick();
  f.flow.tick(f.flow.updateValue().revision);
  ASSERT_EQ(f.flow.updateValue().screen, UpdateScreen::Restart);
  f.fake.state.presentation.reading = true;
  ASSERT_TRUE(f.command(UpdateAction::Restart));
  f.flow.tick(f.flow.updateValue().revision);
  EXPECT_EQ(f.fake.restarts, 0u);
  EXPECT_EQ(f.flow.updateValue().screen, UpdateScreen::Restart);
  f.fake.state.presentation.reading = false;
  ASSERT_TRUE(f.command(UpdateAction::Restart));
  f.flow.tick(f.flow.updateValue().revision);
  EXPECT_EQ(f.fake.restarts, 1u);
}
TEST(UpdateFlow, DeferredReturnNeverBecomesAnInstallOffer) {
  FlowFixture f;
  ASSERT_EQ(f.fake.install(), Result::Started);
  Update next(f.fake.ports, f.fake.device, f.fake.diagnostics);
  UpdateFlow recovery(next, f.ports, {"0.11.4", ""}, update_pick::Channel::Stable);
  ASSERT_TRUE(recovery.recover());
  f.fake.compatible = true;
  ASSERT_TRUE(recovery.submit({UpdateAction::Return, recovery.updateValue().revision}));
  recovery.tick();
  ASSERT_TRUE(recovery.submit({UpdateAction::ConfirmReturn, recovery.updateValue().revision}));
  recovery.tick();
  f.fake.state.presentation.reading = true;
  recovery.tick(recovery.updateValue().revision);
  EXPECT_EQ(f.fake.writes, 1u);
  EXPECT_EQ(recovery.updateValue().screen, UpdateScreen::Rollback);
  EXPECT_FALSE(recovery.submit({UpdateAction::Install, recovery.updateValue().revision}));
}

TEST(UpdateFlow, RestoredSelectionsMustPassFreshPreflightBeforeConfirmation) {
  FlowFixture valid;
  ASSERT_TRUE(valid.flow.restore(valid.fake.release));
  EXPECT_EQ(valid.flow.updateValue().screen, UpdateScreen::Confirm);
  EXPECT_EQ(valid.fake.writes, 0u);
  EXPECT_FALSE(valid.flow.restore(valid.fake.release));
  FlowFixture changed;
  changed.fake.image.digest[0] ^= 1;
  EXPECT_TRUE(changed.flow.restore(changed.fake.release));
  EXPECT_EQ(changed.flow.updateValue().screen, UpdateScreen::Signature);
  FlowFixture reading;
  reading.fake.state.presentation.reading = true;
  EXPECT_FALSE(reading.flow.restore(reading.fake.release));
  EXPECT_EQ(reading.fake.writes, 0u);
}
