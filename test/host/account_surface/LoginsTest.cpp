#include <gtest/gtest.h>

#include <cstring>

#include "booksync/ui/account/Logins.h"
using namespace booksync;
namespace {
class LoginLibrary final : public Library {
 public:
  AccountView value{};
  LoginResult completion{};
  LoginRequest request{};
  mutable unsigned reads = 0;
  unsigned commands = 0;
  bool captured = false, wasDerived = false;
  CommandStatus response = CommandStatus::Accepted;
  LoginLibrary() {
    value.ticket = {4, 8};
    value.signedIn = true;
    value.accountSupported = value.syncSupported = value.catalogSupported = true;
    value.syncOrigin = LoginOrigin::User;
    value.catalogOrigin = LoginOrigin::Account;
  }
  Capabilities capabilities() const override { return {}; }
  Snapshot snapshot() const override { return {}; }
  CommandStatus submit(Intent) override { return CommandStatus::Unavailable; }
  AccountView accountView() const override {
    ++reads;
    return value;
  }
  LoginResult loginResult() const override {
    ++reads;
    return completion;
  }
  CommandStatus loginCommand(LoginRequest r, AccountEntry& input) override {
    ++commands;
    if (r.action != LoginAction::Retire) {
      request = r;
      captured = input.password[0] != 0;
      wasDerived = r.derived;
      completion = {r.ticket, r.ticket, r.id, LoginError::None, true};
    }
    input.clear();
    return response;
  }
  void finish(LoginError error = LoginError::None) {
    if (error == LoginError::None) ++value.ticket.epoch;
    completion.adopted = value.ticket;
    completion.pending = false;
    completion.error = error;
  }
};
void type(Logins& form, const char* text) {
  while (*text) ASSERT_TRUE(form.appendLoginByte(*text++));
}
}  // namespace
TEST(Logins, InitialFocusAndReturnToSelectedService) {
  LoginLibrary lib;
  Logins f(lib);
  f.enterLogins();
  EXPECT_EQ(f.focus(), 2);
  f.chooseLoginControl(1);
  EXPECT_EQ(f.service(), LoginService::Opds);
  EXPECT_EQ(f.focus(), 0);
  f.backLogins();
  EXPECT_EQ(f.page(), LoginPage::Overview);
  EXPECT_EQ(f.focus(), 1);
  f.chooseLoginControl(0);
  f.chooseLoginControl(f.controls() - 1);
  EXPECT_EQ(f.page(), LoginPage::ConfirmRemoval);
  EXPECT_EQ(f.focus(), 0);
  f.activateLoginControl();
  EXPECT_EQ(f.page(), LoginPage::Editing);
  EXPECT_EQ(lib.commands, 0u);
  f.backLogins();
  f.chooseLoginControl(3);
  EXPECT_EQ(f.page(), LoginPage::ConfirmSignOut);
  EXPECT_EQ(f.focus(), 0);
  f.backLogins();
  EXPECT_EQ(f.page(), LoginPage::Overview);
  EXPECT_EQ(lib.commands, 0u);
}
TEST(Logins, OriginNotNameControlsExplicitReplacementAndRemoval) {
  LoginLibrary lib;
  Logins f(lib);
  for (const auto o : {LoginOrigin::None, LoginOrigin::User, LoginOrigin::Account}) {
    for (bool signedIn : {false, true}) {
      lib.value.signedIn = signedIn;
      lib.value.syncOrigin = o;
      f.enterLogins();
      f.chooseLoginControl(0);
      EXPECT_EQ(f.canReplace(), signedIn && o == LoginOrigin::User);
      EXPECT_EQ(f.canRemove(), o != LoginOrigin::None);
      EXPECT_EQ(f.controls(), 6 + int(f.canReplace()) + int(f.canRemove()));
    }
  }
}
TEST(Logins, SaveIsIndependentAndDerivedModeIsExplicitAndInputIsErased) {
  LoginLibrary lib;
  Logins f(lib);
  f.enterLogins();
  f.chooseLoginControl(0);
  f.chooseLoginControl(2);
  type(f, "server");
  f.nextLoginField();
  type(f, "user");
  f.nextLoginField();
  type(f, "secret");
  f.chooseLoginControl(5);
  f.chooseLoginControl(1);
  EXPECT_TRUE(lib.captured);
  EXPECT_TRUE(lib.wasDerived);
  EXPECT_EQ(lib.request.service, LoginService::Sync);
  EXPECT_EQ(lib.request.action, LoginAction::Save);
  EXPECT_EQ(f.page(), LoginPage::Submitting);
  EXPECT_EQ(f.entry().password[0], 0);
  EXPECT_STREQ(f.entry().server.data(), "server");
  EXPECT_STREQ(f.entry().user.data(), "user");
  lib.finish();
  EXPECT_TRUE(f.pollLogins());
  EXPECT_EQ(f.page(), LoginPage::Overview);
  EXPECT_EQ(f.focus(), 0);
  EXPECT_EQ(f.entry().server[0], 0);
  EXPECT_EQ(f.entry().user[0], 0);
}
TEST(Logins, OpdsHasNoDerivedModeAndNoServerAccountIsRequired) {
  LoginLibrary lib;
  lib.value.signedIn = false;
  Logins f(lib);
  f.enterLogins();
  f.chooseLoginControl(1);
  EXPECT_EQ(f.managementStart(), 5);
  f.chooseLoginControl(2);
  type(f, "server");
  f.nextLoginField();
  type(f, "user");
  f.nextLoginField();
  type(f, "secret");
  f.chooseLoginControl(1);
  EXPECT_FALSE(lib.wasDerived);
  EXPECT_EQ(lib.request.service, LoginService::Opds);
}
TEST(Logins, AllErrorsStayInlineKeepNonsecretFieldsAndEraseSecret) {
  for (auto error : {LoginError::Unauthorized, LoginError::Unavailable, LoginError::Forbidden, LoginError::Expired,
                     LoginError::Failed, LoginError::Unsupported}) {
    LoginLibrary lib;
    Logins f(lib);
    f.enterLogins();
    f.chooseLoginControl(1);
    f.chooseLoginControl(2);
    type(f, "server");
    f.nextLoginField();
    type(f, "user");
    f.nextLoginField();
    type(f, "secret");
    f.chooseLoginControl(1);
    lib.finish(error);
    f.pollLogins();
    EXPECT_TRUE(f.live());
    EXPECT_EQ(f.page(), LoginPage::Editing);
    EXPECT_EQ(f.service(), LoginService::Opds);
    EXPECT_EQ(f.error(), error);
    EXPECT_EQ(f.entry().password[0], 0);
    EXPECT_STREQ(f.entry().server.data(), "server");
    EXPECT_STREQ(f.entry().user.data(), "user");
    EXPECT_EQ(lib.commands, 1u);
    f.backLogins();
    EXPECT_EQ(f.entry().server[0], 0);
  }
}
TEST(Logins, RefusalDoesNotLoseNonsecretFieldsOrRetainPassword) {
  LoginLibrary lib;
  lib.response = CommandStatus::Unsupported;
  Logins f(lib);
  f.enterLogins();
  f.chooseLoginControl(0);
  f.chooseLoginControl(2);
  type(f, "server");
  f.nextLoginField();
  type(f, "user");
  f.nextLoginField();
  type(f, "secret");
  f.chooseLoginControl(1);
  EXPECT_EQ(f.page(), LoginPage::Editing);
  EXPECT_EQ(f.error(), LoginError::Unsupported);
  EXPECT_STREQ(f.entry().server.data(), "server");
  EXPECT_EQ(f.entry().password[0], 0);
}
TEST(Logins, CancelPendingRetiresDeliveryAndLateResultCannotReopen) {
  LoginLibrary lib;
  Logins f(lib);
  f.enterLogins();
  f.chooseLoginControl(0);
  f.chooseLoginControl(1);
  f.backLogins();
  EXPECT_EQ(f.page(), LoginPage::Overview);
  EXPECT_EQ(lib.commands, 2u);
  lib.finish();
  f.backLogins();
  const auto reads = lib.reads, commands = lib.commands;
  for (int i = 0; i < 3; ++i) {
    EXPECT_FALSE(f.pollLogins());
    f.activateLoginControl();
    f.backLogins();
  }
  EXPECT_EQ(lib.reads, reads);
  EXPECT_EQ(lib.commands, commands);
  EXPECT_FALSE(f.live());
}
TEST(Logins, CompletionOfDifferentFormOrOwnerIsIgnoredAndABAIsRetired) {
  LoginLibrary lib;
  Logins f(lib);
  f.enterLogins();
  f.chooseLoginControl(0);
  f.chooseLoginControl(1);
  ++lib.completion.id;
  lib.completion.pending = false;
  f.pollLogins();
  EXPECT_EQ(f.page(), LoginPage::Submitting);
  --lib.completion.id;
  ++lib.completion.origin.epoch;
  f.pollLogins();
  EXPECT_EQ(f.page(), LoginPage::Submitting);
  ++lib.value.ticket.epoch;
  f.pollLogins();
  EXPECT_FALSE(f.live());
  Logins reopened(lib);
  reopened.enterLogins();
  reopened.chooseLoginControl(0);
  reopened.chooseLoginControl(1);
  EXPECT_GT(lib.request.id, lib.completion.id - 1);
}
TEST(Logins, DestructiveCommandsRequireExplicitSecondAction) {
  LoginLibrary lib;
  Logins f(lib);
  f.enterLogins();
  f.chooseLoginControl(3);
  f.activateLoginControl();
  EXPECT_EQ(lib.commands, 0u);
  f.chooseLoginControl(3);
  f.chooseLoginControl(1);
  EXPECT_EQ(lib.request.action, LoginAction::SignOut);
  lib.finish();
  f.pollLogins();
  EXPECT_EQ(f.page(), LoginPage::Overview);
  f.chooseLoginControl(1);
  f.chooseLoginControl(f.controls() - 1);
  f.chooseLoginControl(1);
  EXPECT_EQ(lib.request.action, LoginAction::Remove);
  EXPECT_EQ(lib.request.service, LoginService::Opds);
}
TEST(Logins, OriginResultsRequireExactChildCorrelationAndDoneKeepsSummaryFocus) {
  LoginLibrary lib;
  Logins f(lib);
  f.enterLogins();
  f.chooseLoginControl(2);
  EXPECT_TRUE(f.signInRequested());
  const auto origin = lib.value.ticket;
  ++lib.value.ticket.epoch;
  EXPECT_FALSE(f.signedInResult({99, origin.epoch}, lib.value.ticket));
  EXPECT_TRUE(f.signedInResult(origin, lib.value.ticket));
  EXPECT_EQ(f.page(), LoginPage::Origins);
  f.activateLoginControl();
  EXPECT_EQ(f.page(), LoginPage::Overview);
  EXPECT_EQ(f.focus(), 2);
  f.retireLogins();
  EXPECT_FALSE(f.signedInResult(origin, lib.value.ticket));
}

TEST(Logins, ReopeningInSameEpochRejectsPriorFormCompletion) {
  LoginLibrary lib;
  LoginRequest old;
  {
    Logins first(lib);
    first.enterLogins();
    first.chooseLoginControl(0);
    first.chooseLoginControl(1);
    old = lib.request;
    first.retireLogins();
  }
  Logins second(lib);
  second.enterLogins();
  second.chooseLoginControl(0);
  second.chooseLoginControl(1);
  EXPECT_GT(lib.request.id, old.id);
  lib.completion = {old.ticket, old.ticket, old.id, LoginError::Unauthorized, false};
  EXPECT_FALSE(second.pollLogins());
  EXPECT_EQ(second.page(), LoginPage::Submitting);
}

TEST(Logins, UnsupportedCapabilityDoesNotSupplyCredentialsOrStartAnotherLogin) {
  LoginLibrary lib;
  lib.value.syncSupported = false;
  Logins f(lib);
  f.enterLogins();
  f.chooseLoginControl(0);
  EXPECT_EQ(f.error(), LoginError::Unsupported);
  EXPECT_EQ(lib.commands, 0u);
  EXPECT_FALSE(f.signInRequested());
  f.backLogins();
  EXPECT_EQ(f.focus(), 0);
}
