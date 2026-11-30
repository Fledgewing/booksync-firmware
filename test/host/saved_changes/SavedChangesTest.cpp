#include <gtest/gtest.h>

#include "booksync/services/SavedChanges.h"
using namespace booksync;
using namespace booksync::storage;
namespace {
constexpr PublishPaths paths{"/queue", "/queue.tmp", "/queue.bak"};
struct SavedChangesTest : testing::Test {
  LifecycleJournal journal{paths, {16000, 5}};
  unsigned syncs = 0, resets = 0;
  bool resetOk = true, syncOk = true, resetPending = false;
  SavedChanges service{{this, inspect, sync, reset}};
  static bool inspect(void* raw, SavedChangesSummary& out) {
    JournalUsage usage;
    auto& self = *static_cast<SavedChangesTest*>(raw);
    if (self.journal.usage(usage) != JournalResult::Ok) return false;
    out.add(usage);
    return true;
  }
  static bool sync(void* raw) {
    auto& self = *static_cast<SavedChangesTest*>(raw);
    ++self.syncs;
    return self.syncOk;
  }
  static SettingsResetState reset(void* raw) {
    auto& self = *static_cast<SavedChangesTest*>(raw);
    ++self.resets;
    return self.resetPending ? SettingsResetState::Pending
           : self.resetOk    ? SettingsResetState::Done
                             : SettingsResetState::Failed;
  }
  void SetUp() override {
    card = {};
    ASSERT_EQ(journal.recover(), JournalResult::Ok);
  }
  uint64_t append() {
    uint64_t id = 0;
    EXPECT_EQ(journal.enqueue({0, "adapter", "account", "book", "immutable", "checkpoint"}, id), JournalResult::Ok);
    return id;
  }
  CommandStatus request(SavedChangesAction action) {
    return service.request({service.savedChanges().revision, action});
  }
};
}  // namespace
TEST_F(SavedChangesTest, CountsAreReadOnlyValidatedAndAttemptsRemainPending) {
  const auto first = append();
  append();
  ASSERT_EQ(journal.attempt(first, LifecyclePhase::Stats), JournalResult::Ok);
  card.events.clear();
  const auto saved = card.files;
  service.work();
  EXPECT_EQ(service.savedChanges().waiting, 1u);
  EXPECT_EQ(service.savedChanges().review, 1u);
  EXPECT_EQ(service.savedChanges().waiting + service.savedChanges().review, journal.pending());
  EXPECT_EQ(card.files, saved);
  EXPECT_EQ(card.handles, 0);
  card.files["/queue"][0] = '?';
  ASSERT_EQ(request(SavedChangesAction::Refresh), CommandStatus::Accepted);
  service.work();
  EXPECT_EQ(service.savedChanges().state, SavedChangesState::Unavailable);
  EXPECT_EQ(service.savedChanges().waiting, 0u);
}
TEST_F(SavedChangesTest, FullNeverEvictsAndOnlyAcknowledgedFinishFreesCapacity) {
  uint64_t first = append();
  for (unsigned i = 1; i < 4; ++i) append();
  service.work();
  EXPECT_EQ(service.savedChanges().state, SavedChangesState::Near);
  append();
  service.settled();
  service.work();
  EXPECT_EQ(service.savedChanges().state, SavedChangesState::Full);
  const auto saved = card.files;
  uint64_t rejected = 999;
  EXPECT_EQ(journal.enqueue({0, "adapter", "account", "book", "new", ""}, rejected), JournalResult::Capacity);
  EXPECT_EQ(card.files, saved);
  EXPECT_EQ(journal.finish(first), JournalResult::Incomplete);
  ASSERT_EQ(request(SavedChangesAction::Review), CommandStatus::Accepted);
  EXPECT_EQ(syncs, 0u);
  service.work();
  EXPECT_EQ(service.savedChanges().state, SavedChangesState::Checking);
  EXPECT_EQ(syncs, 1u);
  for (unsigned p = 0; p < 5; ++p) ASSERT_EQ(journal.acknowledge(first, LifecyclePhase(p), "proof"), JournalResult::Ok);
  ASSERT_EQ(journal.finish(first), JournalResult::Ok);
  // Still near: no recovered claim until actual capacity pressure clears.
  service.settled(1);
  service.work();
  EXPECT_EQ(service.savedChanges().state, SavedChangesState::Near);
  for (unsigned p = 0; p < 5; ++p) ASSERT_EQ(journal.acknowledge(2, LifecyclePhase(p), "proof"), JournalResult::Ok);
  ASSERT_EQ(journal.finish(2), JournalResult::Ok);
  service.settled(1);
  service.work();
  EXPECT_EQ(service.savedChanges().state, SavedChangesState::Recovered);
  EXPECT_EQ(service.savedChanges().waiting, 3u);
  ASSERT_EQ(request(SavedChangesAction::Refresh), CommandStatus::Accepted);
  service.work();
  EXPECT_EQ(service.savedChanges().state, SavedChangesState::Recovered);
  ASSERT_EQ(request(SavedChangesAction::DismissRecovered), CommandStatus::Accepted);
  service.work();
  EXPECT_EQ(service.savedChanges().state, SavedChangesState::Ready);
}
TEST_F(SavedChangesTest, StaleAndDuplicateCommandsCannotResetOrStartAnotherWriter) {
  service.work();
  const auto revision = service.savedChanges().revision;
  ASSERT_EQ(request(SavedChangesAction::Sync), CommandStatus::Accepted);
  EXPECT_EQ(service.request({revision, SavedChangesAction::ResetSettings}), CommandStatus::Unavailable);
  service.work();
  EXPECT_EQ(request(SavedChangesAction::Sync), CommandStatus::Unavailable);
  EXPECT_EQ(syncs, 1u);
  EXPECT_EQ(resets, 0u);
}
TEST_F(SavedChangesTest, FailedResetKeepsJournalAndRetryRequiresFreshRevision) {
  append();
  service.work();
  const auto saved = card.files;
  resetOk = false;
  ASSERT_EQ(request(SavedChangesAction::ResetSettings), CommandStatus::Accepted);
  EXPECT_EQ(resets, 0u);
  service.work();
  EXPECT_EQ(service.savedChanges().reset, SettingsResetState::Failed);
  EXPECT_EQ(card.files, saved);
  resetOk = true;
  ASSERT_EQ(request(SavedChangesAction::ResetSettings), CommandStatus::Accepted);
  service.work();
  EXPECT_EQ(service.savedChanges().reset, SettingsResetState::Done);
  EXPECT_EQ(card.files, saved);
}
TEST_F(SavedChangesTest, ByteCapacityAndNativePressureDoNotDoubleCountPromotedRecords) {
  SavedChangesSummary summary;
  summary.add({15000, 16000, 1, 0, 64});
  EXPECT_TRUE(summary.full);
  summary.add({28, 16000, 4, 0, 5}, false);
  EXPECT_TRUE(summary.near);
  EXPECT_EQ(summary.waiting, 1u);
  summary.add({28, 16000, 1, 2, 5});
  EXPECT_FALSE(summary.valid);
}
TEST_F(SavedChangesTest, RestartCountsOnlySelectedDurableGeneration) {
  append();
  const auto id = append();
  ASSERT_EQ(journal.attempt(id, LifecyclePhase::Match), JournalResult::Ok);
  card.restart();
  service.work();
  EXPECT_EQ(service.savedChanges().waiting, 1u);
  EXPECT_EQ(service.savedChanges().review, 1u);
  EXPECT_EQ(card.handles, 0);
}

