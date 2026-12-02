#include <gtest/gtest.h>

#include "booksync/services/LoginCommands.h"
using namespace booksync;
namespace {
struct Adapter final : AuthAdapter {
  bool fail = false;
  unsigned clears = 0, removes = 0;
  AuthResult authenticate(const CredentialCapture&) override { return {AuthError::None, 9}; }
  AuthCapabilities authCapabilities() const override { return {true, true, true}; }
  AuthError removeLogin(LoginKind) override {
    ++removes;
    return fail ? AuthError::Unavailable : AuthError::None;
  }
  bool revokeAccount() override {
    ++clears;
    return !fail;
  }
};
bool erased(const AccountEntry& e) {
  for (char c : e.server)
    if (c) return false;
  for (char c : e.user)
    if (c) return false;
  for (char c : e.password)
    if (c) return false;
  return true;
}
}  // namespace
TEST(LoginCommands, AllNineOriginPairsUseSameAccountAuthorityAndPublishExactResultTicket) {
  for (unsigned s = 0; s < 3; ++s)
    for (unsigned o = 0; o < 3; ++o) {
      Adapter a;
      Account account(a);
      LoginCommands commands(account);
      AccountEntry input;
      // Stage account-provided slots, then explicitly restore independent slots.
      ASSERT_EQ(account.adoptStagedAccount({AuthError::None, 1, s == 1 ? 2u : 0u, o == 1 ? 3u : 0u},
                                           account.snapshot().ticket),
                AuthError::None);
      CredentialCapture credential;
      for (const auto kind : {LoginKind::Sync, LoginKind::Acquisition}) {
        if ((kind == LoginKind::Sync ? s : o) != 2) continue;
        char secret[] = "synthetic";
        ASSERT_TRUE(credential.capture(kind, "origin", "user", secret, sizeof(secret) - 1));
        ASSERT_EQ(account.signIn(credential, account.snapshot().ticket), AuthError::None);
      }
      const auto before = account.snapshot();
      input.password[0] = 'x';
      EXPECT_EQ(commands.command({before.ticket, 7, LoginService::Sync, LoginAction::SignOut}, input),
                CommandStatus::Accepted);
      EXPECT_TRUE(erased(input));
      EXPECT_FALSE(account.snapshot().signedIn);
      EXPECT_EQ(account.snapshot().syncReady, s == 2);
      EXPECT_EQ(account.snapshot().acquisitionReady, o == 2);
      EXPECT_EQ(commands.result().origin.epoch, before.ticket.epoch);
      EXPECT_EQ(commands.result().adopted.epoch, account.snapshot().ticket.epoch);
      EXPECT_EQ(commands.result().error, LoginError::None);
    }
}
TEST(LoginCommands, UnsupportedSaveAndReplacementNeverMintUncheckedCredentials) {
  Adapter a;
  Account account(a);
  LoginCommands c(account);
  AccountEntry e;
  for (auto action : {LoginAction::Save, LoginAction::Replace}) {
    e.server.fill('x');
    e.user.fill('y');
    e.password.fill('z');
    EXPECT_EQ(c.command({account.snapshot().ticket, 1, LoginService::Sync, action, true}, e),
              CommandStatus::Unsupported);
    EXPECT_TRUE(erased(e));
    EXPECT_EQ(account.snapshot().ticket.epoch, 0u);
    EXPECT_EQ(a.clears + a.removes, 0u);
  }
}
TEST(LoginCommands, StaleEpochAndFailedCheckpointPreserveAuthority) {
  Adapter a;
  Account account(a);
  LoginCommands c(account);
  AccountEntry e;
  ASSERT_EQ(account.adoptStagedAccount({AuthError::None, 1, 2, 3}, account.snapshot().ticket), AuthError::None);
  const auto before = account.snapshot();
  a.fail = true;
  e.password[0] = 'x';
  EXPECT_EQ(c.command({before.ticket, 1, LoginService::Opds, LoginAction::Remove}, e), CommandStatus::Accepted);
  EXPECT_EQ(c.result().error, LoginError::Unavailable);
  EXPECT_TRUE(erased(e));
  EXPECT_EQ(account.snapshot().ticket.epoch, before.ticket.epoch);
  EXPECT_TRUE(account.snapshot().acquisitionReady);
  EXPECT_EQ(c.command({{before.ticket.owner, before.ticket.epoch - 1}, 2, LoginService::Sync, LoginAction::SignOut}, e),
            CommandStatus::Unavailable);
  EXPECT_TRUE(account.snapshot().signedIn);
  EXPECT_EQ(a.clears, 0u);
  EXPECT_EQ(c.command({before.ticket, 3, LoginService::Sync, LoginAction::SignOut}, e), CommandStatus::Accepted);
  EXPECT_TRUE(account.snapshot().signedIn);
  EXPECT_EQ(c.result().error, LoginError::Unavailable);
}
