#include <gtest/gtest.h>

#include "booksync/services/Recovery.h"
#include "booksync/services/StorageStatus.h"
using namespace booksync;
namespace {
struct Fixture {
  RecoveryLedger disk{};
  bool writable = true, readable = true, allowed = true;
  unsigned writes = 0, exports = 0;
  RecoveryPorts ports{this,
                      [](void* p, RecoveryLedger& out) {
                        auto& f = *static_cast<Fixture*>(p);
                        out = f.disk;
                        return f.readable;
                      },
                      [](void* p, const RecoveryLedger& value) {
                        auto& f = *static_cast<Fixture*>(p);
                        ++f.writes;
                        if (!f.writable) return false;
                        f.disk = value;
                        return true;
                      },
                      [](void* p, const RecoveryLedger&) {
                        auto& f = *static_cast<Fixture*>(p);
                        ++f.exports;
                        return f.writable;
                      },
                      [](void* p) { return static_cast<Fixture*>(p)->allowed; }};
  Recovery service{ports};
  void act(RecoveryAction action) {
    auto v = service.recoveryView();
    ASSERT_TRUE(service.submit({v.owner, v.revision, action}));
    service.work();
  }
};
}  // namespace
TEST(Recovery, CapturesOnceRetainsFiveAndDeletesWithoutRecapture) {
  Fixture f;
  for (unsigned i = 1; i <= 7; ++i) {
    Recovery boot(f.ports);
    ASSERT_TRUE(boot.boot(true, i, 4, true, false));
  }
  ASSERT_EQ(f.disk.reports[0].id, 7u);
  EXPECT_EQ(f.disk.reports[4].id, 3u);
  ASSERT_TRUE(f.service.boot(true, 7, 4, true, false));
  EXPECT_EQ(f.writes, 7u);
  f.service.open(RecoveryScene::ClearConfirm);
  f.act(RecoveryAction::Secondary);
  EXPECT_EQ(f.disk.reports[0].id, 6u);
  EXPECT_TRUE(f.service.boot(true, 7, 4, true, false));
  EXPECT_EQ(f.disk.reports[0].id, 6u);
}
TEST(Recovery, EpochRevisionDuplicateAndClosedViewRejectCommands) {
  Fixture f;
  ASSERT_TRUE(f.service.boot(false, 1, 0, false, false));
  auto old = f.service.open(RecoveryScene::Options);
  auto live = f.service.open(RecoveryScene::Summary);
  EXPECT_FALSE(f.service.submit({old.owner, old.revision, RecoveryAction::Primary}));
  ASSERT_TRUE(f.service.submit({live.owner, live.revision, RecoveryAction::Back}));
  EXPECT_FALSE(f.service.submit({live.owner, live.revision, RecoveryAction::Back}));
  f.service.work();
  EXPECT_FALSE(f.service.recoveryView().live);
  EXPECT_FALSE(f.service.submit({live.owner, live.revision, RecoveryAction::Primary}));
}
TEST(Recovery, ExportShowsProgressThenActualFailureAndRetryKeepsOriginal) {
  Fixture f;
  ASSERT_TRUE(f.service.boot(true, 1, 4, true, false));
  auto original = f.disk.reports[0].id;
  f.service.open(RecoveryScene::Options);
  f.act(RecoveryAction::Primary);
  f.act(RecoveryAction::Secondary);
  EXPECT_EQ(f.service.recoveryView().scene, RecoveryScene::ExportProgress);
  EXPECT_EQ(f.exports, 0u);
  f.writable = false;
  f.service.work();
  f.service.work();
  EXPECT_EQ(f.service.recoveryView().scene, RecoveryScene::ExportFailed);
  EXPECT_EQ(f.disk.reports[0].id, original);
  f.writable = true;
  f.act(RecoveryAction::Primary);
  f.service.work();
  f.service.work();
  EXPECT_EQ(f.service.recoveryView().scene, RecoveryScene::ExportDone);
}
TEST(Recovery, BasicSettingsRequireVerifierAndNeverWriteOrRemoveSecurity) {
  Fixture f;
  ASSERT_TRUE(f.service.boot(false, 1, 0, true, false));
  f.service.open(RecoveryScene::BasicConfirm);
  f.allowed = false;
  f.act(RecoveryAction::Primary);
  EXPECT_FALSE(f.service.basic());
  f.allowed = true;
  f.act(RecoveryAction::Primary);
  EXPECT_TRUE(f.service.basic());
  EXPECT_EQ(f.writes, 0u);
  Recovery next(f.ports);
  ASSERT_TRUE(next.boot(false, 2, 0, true, false));
  EXPECT_FALSE(next.basic());
}
TEST(Recovery, WelcomeNewsCheckpointFailureAndCorruptLedgerFailClosed) {
  Fixture f;
  ASSERT_TRUE(f.service.boot(false, 1, 0, false, true));
  EXPECT_FALSE(f.service.firstRunPending());
  EXPECT_TRUE(f.service.newsPending());
  f.service.open(RecoveryScene::FirstRun);
  f.writable = false;
  f.act(RecoveryAction::Primary);
  EXPECT_TRUE(f.service.recoveryView().live);
  f.writable = true;
  f.act(RecoveryAction::Primary);
  EXPECT_FALSE(f.service.firstRunPending());
  f.service.open(RecoveryScene::News);
  f.act(RecoveryAction::Primary);
  EXPECT_FALSE(f.service.newsPending());
  f.readable = false;
  Recovery failed(f.ports);
  EXPECT_FALSE(failed.boot(false, 2, 0, true, true));
  EXPECT_FALSE(failed.open(RecoveryScene::Options).live);
}
TEST(Recovery, BackDuringExportRetiresPendingWork) {
  Fixture f;
  ASSERT_TRUE(f.service.boot(false, 1, 0, true, false));
  f.service.open(RecoveryScene::Options);
  f.act(RecoveryAction::Primary);
  f.act(RecoveryAction::Secondary);
  f.service.retire(f.service.recoveryView().owner);
  f.service.work();
  EXPECT_EQ(f.exports, 0u);
}

