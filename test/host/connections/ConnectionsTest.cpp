// SPDX-License-Identifier: GPL-3.0-or-later
#include <gtest/gtest.h>

#include <cstring>

#include "booksync/services/Connections.h"
#include "tailnet/shim/RelayRegionCache.h"
#include "tailnet/shim/TailnetLogRedaction.h"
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
  Harness h;
  h.scanned();
  EXPECT_EQ(h.send(A::Save), CommandStatus::Unavailable);
  EXPECT_EQ(h.send(A::Choose, 4), CommandStatus::Unavailable);
  EXPECT_EQ(h.send(A::Choose), CommandStatus::Accepted);
  EXPECT_EQ(h.send(A::Join), CommandStatus::Accepted);
  h.result(S::WifiSave);
  EXPECT_EQ(h.send(A::Save), CommandStatus::Accepted);
  ASSERT_TRUE(h.service.take(h.work));
  h.service.read(h.view);
  h.view.scene = S::WifiReady;
  h.view.saved = true;
  ASSERT_TRUE(h.service.publish(h.work.command, h.view));
  EXPECT_EQ(h.send(A::Forget), CommandStatus::Unavailable);
  EXPECT_EQ(h.send(A::ForgetPrompt), CommandStatus::Accepted);
  EXPECT_EQ(h.send(A::Back), CommandStatus::Accepted);
  EXPECT_EQ(h.send(A::ForgetPrompt), CommandStatus::Accepted);
  EXPECT_EQ(h.send(A::Forget), CommandStatus::Accepted);
}
TEST(Connections, MalformedAndUnsafeApprovalLinksNeverPublish) {
  Harness h;
  h.send(A::Private);
  h.result(S::PrivateOff);
  h.send(A::Pair);
  h.service.take(h.work);
  h.service.read(h.view);
  h.view.scene = S::PairScan;
  std::strcpy(h.view.link.data(), "https://evil.example/secret");
  EXPECT_FALSE(h.service.publish(h.work.command, h.view));
  std::strcpy(h.view.link.data(), "https://login.tailscale.com/a/public");
  EXPECT_TRUE(h.service.publish(h.work.command, h.view));
}
TEST(Connections, BoundsCheckedBeforePublication) {
  Harness h;
  h.send(A::Scan);
  h.service.take(h.work);
  h.view.networkCount = 5;
  EXPECT_FALSE(h.service.publish(h.work.command, h.view));
  h.view.networkCount = 1;
  h.view.networks[0].name.fill('x');
  EXPECT_FALSE(h.service.publish(h.work.command, h.view));
}
TEST(Connections, PairManualCheckAndExplicitUnpair) {
  Harness h;
  h.send(A::Private);
  h.result(S::PrivateOff);
  EXPECT_EQ(h.send(A::Unpair), CommandStatus::Unavailable);
  EXPECT_EQ(h.send(A::Pair), CommandStatus::Accepted);
  h.result(S::PairScan);
  EXPECT_EQ(h.send(A::Check), CommandStatus::Accepted);
  h.result(S::PairUnapproved);
  EXPECT_EQ(h.send(A::Check), CommandStatus::Accepted);
  ASSERT_TRUE(h.service.take(h.work));
  h.service.read(h.view);
  h.view.scene = S::PairConnected;
  h.view.paired = true;
  ASSERT_TRUE(h.service.publish(h.work.command, h.view));
  EXPECT_EQ(h.send(A::Unpair), CommandStatus::Unavailable);
  EXPECT_EQ(h.send(A::UnpairPrompt), CommandStatus::Accepted);
  EXPECT_EQ(h.send(A::Unpair), CommandStatus::Accepted);
  h.result(S::PrivateRepair);
}
TEST(Connections, RegionMustBelongToPublishedPage) {
  Harness h;
  h.send(A::Private);
  h.result(S::PrivateOff);
  h.send(A::Route);
  h.result(S::Relay);
  EXPECT_EQ(h.send(A::Region, 42), CommandStatus::Unavailable);
  h.send(A::Regions);
  ASSERT_TRUE(h.service.take(h.work));
  h.service.read(h.view);
  h.view.scene = S::RelayRegions;
  h.view.regionCount = 1;
  h.view.regions[0].id = 42;
  std::strcpy(h.view.regions[0].code.data(), "sea");
  ASSERT_TRUE(h.service.publish(h.work.command, h.view));
  EXPECT_EQ(h.send(A::Region, 41), CommandStatus::Unavailable);
  EXPECT_EQ(h.send(A::Region, 42), CommandStatus::Accepted);
}
TEST(Connections, BackDoesNotMutatePendingWorkerAndRetirementCancelsDelivery) {
  Harness h;
  h.send(A::Scan);
  EXPECT_EQ(h.send(A::Back), CommandStatus::Unavailable);
  h.service.read(h.view);
  h.service.retire(h.view.epoch);
  EXPECT_FALSE(h.service.take(h.work));
}
TEST(Connections, NetworkAdmissionOutcomesArePublishedWithoutInventingSuccess) {
  for (auto scene : {S::NetworkWait, S::NetworkRefused, S::NetworkRecover, S::PairNoWifi, S::PairFailed, S::PairExpired,
                     S::WifiFailed, S::WifiCaptive, S::WifiEmpty}) {
    Harness h;
    h.send(A::Scan);
    h.result(scene);
    h.service.read(h.view);
    EXPECT_EQ(h.view.scene, scene);
    EXPECT_FALSE(h.view.wifi);
    EXPECT_FALSE(h.view.paired);
  }
}
TEST(Connections, PublicRegionCacheRejectsCorruptionAndRoundTrips) {
  tailnet::RelayRegionCache cache;
  EXPECT_FALSE(cache.valid());
  uint16_t ids[2] = {1, 42};
  char codes[2][8] = {"sea", "lhr"};
  ASSERT_TRUE(cache.assign(ids, codes, 2));
  ids[0] = 0;
  codes[0][0] = 0;
  EXPECT_EQ(cache.copy(ids, codes, 1), 1u);
  EXPECT_EQ(ids[0], 1);
  EXPECT_STREQ(codes[0], "sea");
  cache.encoded[1] = 33;
  EXPECT_FALSE(cache.valid());
  cache.encoded[1] = 2;
  cache.encoded[12] = 1;
  cache.encoded[13] = 0;
  EXPECT_FALSE(cache.valid());
  cache.encoded[12] = 42;
  cache.encoded[21] = 1;
  EXPECT_FALSE(cache.valid());
}
TEST(Connections, SensitiveLogFormatsAreRejectedBeforeFormatting) {
  for (const char* format : {"Login URL: %s", "PASSWORD: %s", "auth_url=%s", "accessToken=%s", "Private key %s",
                             "WG pubkey=%02x", "peer key=%s"})
    EXPECT_TRUE(tailnetlog::sensitive(format));
  EXPECT_FALSE(tailnetlog::sensitive("Tailscale login needed"));
  EXPECT_FALSE(tailnetlog::sensitive("Network admission failed: %u"));
  for (const char* tag : {"ml_coord", "ml_wg_mgr", "ml_config_httpd", "microlink", "wg"})
    EXPECT_TRUE(tailnetlog::libraryData(tag));
  EXPECT_FALSE(tailnetlog::libraryData("tailnet"));
  EXPECT_FALSE(tailnetlog::libraryData("ADMISSION"));
}
TEST(Connections, PublicTunnelEventsDiscardPrivateFormatArguments) {
  EXPECT_EQ(tailnetlog::publicEvent("ml_derp", "DERP read error: %d"), 1u);
  EXPECT_EQ(tailnetlog::publicEvent("ml_derp", "DERP reconnect requested (was %s)"), 3u);
  EXPECT_EQ(tailnetlog::publicEvent("ml_wg_mgr", "Direct path to %s expired, reverting to DERP"), 6u);
  EXPECT_EQ(tailnetlog::publicEvent("ml_derp", "DERP handshake complete, connected"), 4u);
  EXPECT_EQ(tailnetlog::publicEvent("ml_coord", "server_url=%s userkey=%s"), 0u);
  EXPECT_EQ(tailnetlog::publicEvent("ml_derp", "Unknown response: %s"), 0u);
  EXPECT_TRUE(tailnetlog::libraryData("ml_derp"));
  EXPECT_TRUE(tailnetlog::sensitive("server_url=%s"));
}
TEST(Connections, HiddenNextAndPasswordRetryPreserveOnlyNetworkName) {
  Harness h;
  ASSERT_EQ(h.send(A::Hidden), CommandStatus::Accepted);
  std::strcpy(h.entry.name.data(), "Hidden");
  ASSERT_EQ(h.send(A::Name), CommandStatus::Accepted);
  ASSERT_EQ(h.send(A::Join), CommandStatus::Accepted);
  h.result(S::WifiFailed);
  ASSERT_EQ(h.send(A::EditPassword), CommandStatus::Accepted);
  h.service.read(h.view);
  EXPECT_STREQ(h.view.network.data(), "Hidden");
  EXPECT_EQ(h.view.scene, S::WifiPassword);
}
TEST(Connections, AdmissionWaitsForPaintOfCurrentEpochAndRevision) {
  Harness h;
  h.send(A::Scan);
  EXPECT_FALSE(h.service.ready());
  h.service.read(h.view);
  h.service.painted(h.view.epoch + 1, h.view.revision);
  EXPECT_FALSE(h.service.ready());
  h.service.painted(h.view.epoch, h.view.revision - 1);
  EXPECT_FALSE(h.service.ready());
  h.service.painted(h.view.epoch, h.view.revision);
  EXPECT_TRUE(h.service.ready());
  h.service.waiting();
  EXPECT_FALSE(h.service.ready());
  h.service.read(h.view);
  EXPECT_EQ(h.view.scene, S::NetworkWait);
  h.service.painted(h.view.epoch, h.view.revision);
  EXPECT_TRUE(h.service.ready());
}
TEST(Connections, NearestRegionIsAnExplicitAutomaticChoice) {
  Harness h;
  h.send(A::Private);
  h.result(S::PrivateOff);
  h.send(A::Route);
  h.result(S::Relay);
  h.send(A::Regions);
  h.result(S::RelayRegions);
  EXPECT_EQ(h.send(A::Region, 0), CommandStatus::Accepted);
  EXPECT_TRUE(h.service.take(h.work));
  EXPECT_EQ(h.work.command.choice, 0);
  EXPECT_EQ(h.work.scene, S::RelayRegions);
}
TEST(Connections, ForgetListShortcutReturnsToItsOriginWithoutJoining) {
  Harness h;
  h.scanned();
  h.view.networks[0].saved = true;
  // Publish a second scan with a real saved-network projection.
  h.send(A::Scan);
  ASSERT_TRUE(h.service.take(h.work));
  h.service.read(h.view);
  h.view.scene = S::WifiList;
  h.view.networks[0].saved = true;
  ASSERT_TRUE(h.service.publish(h.work.command, h.view));
  ASSERT_EQ(h.send(A::ForgetPrompt, 0), CommandStatus::Accepted);
  EXPECT_EQ(h.send(A::Back), CommandStatus::Accepted);
  h.service.read(h.view);
  EXPECT_EQ(h.view.scene, S::WifiList);
}
TEST(Connections, CachedViewResetClearsFieldsInPlace) {
  ConnectionView view;
  view.epoch = view.revision = 7;
  view.networks[0].name.fill('x');
  view.networks[0].saved = true;
  view.regions[0].id = 42;
  view.regions[0].code.fill('x');
  view.network.fill('x');
  view.link.fill('x');
  view.networkCount = view.regionCount = view.page = 4;
  view.fixedRegion = 42;
  view.route = ConnectionRoute::Fixed;
  view.more = view.wifi = view.paired = view.saved = true;
  view.clear();
  EXPECT_EQ(view.epoch, 0u);
  EXPECT_EQ(view.revision, 0u);
  EXPECT_EQ(view.route, ConnectionRoute::MatchLibrary);
  EXPECT_EQ(view.networkCount, 0);
  EXPECT_EQ(view.regionCount, 0);
  EXPECT_EQ(view.regions[0].id, 0);
  EXPECT_EQ(view.regions[0].code[0], 0);
  EXPECT_EQ(view.networks[0].name[0], 0);
  EXPECT_FALSE(view.networks[0].saved);
  EXPECT_EQ(view.network[0], 0);
  EXPECT_EQ(view.link[0], 0);
  EXPECT_FALSE(view.more || view.wifi || view.paired || view.saved);
}
}  // namespace