#include "booksync/ui/saved_changes/Controller.h"
namespace {
class SavedLibrary final : public Library {
 public:
  SavedChanges& service;
  mutable unsigned reads = 0;
  unsigned commands = 0;
  explicit SavedLibrary(SavedChanges& service) : service(service) {}
  Capabilities capabilities() const override { return {}; }
  Snapshot snapshot() const override { return {}; }
  CommandStatus submit(Intent) override { return CommandStatus::Unavailable; }
  SavedChangesView savedChanges() const override {
    ++reads;
    return service.savedChanges();
  }
  CommandStatus savedChangesAction(SavedChangesRequest request) override {
    ++commands;
    return service.request(request);
  }
};
}  // namespace
TEST_F(SavedChangesTest, ClosedControllerCannotReadOrDispatch) {
  append();
  service.work();
  SavedLibrary library(service);
  SavedChangesController controller(library);
  controller.enterSaved(SavedChangesScene::Downgrade);
  controller.back();
  const auto reads = library.reads, commands = library.commands;
  controller.activateSaved(0);
  EXPECT_FALSE(controller.pollSaved());
  EXPECT_EQ(library.reads, reads);
  EXPECT_EQ(library.commands, commands);
}
TEST_F(SavedChangesTest, ControllerUsesLiveServiceRevisionsAndNeverTreatsAcceptanceAsDelivery) {
  for (unsigned i = 0; i < 5; ++i) append();
  service.work();
  SavedLibrary library(service);
  SavedChangesController controller(library);
  controller.enterSaved(SavedChangesScene::Status);
  service.work();
  controller.pollSaved();
  ASSERT_EQ(controller.scene(), SavedChangesScene::Full);
  controller.activateSaved(0);
  service.work();
  controller.pollSaved();
  EXPECT_EQ(controller.scene(), SavedChangesScene::Checking);
  EXPECT_EQ(journal.pending(), 5);
  controller.back();
  service.settled();
  service.work();
  EXPECT_FALSE(controller.pollSaved());
}