#include <HalStorage.h>

#include "booksync/storage/RecoveryStore.h"
TEST(RecoveryStore, RoundTripRedactionRetentionDeleteAndSingleReader) {
  card = {};
  card.oneReader = true;
  storage::RecoveryStore store;
  RecoveryLedger value;
  ASSERT_TRUE(store.load(value));
  value.nextId = 7;
  for (unsigned i = 0; i < 5; ++i) value.reports[i] = {6 - i, 100 - i, 4};
  ASSERT_TRUE(store.save(value));
  ASSERT_TRUE(store.exportReports(value));
  const auto text = card.files.at("/BookSync/recovery/reports.txt");
  value.welcomed = true;
  ASSERT_TRUE(store.save(value));
  EXPECT_EQ(card.files.at("/BookSync/recovery/reports.txt"), text);
  EXPECT_NE(text.find("Report 6;"), std::string::npos);
  EXPECT_EQ(text.find("password"), std::string::npos);
  RecoveryLedger read;
  ASSERT_TRUE(store.load(read));
  EXPECT_EQ(read.reports[4].id, 2u);
  read.reports[4] = {};
  ASSERT_TRUE(store.save(read));
  EXPECT_FALSE(Storage.exists("/BookSync/recovery/reports.txt"));
  EXPECT_LE(card.maxReaders, 1);
  EXPECT_EQ(card.handles, 0);
}
TEST(RecoveryStore, EveryPublicationCutKeepsCompleteLedgerOrExplicitlyUnavailable) {
  card = {};
  storage::RecoveryStore store;
  RecoveryLedger base;
  base.nextId = 2;
  base.reports[0] = {1, 10, 4};
  ASSERT_TRUE(store.save(base));
  const auto stable = card.disk;
  auto next = base;
  next.reports[0] = {2, 11, 4};
  next.nextId = 3;
  card.events.clear();
  ASSERT_TRUE(store.save(next));
  const auto count = card.events.size();
  for (size_t cut = 0; cut < count; ++cut)
    for (bool eager : {false, true}) {
      card = {};
      card.files = card.disk = stable;
      card.eager = eager;
      card.stop = int(cut);
      try {
        store.save(next);
      } catch (const PowerCut&) {
      }
      card.restart();
      RecoveryLedger read;
      if (store.load(read)) EXPECT_TRUE(read.reports[0].id == 1 || read.reports[0].id == 2) << cut;
    }
}
TEST(RecoveryStore, CorruptCurrentNeverResurrectsBackupAndFullCardKeepsOriginal) {
  card = {};
  storage::RecoveryStore store;
  RecoveryLedger base;
  base.nextId = 2;
  base.reports[0] = {1, 10, 4};
  ASSERT_TRUE(store.save(base));
  card.files["/.booksync/recovery.v2.bak"] = card.files["/.booksync/recovery.v2"];
  card.files["/.booksync/recovery.v2"][5] ^= 1;
  RecoveryLedger out;
  EXPECT_FALSE(store.load(out));
  card.files = card.disk;
  card.full = true;
  auto next = base;
  next.welcomed = true;
  EXPECT_FALSE(store.save(next));
  card.full = false;
  ASSERT_TRUE(store.load(out));
  EXPECT_FALSE(out.welcomed);
  EXPECT_EQ(out.reports[0].id, 1u);
}

