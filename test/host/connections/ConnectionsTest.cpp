// SPDX-License-Identifier: GPL-3.0-or-later
#include <gtest/gtest.h>
#include <cstring>
#include "booksync/services/Connections.h"
using namespace booksync;
namespace {
using A = ConnectionAction;
using S = ConnectionScene;
struct Harness {
  Connections service;
  ConnectionEntry entry{};
  ConnectionView view{};
  ConnectionWork work{};
  Harness() { service.open(); }
  CommandStatus send(A a, uint16_t choice = 0) {
    service.read(view);
    return service.submit({view.epoch, view.revision, a, choice}, entry);
  }
  void result(S scene) {
    ASSERT_TRUE(service.take(work));
    service.read(view);
    view.scene = scene;
    ASSERT_TRUE(service.publish(work.command, view));
  }
  void scanned() {
    ASSERT_EQ(send(A::Scan), CommandStatus::Accepted);
    ASSERT_TRUE(service.take(work));
    service.read(view);
    view.scene = S::WifiList;
    view.networkCount = 1;
    std::strcpy(view.networks[0].name.data(), "Reading room");
    view.networks[0].secured = true;
    ASSERT_TRUE(service.publish(work.command, view));
  }
};
TEST(Connections, RejectsRetiredCommandsAndErasesInput) {
  Harness h;
  h.service.read(h.view);
  auto old = h.view;
  h.service.retire(old.epoch);
  std::strcpy(h.entry.password.data(), "not-logged");
  EXPECT_EQ(h.service.submit({old.epoch, old.revision, A::Scan}, h.entry), CommandStatus::Unavailable);
  for (auto c : h.entry.password) EXPECT_EQ(c, 0);
  EXPECT_NE(h.service.open(), old.epoch);
}
TEST(Connections, DuplicateCannotReplacePendingWork) {
  Harness h;
  h.service.read(h.view);
  auto command = ConnectionCommand{h.view.epoch, h.view.revision, A::Scan};
  EXPECT_EQ(h.service.submit(command, h.entry), CommandStatus::Accepted);
  EXPECT_EQ(h.service.submit(command, h.entry), CommandStatus::Unavailable);
  EXPECT_TRUE(h.service.take(h.work));
  EXPECT_FALSE(h.service.take(h.work));
}
TEST(Connections, LateResultCannotReopenClosedScreen) {
  Harness h;
  h.send(A::Scan);
  h.service.take(h.work);
  h.service.open(true);
  EXPECT_FALSE(h.service.publish(h.work.command, {}));
  h.service.read(h.view);
  EXPECT_EQ(h.view.scene, S::PrivateOff);
}
TEST(Connections, HiddenNameAndPasswordConsumedOnlyByWorker) {
  Harness h;
  EXPECT_EQ(h.send(A::Hidden), CommandStatus::Accepted);
  std::strcpy(h.entry.name.data(), "Hidden network");
  std::strcpy(h.entry.password.data(), "transient");
  EXPECT_EQ(h.send(A::Join), CommandStatus::Accepted);
  EXPECT_EQ(h.entry.password[0], 0);
  EXPECT_TRUE(h.service.take(h.work));
  EXPECT_STREQ(h.work.entry.password.data(), "transient");
  EXPECT_STREQ(h.work.network.data(), "Hidden network");
  h.work.entry.clear();
}
TEST(Connections, JoinSaveAndForgetRequireExplicitConfirmation) {
  Harness h; h.scanned();
  EXPECT_EQ(h.send(A::Save), CommandStatus::Unavailable);
  EXPECT_EQ(h.send(A::Choose, 4), CommandStatus::Unavailable);
  EXPECT_EQ(h.send(A::Choose), CommandStatus::Accepted);
  EXPECT_EQ(h.send(A::Join), CommandStatus::Accepted);
  h.result(S::WifiSave);
  EXPECT_EQ(h.send(A::Save), CommandStatus::Accepted);
  ASSERT_TRUE(h.service.take(h.work));
  h.service.read(h.view); h.view.scene = S::WifiReady; h.view.saved = true;
  ASSERT_TRUE(h.service.publish(h.work.command, h.view));
  EXPECT_EQ(h.send(A::Forget), CommandStatus::Unavailable);
  EXPECT_EQ(h.send(A::ForgetPrompt), CommandStatus::Accepted);
  EXPECT_EQ(h.send(A::Back), CommandStatus::Accepted);
  EXPECT_EQ(h.send(A::ForgetPrompt), CommandStatus::Accepted);
  EXPECT_EQ(h.send(A::Forget), CommandStatus::Accepted);
}
TEST(Connections, MalformedAndUnsafeApprovalLinksNeverPublish) {
  Harness h; h.send(A::Private); h.result(S::PrivateOff); h.send(A::Pair); h.service.take(h.work);
  h.service.read(h.view); h.view.scene = S::PairScan;
  std::strcpy(h.view.link.data(), "https://evil.example/secret");
  EXPECT_FALSE(h.service.publish(h.work.command, h.view));
  std::strcpy(h.view.link.data(), "https://login.tailscale.com/a/public");
  EXPECT_TRUE(h.service.publish(h.work.command, h.view));
}
TEST(Connections, BoundsCheckedBeforePublication) {
  Harness h; h.send(A::Scan); h.service.take(h.work);
  h.view.networkCount = 5;
  EXPECT_FALSE(h.service.publish(h.work.command, h.view));
  h.view.networkCount = 1; h.view.networks[0].name.fill('x');
  EXPECT_FALSE(h.service.publish(h.work.command, h.view));
}
TEST(Connections, PairManualCheckAndExplicitUnpair) {
  Harness h; h.send(A::Private); h.result(S::PrivateOff);
  EXPECT_EQ(h.send(A::Unpair), CommandStatus::Unavailable);
  EXPECT_EQ(h.send(A::Pair), CommandStatus::Accepted);
  h.result(S::PairScan);
  EXPECT_EQ(h.send(A::Check), CommandStatus::Accepted);
  h.result(S::PairUnapproved);
  EXPECT_EQ(h.send(A::Check), CommandStatus::Accepted);
  ASSERT_TRUE(h.service.take(h.work));
  h.service.read(h.view); h.view.scene = S::PairConnected; h.view.paired = true;
  ASSERT_TRUE(h.service.publish(h.work.command, h.view));
  EXPECT_EQ(h.send(A::Unpair), CommandStatus::Unavailable);
  EXPECT_EQ(h.send(A::UnpairPrompt), CommandStatus::Accepted);
  EXPECT_EQ(h.send(A::Unpair), CommandStatus::Accepted);
  h.result(S::PrivateRepair);
}
TEST(Connections, RegionMustBelongToPublishedPage) {
  Harness h; h.send(A::Private); h.result(S::PrivateOff); h.send(A::Route); h.result(S::Relay);
  EXPECT_EQ(h.send(A::Region, 42), CommandStatus::Unavailable);
  h.send(A::Regions); ASSERT_TRUE(h.service.take(h.work));
  h.service.read(h.view); h.view.scene = S::RelayRegions; h.view.regionCount = 1;
  h.view.regions[0].id = 42; std::strcpy(h.view.regions[0].code.data(), "sea");
  ASSERT_TRUE(h.service.publish(h.work.command, h.view));
  EXPECT_EQ(h.send(A::Region, 41), CommandStatus::Unavailable);
  EXPECT_EQ(h.send(A::Region, 42), CommandStatus::Accepted);
}
TEST(Connections, BackDoesNotMutatePendingWorkerAndRetirementCancelsDelivery) {
  Harness h; h.send(A::Scan);
  EXPECT_EQ(h.send(A::Back), CommandStatus::Unavailable);
  h.service.read(h.view); h.service.retire(h.view.epoch);
  EXPECT_FALSE(h.service.take(h.work));
}
TEST(Connections, NetworkAdmissionOutcomesArePublishedWithoutInventingSuccess) {
  for (auto scene : {S::NetworkWait, S::NetworkRefused, S::NetworkRecover, S::PairNoWifi, S::PairFailed,
                     S::PairExpired, S::WifiFailed, S::WifiCaptive, S::WifiEmpty}) {
    Harness h; h.send(A::Scan); h.result(scene); h.service.read(h.view);
    EXPECT_EQ(h.view.scene, scene);
    EXPECT_FALSE(h.view.wifi); EXPECT_FALSE(h.view.paired);
  }
}
}  // namespace