TEST_F(SavedChangesTest, MissingConfiguredSyncOffersExistingAccountRouteOnce) {
  append();
  service.work();
  syncOk = false;
  SavedLibrary library(service);
  SavedChangesController controller(library);
  controller.enterSaved(SavedChangesScene::Status);
  service.work();
  controller.pollSaved();
  controller.activateSaved(0);
  service.work();
  controller.pollSaved();
  EXPECT_TRUE(controller.takeSavedAccount());
  EXPECT_FALSE(controller.takeSavedAccount());
  EXPECT_EQ(journal.pending(), 1);
}

TEST_F(SavedChangesTest, SmallerQueueWithoutOwnerRetirementNeverClaimsDelivery) {
  for (unsigned i = 0; i < 5; ++i) append();
  service.work();
  ASSERT_EQ(service.savedChanges().state, SavedChangesState::Full);
  // A changed card or external removal cannot establish remote delivery.
  card.files.clear();
  service.settled();
  service.work();
  EXPECT_NE(service.savedChanges().state, SavedChangesState::Recovered);
}

TEST_F(SavedChangesTest, ResetScenesRequireExplicitConfirmationAndUseRealCommandResult) {
  append();
  service.work();
  SavedLibrary library(service);
  SavedChangesController controller(library);
  controller.enterSaved(SavedChangesScene::ResetConfirm);
  controller.activateSaved(0);
  EXPECT_FALSE(controller.live());
  EXPECT_EQ(resets, 0u);
  controller.enterSaved(SavedChangesScene::ResetConfirm);
  resetOk = false;
  controller.activateSaved(1);
  service.work();
  controller.pollSaved();
  EXPECT_EQ(controller.scene(), SavedChangesScene::ResetFailed);
  EXPECT_EQ(resets, 1u);
  EXPECT_EQ(journal.pending(), 1);
  resetOk = true;
  controller.activateSaved(0);
  service.work();
  controller.pollSaved();
  EXPECT_EQ(controller.scene(), SavedChangesScene::ResetDone);
  EXPECT_EQ(resets, 2u);
  EXPECT_EQ(journal.pending(), 1);
  controller.activateSaved(0);
  EXPECT_FALSE(controller.live());
  controller.enterSaved(SavedChangesScene::ResetConfirm);
  EXPECT_EQ(controller.scene(), SavedChangesScene::ResetConfirm);  // Prior Done is not this command.
  controller.back();
  controller.activateSaved(1);
  EXPECT_EQ(resets, 2u);
}

TEST_F(SavedChangesTest, UncertainResetRetainsOneCommandWithoutRepeatedPaintPublication) {
  service.work();
  resetPending = true;
  ASSERT_EQ(request(SavedChangesAction::ResetSettings), CommandStatus::Accepted);
  const auto revision = service.savedChanges().revision;
  service.work();
  service.work();
  EXPECT_EQ(service.savedChanges().reset, SettingsResetState::Pending);
  EXPECT_EQ(service.savedChanges().revision, revision);
  EXPECT_EQ(request(SavedChangesAction::Sync), CommandStatus::Unavailable);
  service.settled();  // An unrelated worker completion cannot replace the pending reset.
  resetPending = false;
  service.work();
  EXPECT_EQ(service.savedChanges().reset, SettingsResetState::Done);
  EXPECT_GT(service.savedChanges().revision, revision);
}