TEST(Recovery, BackFromOptionalWelcomeDoesNotReopenThisBoot) {
  Fixture f;
  ASSERT_TRUE(f.service.boot(false, 1, 0, true, false));
  EXPECT_TRUE(f.service.firstRunPending());
  f.service.open(RecoveryScene::FirstRun);
  f.writable = false;
  f.act(RecoveryAction::Back);
  EXPECT_FALSE(f.service.recoveryView().live);
  EXPECT_FALSE(f.service.firstRunPending());
  EXPECT_FALSE(f.service.open(RecoveryScene::ExportDone).live);
}

TEST(RecoveryStore, DeletePowerCutsReconcileStaleExportsBeforeReportingReady) {
  card = {};
  storage::RecoveryStore store;
  RecoveryLedger old;
  old.nextId = 2;
  old.reports[0] = {1, 10, 4};
  ASSERT_TRUE(store.save(old));
  ASSERT_TRUE(store.exportReports(old));
  const auto stable = card.disk;
  auto cleared = old;
  cleared.reports[0] = {};
  card.events.clear();
  ASSERT_TRUE(store.save(cleared));
  const size_t operations = card.events.size();
  for (size_t cut = 0; cut < operations; ++cut)
    for (bool eager : {false, true}) {
      card = {};
      card.files = card.disk = stable;
      card.eager = eager;
      card.stop = int(cut);
      try {
        store.save(cleared);
      } catch (const PowerCut&) {
      }
      card.restart();
      RecoveryLedger current;
      if (store.load(current) && !current.reports[0].id) {
        EXPECT_FALSE(Storage.exists("/BookSync/recovery/reports.txt")) << cut;
        EXPECT_FALSE(Storage.exists("/BookSync/recovery/reports.txt.bak")) << cut;
        EXPECT_FALSE(Storage.exists("/BookSync/recovery/reports.txt.tmp")) << cut;
      }
    }
}

TEST(Recovery, ProgressBackCancelsBeforeAnyExport) {
  Fixture f;
  ASSERT_TRUE(f.service.boot(false, 1, 0, true, false));
  f.service.open(RecoveryScene::Options);
  f.act(RecoveryAction::Primary);
  f.act(RecoveryAction::Secondary);
  EXPECT_EQ(f.service.recoveryView().scene, RecoveryScene::ExportProgress);
  f.act(RecoveryAction::Back);
  f.service.work();
  EXPECT_EQ(f.exports, 0u);
  EXPECT_EQ(f.service.recoveryView().scene, RecoveryScene::Options);
}

TEST(Recovery, FreshSetupDoesNotBecomeUpgradeNewsAtNextNormalBoot) {
  Fixture f;
  ASSERT_TRUE(f.service.boot(false, 1, 0, true, false));
  f.service.open(RecoveryScene::FirstRun);
  f.act(RecoveryAction::Back);
  Recovery next(f.ports);
  ASSERT_TRUE(next.boot(false, 2, 0, true, true));
  EXPECT_FALSE(next.firstRunPending());
  EXPECT_FALSE(next.newsPending());
}

TEST(Recovery, OptionsBackReturnsToItsSummaryOrBasicOrigin) {
  Fixture f;
  ASSERT_TRUE(f.service.boot(true, 1, 4, true, false));
  f.service.open(RecoveryScene::Summary);
  f.act(RecoveryAction::Secondary);
  f.act(RecoveryAction::Back);
  EXPECT_EQ(f.service.recoveryView().scene, RecoveryScene::Summary);
  f.service.open(RecoveryScene::BasicConfirm);
  f.act(RecoveryAction::Primary);
  f.act(RecoveryAction::Secondary);
  f.act(RecoveryAction::Secondary);
  EXPECT_EQ(f.service.recoveryView().scene, RecoveryScene::BasicActive);
}

TEST(RecoveryStore, ExportUsesSoftwareCapturedWithEachRestart) {
  card = {};
  storage::RecoveryStore store;
  RecoveryLedger value;
  value.nextId = 3;
  value.reports[0] = {2, 12, 4, 0, 12, 1, 0x1234abcd};
  value.reports[1] = {1, 11, 4, 0, 12, 0, 0x9876fedc};
  ASSERT_TRUE(store.save(value));
  RecoveryLedger loaded;
  ASSERT_TRUE(store.load(loaded));
  ASSERT_TRUE(store.exportReports(loaded));
  const auto& text = card.files.at("/BookSync/recovery/reports.txt");
  EXPECT_NE(text.find("Firmware 0.12.1; source 1234abcd"), std::string::npos);
  EXPECT_NE(text.find("Firmware 0.12.0; source 9876fedc"), std::string::npos);
}

