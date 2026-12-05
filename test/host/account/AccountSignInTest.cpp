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
  SignInReason failure = SignInReason::BadReply;
  uint16_t httpStatus = 0;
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
    out.failure = failure;
    out.httpStatus = httpStatus;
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
  void manualSignIn(const CredentialCapture& input, SignInReply& out, SignInPermit permit) override {
    EXPECT_EQ(input.kind(), LoginKind::Account);
    EXPECT_EQ(input.origin(), "https://library.example");
    EXPECT_EQ(input.user(), "reader");
    EXPECT_EQ(input.secret(), "private-password");
    checkApproval(out, permit);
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
  void manual(uint32_t now = 100) {
    const auto calls = plugin.calls;
    ASSERT_EQ(action(AccountAction::Manual, now), CommandStatus::Accepted);
    EXPECT_EQ(plugin.calls, calls);
    EXPECT_EQ(flow.signInView().scene, AccountScene::Manual);
  }
  void submitManual(uint32_t now = 100) {
    if (flow.signInView().scene != AccountScene::Manual) manual(now);
    AccountEntry entry;
    std::strcpy(entry.server.data(), "https://library.example");
    std::strcpy(entry.user.data(), "reader");
    std::strcpy(entry.password.data(), "private-password");
    ASSERT_EQ(flow.submit({account.ticket, flow.signInView().form, AccountAction::Manual}, entry, account, now),
              CommandStatus::Accepted);
  }
};
TEST_F(SignInTest, JoinedFailurePublishesReasonAndRetryClearsIt) {
  submitManual();
  plugin.result = SignInOutcome::Failed;
  plugin.failure = SignInReason::WrongCredentials;
  plugin.httpStatus = 401;
  EXPECT_FALSE(finish());
  EXPECT_EQ(flow.signInView().scene, AccountScene::Failed);
  EXPECT_EQ(flow.signInView().failure, SignInReason::WrongCredentials);
  EXPECT_EQ(flow.signInView().httpStatus, 401);
  manual();
  EXPECT_EQ(flow.signInView().failure, SignInReason::BadReply);
  EXPECT_EQ(flow.signInView().httpStatus, 0);
}
TEST_F(SignInTest, ManualEntryErasedAndMaskedFromSnapshot) {
  manual();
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
  manual();
  plugin.result = SignInOutcome::Ready;
  submitManual();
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
  manual();
  plugin.result = SignInOutcome::Ready;
  std::atomic<bool> entered{false}, release{false};
  plugin.entered = &entered;
  plugin.release = &release;
  submitManual();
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
  manual();
  submitManual();
  ASSERT_TRUE(flow.takeWork());
  plugin.result = SignInOutcome::Ready;
  flow.run();
  ++account.ticket.epoch;
  EXPECT_FALSE(flow.settle(account, 100));
  EXPECT_EQ(plugin.adoptions, 0u);
  EXPECT_EQ(flow.signInView().form, 0u);
}
TEST_F(SignInTest, SelectionChangeRetiresQueuedWork) {
  submitManual();
  account.selectedService = 0;
  flow.observe(account, 100);
  EXPECT_FALSE(flow.takeWork());
  EXPECT_EQ(plugin.calls, 0u);
  EXPECT_EQ(flow.signInView().form, 0u);
}
TEST_F(SignInTest, UnsupportedAndTypedFailuresHaveNoAdoption) {
  for (const auto outcome :
       {SignInOutcome::Failed, SignInOutcome::TwoStep, SignInOutcome::TooOld, SignInOutcome::Unsupported}) {
    flow.action({account.ticket, 0, AccountAction::Begin}, account, 100);
    submitManual();
    plugin.result = outcome;
    finish();
    const auto scene = outcome == SignInOutcome::TwoStep       ? AccountScene::Failed
                       : outcome == SignInOutcome::TooOld      ? AccountScene::Old
                       : outcome == SignInOutcome::Unsupported ? AccountScene::Limited
                                                               : AccountScene::Failed;
    EXPECT_EQ(flow.signInView().scene, scene);
  }
  EXPECT_EQ(plugin.adoptions, 0u);
}
TEST_F(SignInTest, PasswordOnlyEvenWhenPluginAdvertisesPhoneAndStalePhoneActionsAreRejected) {
  EXPECT_EQ(action(static_cast<AccountAction>(1)), CommandStatus::Unsupported);
  EXPECT_EQ(action(static_cast<AccountAction>(2)), CommandStatus::Unsupported);
  EXPECT_FALSE(flow.takeWork());
  manual();
  EXPECT_EQ(action(AccountAction::Manual), CommandStatus::Unsupported);
  submitManual();
  EXPECT_EQ(action(AccountAction::Manual), CommandStatus::Unavailable);
  EXPECT_FALSE(finish());
  // A Pending approval reply cannot publish an approval link or screen.
  EXPECT_EQ(flow.signInView().scene, AccountScene::Failed);
}
TEST_F(SignInTest, PhoneOnlyPluginIsLimitedWithoutAnyNetworkCall) {
  action(AccountAction::Cancel);
  plugin.caps = {false, true};
  EXPECT_EQ(flow.action({account.ticket, 0, AccountAction::Begin}, account, 100), CommandStatus::Accepted);
  EXPECT_EQ(flow.signInView().scene, AccountScene::Limited);
  EXPECT_EQ(action(AccountAction::Manual), CommandStatus::Unsupported);
  EXPECT_EQ(plugin.calls, 0u);
}
TEST_F(SignInTest, LaunchFailureErasesQueuedManualAndShowsFailure) {
  plugin.caps.phone = false;
  EXPECT_EQ(action(AccountAction::Manual), CommandStatus::Accepted);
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
  manual();
  submitManual();
  plugin.allowAdopt = false;
  plugin.result = SignInOutcome::Ready;
  EXPECT_FALSE(finish());
  EXPECT_EQ(flow.signInView().scene, AccountScene::Failed);
  EXPECT_FALSE(flow.signInView().account.signedIn);
}
TEST_F(SignInTest, MalformedAdoptionNeverPublishesSuccess) {
  manual();
  submitManual();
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
