#include <gtest/gtest.h>

#include <chrono>
#include <cstring>
#include <thread>

#include "booksync/services/Account.h"
#include "booksync/services/AccountSignIn.h"
using namespace booksync;
namespace {
struct Plugin : AccountSignInAdapter {
  SignInCapabilities caps{true, true};
  SignInOutcome result = SignInOutcome::Pending;
  const char* link = "https://approval.example/approve/public-code";
  unsigned calls = 0, adoptions = 0, discards = 0;
  bool allowAdopt = true, malformed = false;
  std::atomic<bool>* entered = nullptr;
  std::atomic<bool>* release = nullptr;
  bool sawRevocation = false;
  SignInCapabilities signInCapabilities() const override { return caps; }
  void reply(SignInReply& out) {
    ++calls;
    out.outcome = result;
    std::snprintf(out.publicLink.data(), out.publicLink.size(), "%s", link);
    out.lifetimeMs = 1000;
  }
  void beginApproval(SignInReply& out, SignInPermit) override { reply(out); }
  void checkApproval(SignInReply& out, SignInPermit permit) override {
    if (entered) {
      entered->store(true);
      const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
      while (!release->load() && std::chrono::steady_clock::now() < deadline)
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
      sawRevocation = !permit.permitted();
    }
    reply(out);
  }
  void manualSignIn(const CredentialCapture& input, SignInReply& out, SignInPermit) override {
    EXPECT_EQ(input.kind(), LoginKind::Account);
    EXPECT_EQ(input.origin(), "https://library.example");
    EXPECT_EQ(input.user(), "reader");
    EXPECT_EQ(input.secret(), "private-password");
    reply(out);
  }
  bool adopt(DeliveryTicket expected, AccountView& out) override {
    ++adoptions;
    if (!allowAdopt) return false;
    EXPECT_EQ(expected.owner, 7);
    out.ticket = {8, expected.epoch + 1};
    out.signedIn = !malformed;
    return true;
  }
  void discard() override { ++discards; }
};
struct SignInTest : testing::Test {
  Plugin plugin;
  AccountSignIn flow{plugin};
  AccountView account{};
  void SetUp() override {
    account.ticket = {7, 2};
    account.available = account.accountSupported = true;
    account.service = account.selectedService = 1;
    ASSERT_EQ(flow.action({account.ticket, 0, AccountAction::Begin}, account, 100), CommandStatus::Accepted);
  }
  CommandStatus action(AccountAction value, uint32_t now = 100) {
    return flow.action({flow.signInView().account.ticket, flow.signInView().form, value}, account, now);
  }
  bool finish(uint32_t now = 100) {
    EXPECT_TRUE(flow.takeWork());
    flow.run();
    return flow.settle(account, now);
  }
  void phone(uint32_t now = 100) {
    ASSERT_EQ(action(AccountAction::Phone, now), CommandStatus::Accepted);
    EXPECT_EQ(plugin.calls, 0u);  // UI command never performs network I/O.
    EXPECT_EQ(flow.signInView().scene, AccountScene::Busy);
    EXPECT_FALSE(finish(now));
    EXPECT_EQ(flow.signInView().scene, AccountScene::Phone);
  }
};
TEST_F(SignInTest, PhoneCheckWaitSuccessAndEpoch) {
  EXPECT_EQ(flow.signInView().scene, AccountScene::Out);
  phone();
  EXPECT_STREQ(flow.signInView().link.data(), plugin.link);
  EXPECT_EQ(action(AccountAction::Check), CommandStatus::Accepted);
  EXPECT_FALSE(finish());
  EXPECT_EQ(flow.signInView().scene, AccountScene::Wait);
  EXPECT_EQ(flow.signInView().link[0], 0);
  plugin.result = SignInOutcome::Ready;
  EXPECT_EQ(action(AccountAction::Check), CommandStatus::Accepted);
  EXPECT_TRUE(finish());
  EXPECT_EQ(flow.signInView().scene, AccountScene::In);
  EXPECT_EQ(flow.signInView().origin.epoch, 2u);
  EXPECT_EQ(flow.signInView().account.ticket.epoch, 3u);
}
TEST_F(SignInTest, ManualEntryErasedAndMaskedFromSnapshot) {
  phone();
  ASSERT_EQ(action(AccountAction::Manual), CommandStatus::Accepted);
  AccountEntry entry;
  std::strcpy(entry.server.data(), "https://library.example");
  std::strcpy(entry.user.data(), "reader");
  std::strcpy(entry.password.data(), "private-password");
  plugin.result = SignInOutcome::Ready;
  EXPECT_EQ(flow.submit({account.ticket, flow.signInView().form, AccountAction::Manual}, entry, account, 100),
            CommandStatus::Accepted);
  for (const auto byte : entry.password) EXPECT_EQ(byte, 0);
  EXPECT_EQ(flow.signInView().scene, AccountScene::Busy);
  EXPECT_TRUE(finish());
  EXPECT_EQ(plugin.adoptions, 1u);
}
TEST_F(SignInTest, CancelRunningNeverAdoptsOrRepaintsAndCannotReuseMailbox) {
  phone();
  plugin.result = SignInOutcome::Ready;
  ASSERT_EQ(action(AccountAction::Check), CommandStatus::Accepted);
  ASSERT_TRUE(flow.takeWork());
  ASSERT_EQ(action(AccountAction::Cancel), CommandStatus::Accepted);
  EXPECT_EQ(flow.signInView().form, 0u);
  EXPECT_EQ(flow.action({account.ticket, 0, AccountAction::Begin}, account, 100), CommandStatus::Unavailable);
  flow.run();
  EXPECT_FALSE(flow.settle(account, 100));
  EXPECT_EQ(plugin.adoptions, 0u);
  EXPECT_EQ(flow.signInView().form, 0u);
  EXPECT_FALSE(flow.busy());
}
TEST_F(SignInTest, BackRevokesAnAlreadyExecutingAdapterAndRejectsItsLateReadyReply) {
  phone();
  plugin.result = SignInOutcome::Ready;
  std::atomic<bool> entered{false}, release{false};
  plugin.entered = &entered;
  plugin.release = &release;
  ASSERT_EQ(action(AccountAction::Check), CommandStatus::Accepted);
  ASSERT_TRUE(flow.takeWork());
  std::thread worker([&] { flow.run(); });
  const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
  while (!entered.load() && std::chrono::steady_clock::now() < deadline)
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
  EXPECT_TRUE(entered.load());
  EXPECT_EQ(action(AccountAction::Cancel), CommandStatus::Accepted);
  release.store(true);
  worker.join();
  EXPECT_TRUE(plugin.sawRevocation);
  EXPECT_FALSE(flow.settle(account, 100));
  EXPECT_EQ(plugin.adoptions, 0u);
  EXPECT_EQ(flow.signInView().form, 0u);
}
TEST_F(SignInTest, OwnerAndServiceChangesRetireEvenAfterReady) {
  phone();
  action(AccountAction::Check);
  ASSERT_TRUE(flow.takeWork());
  plugin.result = SignInOutcome::Ready;
  flow.run();
  ++account.ticket.epoch;
  EXPECT_FALSE(flow.settle(account, 100));
  EXPECT_EQ(plugin.adoptions, 0u);
  EXPECT_EQ(flow.signInView().form, 0u);
}
TEST_F(SignInTest, SelectionChangeRetiresQueuedWork) {
  action(AccountAction::Phone);
  account.selectedService = 0;
  flow.observe(account, 100);
  EXPECT_FALSE(flow.takeWork());
  EXPECT_EQ(plugin.calls, 0u);
  EXPECT_EQ(flow.signInView().form, 0u);
}
TEST_F(SignInTest, ExpiryDuringCheckRejectsLateSuccessIncludingClockWrap) {
  phone(UINT32_MAX - 500);
  action(AccountAction::Check, UINT32_MAX - 400);
  plugin.result = SignInOutcome::Ready;
  EXPECT_FALSE(finish(600));
  EXPECT_EQ(flow.signInView().scene, AccountScene::Expired);
  EXPECT_EQ(plugin.adoptions, 0u);
}
TEST_F(SignInTest, LocalExpiryNeedsNoNetworkAndRestartHasNewApproval) {
  phone();
  flow.observe(account, 1100);
  EXPECT_EQ(flow.signInView().scene, AccountScene::Expired);
  EXPECT_EQ(plugin.calls, 1u);
  EXPECT_EQ(action(AccountAction::Check, 1100), CommandStatus::Unavailable);
  EXPECT_EQ(action(AccountAction::Phone, 1100), CommandStatus::Accepted);
  EXPECT_FALSE(finish(1100));
  EXPECT_EQ(flow.signInView().scene, AccountScene::Phone);
}
TEST_F(SignInTest, UnsupportedAndTypedFailuresHaveNoAdoption) {
  for (const auto outcome :
       {SignInOutcome::Failed, SignInOutcome::TwoStep, SignInOutcome::TooOld, SignInOutcome::Unsupported}) {
    flow.action({account.ticket, 0, AccountAction::Begin}, account, 100);
    action(AccountAction::Phone);
    plugin.result = outcome;
    finish();
    const auto scene = outcome == SignInOutcome::TwoStep       ? AccountScene::TwoStep
                       : outcome == SignInOutcome::TooOld      ? AccountScene::Old
                       : outcome == SignInOutcome::Unsupported ? AccountScene::Limited
                                                               : AccountScene::Failed;
    EXPECT_EQ(flow.signInView().scene, scene);
  }
  EXPECT_EQ(plugin.adoptions, 0u);
}
TEST_F(SignInTest, UnsafeOrUnterminatedPublicLinkNeverPublished) {
  for (const auto* bad : {"http://host/approve", "https://user:secret@host/a", "https:///a", "https://host/\nsecret",
                          "https://host/a#secret", "https://host\\evil/a"}) {
    flow.action({account.ticket, 0, AccountAction::Begin}, account, 100);
    plugin.link = bad;
    action(AccountAction::Phone);
    finish();
    EXPECT_EQ(flow.signInView().scene, AccountScene::Failed);
    EXPECT_EQ(flow.signInView().link[0], 0);
  }
}
TEST_F(SignInTest, DuplicateAndWrongSceneActionsNeverQueueAnotherOperation) {
  EXPECT_EQ(action(AccountAction::Check), CommandStatus::Unavailable);
  action(AccountAction::Phone);
  EXPECT_EQ(action(AccountAction::Phone), CommandStatus::Unavailable);
  finish();
  EXPECT_EQ(plugin.calls, 1u);
}
TEST_F(SignInTest, LaunchFailureErasesQueuedManualAndShowsFailure) {
  plugin.caps.phone = false;
  EXPECT_EQ(action(AccountAction::Phone), CommandStatus::Accepted);
  EXPECT_EQ(flow.signInView().scene, AccountScene::Manual);
  AccountEntry entry;
  std::strcpy(entry.server.data(), "https://library.example");
  std::strcpy(entry.user.data(), "reader");
  std::strcpy(entry.password.data(), "private-password");
  flow.submit({account.ticket, flow.signInView().form, AccountAction::Manual}, entry, account, 100);
  ASSERT_TRUE(flow.takeWork());
  flow.launchFailed(account, 100);
  EXPECT_EQ(flow.signInView().scene, AccountScene::Failed);
  EXPECT_FALSE(flow.busy());
  EXPECT_EQ(plugin.calls, 0u);
}
TEST_F(SignInTest, InvalidOrRefusedEntryAlwaysErased) {
  AccountEntry entry;
  entry.password.fill('x');
  EXPECT_EQ(flow.submit({account.ticket, 999, AccountAction::Manual}, entry, account, 100), CommandStatus::Unavailable);
  for (const auto byte : entry.password) EXPECT_EQ(byte, 0);
}
TEST_F(SignInTest, CommitRefusalNeverReportsSignedIn) {
  phone();
  action(AccountAction::Check);
  plugin.allowAdopt = false;
  plugin.result = SignInOutcome::Ready;
  EXPECT_FALSE(finish());
  EXPECT_EQ(flow.signInView().scene, AccountScene::Failed);
  EXPECT_FALSE(flow.signInView().account.signedIn);
}
TEST_F(SignInTest, MalformedAdoptionNeverPublishesSuccess) {
  phone();
  action(AccountAction::Check);
  plugin.malformed = true;
  plugin.result = SignInOutcome::Ready;
  EXPECT_FALSE(finish());
  EXPECT_EQ(flow.signInView().scene, AccountScene::Failed);
  EXPECT_EQ(flow.signInView().account.ticket.epoch, account.ticket.epoch);
}
TEST_F(SignInTest, NoCapabilitiesStaysLimitedAndCancelRejectsRetiredTicket) {
  const auto old = flow.signInView().form;
  action(AccountAction::Cancel);
  plugin.caps = {};
  flow.action({account.ticket, 0, AccountAction::Begin}, account, 100);
  EXPECT_GT(flow.signInView().form, old);
  EXPECT_EQ(flow.signInView().scene, AccountScene::Limited);
  EXPECT_EQ(flow.action({account.ticket, old, AccountAction::Cancel}, account, 100), CommandStatus::Unavailable);
}
}  // namespace