TEST(RecoveryStore, PrototypeOrUnknownLedgerIsPreservedRatherThanFreshlyReplaced) {
  card = {};
  card.files["/.booksync/recovery.v1"] = card.disk["/.booksync/recovery.v1"] = "old prototype evidence";
  storage::RecoveryStore store;
  RecoveryLedger value;
  EXPECT_FALSE(store.load(value));
  EXPECT_FALSE(store.save(value));
  EXPECT_EQ(card.files.at("/.booksync/recovery.v1"), "old prototype evidence");
  EXPECT_FALSE(Storage.exists("/.booksync/recovery.v2"));
}

TEST(RecoveryStorage, CardAndFreeSpaceDoNotConfuseUnavailableWithFull) {
  const auto ready = projectStorageStatus(StorageCard::Ready, 1024, 256);
  EXPECT_EQ(ready.card, StorageCard::Ready);
  EXPECT_TRUE(ready.spaceKnown);
  EXPECT_EQ(ready.freeBytes, 768u);
  EXPECT_EQ(ready.totalBytes, 1024u);
  const auto empty = projectStorageStatus(StorageCard::Ready, 1024, 0);
  EXPECT_TRUE(empty.spaceKnown);
  EXPECT_EQ(empty.freeBytes, 1024u);
  EXPECT_FALSE(projectStorageStatus(StorageCard::Ready, 1024, UINT64_MAX).spaceKnown);
  EXPECT_TRUE(projectStorageStatus(StorageCard::Ready, 1024, 1024).spaceKnown);
  EXPECT_EQ(projectStorageStatus(StorageCard::Ready, 1024, 1024).freeBytes, 0u);
  EXPECT_FALSE(projectStorageStatus(StorageCard::Ready, 0, 0).spaceKnown);
  EXPECT_FALSE(projectStorageStatus(StorageCard::Ready, 1024, 1025).spaceKnown);
  for (auto card : {StorageCard::Missing, StorageCard::Unknown}) {
    const auto absent = projectStorageStatus(card, 1024, 256);
    EXPECT_EQ(absent.card, card);
    EXPECT_FALSE(absent.spaceKnown);
    EXPECT_EQ(absent.freeBytes, 0u);
    EXPECT_EQ(absent.totalBytes, card == StorageCard::Missing ? 0u : 1024u);
  }
}

TEST(RecoveryStorage, AttentionIncludesMissingUnknownAndTenPercentFreeWithoutOverflow) {
  EXPECT_TRUE(projectStorageStatus(StorageCard::Missing, 0, 0).needsAttention);
  EXPECT_TRUE(projectStorageStatus(StorageCard::Unknown, 0, 0).needsAttention);
  EXPECT_TRUE(projectStorageStatus(StorageCard::Ready, 0, 0).needsAttention);
  EXPECT_TRUE(projectStorageStatus(StorageCard::Ready, 1000, 1000).needsAttention);
  EXPECT_TRUE(projectStorageStatus(StorageCard::Ready, 1000, 900).needsAttention);
  EXPECT_FALSE(projectStorageStatus(StorageCard::Ready, 1000, 899).needsAttention);
  EXPECT_FALSE(projectStorageStatus(StorageCard::Ready, 1000, 0).needsAttention);
  EXPECT_FALSE(projectStorageStatus(StorageCard::Ready, UINT64_MAX, 0).needsAttention);
  EXPECT_TRUE(projectStorageStatus(StorageCard::Ready, UINT64_MAX, UINT64_MAX - 1).needsAttention);
}

TEST(RecoveryStorage, KeepsKnownTotalWhenFreeSpaceIsUnavailable) {
  for (auto card : {StorageCard::Ready, StorageCard::Unknown}) {
    const auto status = projectStorageStatus(card, 59600000000ull, UINT64_MAX);
    EXPECT_EQ(status.totalBytes, 59600000000ull);
    EXPECT_FALSE(status.spaceKnown);
    EXPECT_TRUE(status.needsAttention);
    EXPECT_EQ(status.freeBytes, 0u);
  }
  EXPECT_EQ(projectStorageStatus(StorageCard::Missing, 59600000000ull, 0).totalBytes, 0u);
}
