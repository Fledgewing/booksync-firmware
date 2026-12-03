#include <gtest/gtest.h>

#include "booksync/services/SettingsSecurity.h"
using namespace booksync;
namespace {
struct Store {
  SettingsCode code{1, 2, 3, 4};
  unsigned writes = 0, removes = 0;
  bool ok = true;
  SettingsSecurityPorts ports() {
    return {this, [](void* p, const SettingsCode& c) { return c == static_cast<Store*>(p)->code; },
            [](void* p, const SettingsCode& c) {
              auto& s = *static_cast<Store*>(p);
              ++s.writes;
              if (!s.ok) return false;
              s.code = c;
              return true;
            },
            [](void* p) {
              auto& s = *static_cast<Store*>(p);
              ++s.removes;
              return s.ok;
            }};
  }
};
CommandStatus send(SettingsSecurity& s, SecurityAction action, uint8_t digit = 0) {
  auto v = s.securityView();
  return s.submitSecurity({v.epoch, v.revision, action, digit});
}
void type(SettingsSecurity& s, SettingsCode c = {1, 2, 3, 4}) {
  for (auto d : c) ASSERT_EQ(send(s, SecurityAction::Digit, d), CommandStatus::Accepted);
}
}  // namespace
TEST(SettingsSecurity, NewRepeatStoreAndRetire) {
  SettingsSecurity s;
  Store store;
  s.enterSecurity(false);
  send(s, SecurityAction::SetCode);
  type(s);
  send(s, SecurityAction::Confirm);
  EXPECT_EQ(s.securityView().scene, SecurityScene::Repeat);
  EXPECT_EQ(s.securityView().entered, 0);
  type(s);
  send(s, SecurityAction::Confirm);
  EXPECT_EQ(store.writes, 0u);
  s.workSecurity(store.ports());
  EXPECT_TRUE(s.securityView().configured);
  EXPECT_EQ(store.writes, 1u);
  EXPECT_EQ(s.securityView().entered, 0);
  s.retireSecurity(s.securityView().epoch);
  EXPECT_FALSE(s.securityView().authorized);
  EXPECT_FALSE(s.securityView().open);
}
TEST(SettingsSecurity, MismatchAndFailureKeepPreviousCode) {
  SettingsSecurity s;
  Store store;
  s.enterSecurity(false);
  send(s, SecurityAction::SetCode);
  type(s);
  send(s, SecurityAction::Confirm);
  type(s, {9, 8, 7, 6});
  send(s, SecurityAction::Confirm);
  EXPECT_EQ(s.securityView().scene, SecurityScene::Mismatch);
  s.workSecurity(store.ports());
  EXPECT_EQ(store.writes, 0u);
  send(s, SecurityAction::Retry);
  type(s);
  send(s, SecurityAction::Confirm);
  type(s);
  send(s, SecurityAction::Confirm);
  store.ok = false;
  s.workSecurity(store.ports());
  EXPECT_EQ(s.securityView().scene, SecurityScene::SaveFailed);
  EXPECT_FALSE(s.securityView().configured);
}
TEST(SettingsSecurity, WrongAndForgotCannotRemoveOrAuthorize) {
  SettingsSecurity s;
  Store store;
  s.enterSecurity(true, true, true);
  type(s, {0, 0, 0, 0});
  send(s, SecurityAction::Confirm);
  s.workSecurity(store.ports());
  EXPECT_EQ(s.securityView().scene, SecurityScene::Wrong);
  EXPECT_FALSE(s.securityView().authorized);
  send(s, SecurityAction::Forgot);
  EXPECT_EQ(s.securityView().scene, SecurityScene::Forgot);
  EXPECT_NE(send(s, SecurityAction::Remove), CommandStatus::Accepted);
  EXPECT_NE(send(s, SecurityAction::Confirm), CommandStatus::Accepted);
  EXPECT_EQ(store.removes, 0u);
  send(s, SecurityAction::Back);
  type(s);
  send(s, SecurityAction::Confirm);
  s.workSecurity(store.ports());
  EXPECT_TRUE(s.securityView().authorized);
  EXPECT_FALSE(s.securityView().open);
}
TEST(SettingsSecurity, RemoveNeedsUnlockAndDurableSuccess) {
  SettingsSecurity s;
  Store store;
  s.enterSecurity(true);
  EXPECT_NE(send(s, SecurityAction::Remove), CommandStatus::Accepted);
  send(s, SecurityAction::Unlock);
  type(s);
  send(s, SecurityAction::Confirm);
  s.workSecurity(store.ports());
  send(s, SecurityAction::Remove);
  store.ok = false;
  send(s, SecurityAction::Confirm);
  s.workSecurity(store.ports());
  EXPECT_TRUE(s.securityView().configured);
  EXPECT_EQ(s.securityView().scene, SecurityScene::SaveFailed);
}
TEST(SettingsSecurity, StaleEntryAndCancelNeverWrite) {
  SettingsSecurity s;
  Store store;
  s.enterSecurity(false);
  auto old = s.securityView();
  send(s, SecurityAction::SetCode);
  type(s);
  EXPECT_NE(s.submitSecurity({old.epoch, old.revision, SecurityAction::Confirm}), CommandStatus::Accepted);
  send(s, SecurityAction::Back);
  EXPECT_EQ(s.securityView().entered, 0);
  EXPECT_FALSE(s.workSecurity(store.ports()));
  EXPECT_EQ(store.writes, 0u);
  s.enterSecurity(false);
  EXPECT_NE(s.submitSecurity({old.epoch, old.revision, SecurityAction::SetCode}), CommandStatus::Accepted);
}
TEST(SettingsSecurity, UnreadableStoreFailsClosedAndDigitsAreBounded) {
  SettingsSecurity s;
  s.enterSecurity(true, false);
  EXPECT_FALSE(s.securityView().authorized);
  EXPECT_NE(send(s, SecurityAction::SetCode), CommandStatus::Accepted);
  s.enterSecurity(false);
  send(s, SecurityAction::SetCode);
  EXPECT_NE(send(s, SecurityAction::Digit, 10), CommandStatus::Accepted);
  EXPECT_NE(send(s, SecurityAction::Confirm), CommandStatus::Accepted);
  type(s);
  EXPECT_NE(send(s, SecurityAction::Digit, 1), CommandStatus::Accepted);
  send(s, SecurityAction::Erase);
  EXPECT_EQ(s.securityView().entered, 3);
}

TEST(SettingsSecurity, UnreadableCodeCanViewPhysicalRecoveryWithoutUnlocking) {
  SettingsSecurity s;
  s.enterSecurity(true, false, true);
  EXPECT_EQ(send(s, SecurityAction::Forgot), CommandStatus::Accepted);
  EXPECT_EQ(s.securityView().scene, SecurityScene::Forgot);
  EXPECT_FALSE(s.securityView().authorized);
  EXPECT_NE(send(s, SecurityAction::Confirm), CommandStatus::Accepted);
  EXPECT_EQ(send(s, SecurityAction::Back), CommandStatus::Accepted);
  EXPECT_EQ(s.securityView().scene, SecurityScene::Unavailable);
  EXPECT_FALSE(s.securityView().authorized);
}