namespace {
struct StagedAuthorityAdapter : AuthAdapter {
  bool enabled = true;
  unsigned networkCalls = 0;
  AuthCapabilities authCapabilities() const override { return {enabled, true, true}; }
  AuthResult authenticate(const CredentialCapture&) override {
    ++networkCalls;
    return {AuthError::None, 17};
  }
};
TEST(StagedAccountAuthority, AdoptsVerifiedAccountLocallyAndRejectsStaleOrMalformedResults) {
  StagedAuthorityAdapter adapter;
  Account account(adapter);
  const auto initial = account.snapshot().ticket;
  EXPECT_EQ(account.adoptStagedAccount({AuthError::AttestationRequired}, initial), AuthError::AttestationRequired);
  EXPECT_EQ(account.adoptStagedAccount({AuthError::None, 0}, initial), AuthError::InvalidResponse);
  EXPECT_FALSE(account.snapshot().signedIn);
  EXPECT_EQ(account.adoptStagedAccount({AuthError::None, 7, 8, 9}, initial), AuthError::None);
  auto adopted = account.snapshot();
  EXPECT_TRUE(adopted.signedIn);
  EXPECT_EQ(adopted.accountOwner, 7u);
  EXPECT_EQ(adopted.syncOwner, 8u);
  EXPECT_EQ(adopted.acquisitionOwner, 9u);
  EXPECT_EQ(adopted.ticket.epoch, initial.epoch + 1);
  EXPECT_EQ(account.adoptStagedAccount({AuthError::None, 10}, initial), AuthError::Stale);
  EXPECT_EQ(adapter.networkCalls, 0u);
}
TEST(StagedAccountAuthority, UnsupportedAuthorityCannotBeActivatedByStagedResult) {
  StagedAuthorityAdapter adapter;
  adapter.enabled = false;
  Account account(adapter);
  EXPECT_EQ(account.adoptStagedAccount({AuthError::None, 7}, account.snapshot().ticket), AuthError::Unsupported);
  EXPECT_FALSE(account.snapshot().signedIn);
}
TEST(StagedAccountAuthority, PreservesExplicitUserConnectorOnAccountAdoptionAndSignOut) {
  StagedAuthorityAdapter adapter;
  Account account(adapter);
  CredentialCapture credential;
  char secret[] = "synthetic";
  ASSERT_TRUE(credential.capture(LoginKind::Sync, "https://library.example", "reader", secret, sizeof(secret) - 1));
  ASSERT_EQ(account.signIn(credential, account.snapshot().ticket), AuthError::None);
  ASSERT_EQ(account.adoptStagedAccount({AuthError::None, 7, 8, 9}, account.snapshot().ticket), AuthError::None);
  EXPECT_EQ(account.snapshot().syncOwner, 17u);
  EXPECT_EQ(account.snapshot().syncOrigin, LoginOrigin::User);
  EXPECT_EQ(account.snapshot().acquisitionOrigin, LoginOrigin::Account);
  EXPECT_EQ(account.signOut(account.snapshot().ticket), AuthError::None);
  EXPECT_TRUE(account.snapshot().syncReady);
  EXPECT_FALSE(account.snapshot().acquisitionReady);
}
}  // namespace
