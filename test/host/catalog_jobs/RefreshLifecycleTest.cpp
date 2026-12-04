// SPDX-License-Identifier: GPL-3.0-or-later
#include <gtest/gtest.h>

#include <cstdio>
#include <cstring>

#include "booksync/services/RefreshProgress.h"
#include "booksync/storage/ProjectionStore.h"
#include "booksync/storage/RefreshControl.h"
using namespace booksync;
using namespace booksync::storage;
namespace {
constexpr ScopeView Scope{"fixture-server", "fixture-account"};
class RefreshLifecycle : public testing::Test {
 protected:
  void SetUp() override {
    card = {};
    RefreshControl::guardBoot = false;
    RefreshControl::resumedBoot = false;
    RefreshControl::bootBlocked = false;
  }
  static void row(unsigned n, CatalogRow& row, IndexRecord& index) {
    row = {};
    index = {};
    snprintf(row.alias.data(), row.alias.size(), "%u", n);
    snprintf(row.title.data(), row.title.size(), "Book %u", n);
    snprintf(row.authors[0].data(), row.authors[0].size(), "Distinct author %u", n);
    row.authorCount = 1;
    index.title = row.title;
  }
};
TEST_F(RefreshLifecycle, OneDurableWarmRestartThenPreparingBeforeMemoryPause) {
  ASSERT_TRUE(RefreshControl::request());
  RefreshPreparation first;
  first.begin(RefreshControl::prepareRestart(), 100);
  EXPECT_EQ(first.tick(10000), RefreshPreparation::Action::Wait);
  first.painted();
  EXPECT_EQ(first.tick(849), RefreshPreparation::Action::Wait);
  EXPECT_EQ(first.tick(850), RefreshPreparation::Action::Restart);
  card.restart();
  ASSERT_TRUE(RefreshControl::boot(false));
  EXPECT_TRUE(RefreshControl::resumedBoot);
  EXPECT_FALSE(RefreshControl::flags() & RefreshControl::Pending);
  RefreshPreparation second;
  second.begin(RefreshControl::prepareRestart(), 0xfffffff0);
  second.painted();
  EXPECT_EQ(second.tick(500), RefreshPreparation::Action::Wait);
  EXPECT_EQ(second.tick(800), RefreshPreparation::Action::Pause);
  card.restart();
  ASSERT_TRUE(RefreshControl::boot(false));
  EXPECT_FALSE(RefreshControl::prepareRestart());
  ASSERT_TRUE(RefreshControl::cancel());
  EXPECT_FALSE(RefreshControl::flags() & RefreshControl::Pending);
}
TEST_F(RefreshLifecycle, MarkerFailureAndPreparationCancellationNeverRestart) {
  ASSERT_TRUE(RefreshControl::request());
  card.readOnly = true;
  EXPECT_FALSE(RefreshControl::prepareRestart());
  card.readOnly = false;
  ASSERT_TRUE(RefreshControl::prepareRestart());
  ASSERT_TRUE(RefreshControl::cancel());
  card.restart();
  ASSERT_TRUE(RefreshControl::boot(false));
  EXPECT_FALSE(RefreshControl::resumedBoot);
}
TEST_F(RefreshLifecycle, Row7600ResumesWithoutReplacingPublishedGenerationOrRewritingPrefix) {
  card.recordEvents = false;
  static CatalogRow data;
  IndexRecord index;
  {
    ProjectionStore store(7, 1, Scope);
    ASSERT_TRUE(store.begin());
    row(1, data, index);
    ASSERT_TRUE(store.append(data, index));
    ASSERT_TRUE(store.commit());
    ASSERT_TRUE(store.begin());
    CatalogCheckpoint cp;
    for (unsigned n = 1; n <= 7600; ++n) {
      row(n, data, index);
      ASSERT_TRUE(store.append(data, index));
    }
    cp.rows = 7600;
    cp.lastId = 7600;
    cp.total = 10020;
    std::strcpy(cp.cursor.data(), "7600");
    ASSERT_TRUE(store.checkpoint(cp));
    // An interrupted tail may contain partial/new rows beyond the durable page.
    for (unsigned n = 7601; n <= 7701; ++n) {
      row(n, data, index);
      ASSERT_TRUE(store.append(data, index));
    }
    EXPECT_EQ(store.index().count(), 1u);
  }
  card.restart();
  card.recordEvents = false;
  ProjectionStore resumed(8, 2, Scope);
  CatalogCheckpoint cp;
  const auto written = card.bytesWritten;
  ASSERT_TRUE(resumed.beginResume(cp, data));
  EXPECT_EQ(card.bytesWritten, written);  // Resume does not replay/write the old prefix.
  EXPECT_EQ(cp.rows, 7600u);
  EXPECT_STREQ(cp.cursor.data(), "7600");
  EXPECT_EQ(resumed.index().count(), 1u);
  for (unsigned n = 7601; n <= 10020; ++n) {
    row(n, data, index);
    ASSERT_TRUE(resumed.append(data, index));
  }
  cp.rows = 10020;
  cp.lastId = 10020;
  cp.complete = true;
  cp.cursor.fill(0);
  ASSERT_TRUE(resumed.checkpoint(cp));
  ASSERT_TRUE(resumed.commit());
  EXPECT_EQ(resumed.index().count(), 10020u);
  ASSERT_TRUE(resumed.read({resumed.index().provenance(), 10019}, data));
  EXPECT_STREQ(data.authors[0].data(), "Distinct author 10020");
  ASSERT_TRUE(resumed.retireStage());
}
TEST_F(RefreshLifecycle, QuarantineIsDurableBeforeAnyCheckpointOrActiveDecode) {
  static CatalogRow data;
  IndexRecord index;
  ProjectionStore store(7, 1, Scope);
  ASSERT_TRUE(store.begin());
  row(1, data, index);
  ASSERT_TRUE(store.append(data, index));
  ASSERT_TRUE(store.commit());
  ASSERT_TRUE(store.begin());
  row(2, data, index);
  ASSERT_TRUE(store.append(data, index));
  CatalogCheckpoint cp;
  cp.rows = 1;
  ASSERT_TRUE(store.checkpoint(cp));
  store.cancel();
  ASSERT_TRUE(RefreshControl::change(RefreshControl::Worker | RefreshControl::Decode));
  card.restart();
  ASSERT_TRUE(RefreshControl::boot(true));
  // Corrupt actual physical files. Bypass must not decode even their magic.
  for (auto& f : card.files)
    if (f.first.find("catalog-") != f.first.npos) f.second = "poison";
  card.disk = card.files;
  ProjectionStore blocked(8, 2, Scope);
  ASSERT_TRUE(blocked.recover());
  EXPECT_FALSE(blocked.index().ready());
  EXPECT_FALSE(blocked.beginResume(cp, data));
  // A new process sees the same bypass, not an in-memory-only quarantine.
  card.restart();
  ASSERT_TRUE(RefreshControl::boot(false));
  ProjectionStore again(9, 3, Scope);
  ASSERT_TRUE(again.recover());
  EXPECT_FALSE(again.index().ready());
  // Start over retires pointers under bypass before authorizing any decode.
  ASSERT_TRUE(again.discardStage(true));
  ASSERT_TRUE(RefreshControl::change(0, RefreshControl::Quarantine | RefreshControl::Active));
  ASSERT_TRUE(again.beginResume(cp, data));
  EXPECT_EQ(cp.rows, 0u);
}
TEST_F(RefreshLifecycle, FailedCheckpointHeadRetainsEarlierDurablePage) {
  static CatalogRow data;
  IndexRecord index;
  ProjectionStore store(7, 1, Scope);
  CatalogCheckpoint cp;
  ASSERT_TRUE(store.beginResume(cp, data));
  for (unsigned n = 1; n <= 200; ++n) {
    row(n, data, index);
    ASSERT_TRUE(store.append(data, index));
  }
  cp.rows = 200;
  cp.lastId = 200;
  strcpy(cp.cursor.data(), "200");
  ASSERT_TRUE(store.checkpoint(cp));
  for (unsigned n = 201; n <= 400; ++n) {
    row(n, data, index);
    ASSERT_TRUE(store.append(data, index));
  }
  cp.rows = 400;
  cp.lastId = 400;
  strcpy(cp.cursor.data(), "400");
  card.readOnly = true;
  EXPECT_FALSE(store.checkpoint(cp));
  card.readOnly = false;
  store.cancel();
  card.restart();
  ProjectionStore resumed(8, 2, Scope);
  ASSERT_TRUE(resumed.beginResume(cp, data));
  EXPECT_EQ(cp.rows, 200u);
}
TEST_F(RefreshLifecycle, ForeignStageCannotDonateCursorAndStageBypassKeepsCompleteCatalog) {
  static CatalogRow data;
  IndexRecord index;
  ProjectionStore store(7, 1, Scope);
  ASSERT_TRUE(store.begin());
  row(1, data, index);
  ASSERT_TRUE(store.append(data, index));
  ASSERT_TRUE(store.commit());
  CatalogCheckpoint cp;
  ASSERT_TRUE(store.beginResume(cp, data));
  row(2, data, index);
  ASSERT_TRUE(store.append(data, index));
  cp.rows = 1;
  ASSERT_TRUE(store.checkpoint(cp));
  store.cancel();
  ASSERT_TRUE(RefreshControl::quarantine(false));
  ProjectionStore published(8, 2, Scope);
  ASSERT_TRUE(published.recover());
  EXPECT_EQ(published.index().count(), 1u);
  EXPECT_FALSE(published.beginResume(cp, data));
  ASSERT_TRUE(published.discardStage());
  ASSERT_TRUE(RefreshControl::change(0, RefreshControl::Quarantine));
  ProjectionStore other(9, 3, {"fixture-server", "other-account"});
  ASSERT_TRUE(other.beginResume(cp, data));
  EXPECT_EQ(cp.rows, 0u);
}
TEST_F(RefreshLifecycle, StartOverOfValidStageDoesNotRearmTheSpentRestart) {
  ASSERT_TRUE(RefreshControl::request());
  ASSERT_TRUE(RefreshControl::prepareRestart());
  card.restart();
  ASSERT_TRUE(RefreshControl::boot(false));
  ASSERT_TRUE(RefreshControl::request(true));
  EXPECT_FALSE(RefreshControl::prepareRestart());
}
TEST_F(RefreshLifecycle, ForeignCheckpointCopiedIntoSamePathIsQuarantined) {
  static CatalogRow data;
  IndexRecord index;
  CatalogCheckpoint cp;
  ProjectionStore owned(7, 1, Scope);
  ASSERT_TRUE(owned.begin());
  row(1, data, index);
  ASSERT_TRUE(owned.append(data, index));
  ASSERT_TRUE(owned.commit());
  ASSERT_TRUE(owned.beginResume(cp, data));
  row(2, data, index);
  ASSERT_TRUE(owned.append(data, index));
  cp.rows = 1;
  ASSERT_TRUE(owned.checkpoint(cp));
  owned.cancel();
  std::string ownedPath;
  for (const auto& file : card.files)
    if ((file.first.size() >= 6 && file.first.compare(file.first.size() - 6, 6, ".stage") == 0)) ownedPath = file.first;
  ASSERT_FALSE(ownedPath.empty());
  ProjectionStore foreign(8, 2, {"fixture-server", "other-account"});
  ASSERT_TRUE(foreign.beginResume(cp, data));
  row(3, data, index);
  ASSERT_TRUE(foreign.append(data, index));
  cp.rows = 1;
  strcpy(cp.cursor.data(), "foreign-cursor");
  ASSERT_TRUE(foreign.checkpoint(cp));
  foreign.cancel();
  for (const auto& file : card.files)
    if ((file.first.size() >= 6 && file.first.compare(file.first.size() - 6, 6, ".stage") == 0) &&
        file.first != ownedPath) {
      card.files[ownedPath] = file.second;
      break;
    }
  card.disk = card.files;
  card.restart();
  ProjectionStore resumed(9, 3, Scope);
  EXPECT_FALSE(resumed.beginResume(cp, data));
  EXPECT_TRUE(RefreshControl::flags() & RefreshControl::Quarantine);
  ASSERT_TRUE(resumed.recover());
  EXPECT_EQ(resumed.index().count(), 1u);
}
TEST_F(RefreshLifecycle, EveryCheckpointPowerCutSelectsOnlyDurableOldOrNewPage) {
  static CatalogRow data;
  IndexRecord index;
  CatalogCheckpoint cp;
  {
    ProjectionStore initial(7, 1, Scope);
    ASSERT_TRUE(initial.beginResume(cp, data));
    row(1, data, index);
    ASSERT_TRUE(initial.append(data, index));
    cp.rows = 1;
    cp.lastId = 1;
    strcpy(cp.cursor.data(), "1");
    ASSERT_TRUE(initial.checkpoint(cp));
  }
  const auto stable = card.disk;
  size_t checkpointEvents = 0;
  auto attempt = [&]() {
    ProjectionStore writer(8, 2, Scope);
    ASSERT_TRUE(writer.beginResume(cp, data));
    row(2, data, index);
    ASSERT_TRUE(writer.append(data, index));
    cp.rows = 2;
    cp.lastId = 2;
    strcpy(cp.cursor.data(), "2");
    writer.checkpoint(cp);
    checkpointEvents = card.events.size();
    card.stop = -1;  // Cleanup is not a power-cut publication point.
  };
  card.events.clear();
  attempt();
  const auto cuts = checkpointEvents;
  for (size_t cut = 0; cut < cuts; ++cut) {
    card = {};
    card.disk = stable;
    card.files = stable;
    card.stop = int(cut);
    try {
      attempt();
    } catch (const PowerCut&) {
    }
    card.restart();
    ProjectionStore reader(9, 3, Scope);
    ASSERT_TRUE(reader.beginResume(cp, data)) << cut;
    EXPECT_TRUE(cp.rows == 1 || cp.rows == 2) << cut;
    EXPECT_STREQ(cp.cursor.data(), cp.rows == 1 ? "1" : "2");
  }
}
TEST_F(RefreshLifecycle, FailedBootBypassPublicationCannotDecodeAfterStorageRecovers) {
  ASSERT_TRUE(RefreshControl::change(RefreshControl::Decode | RefreshControl::Worker));
  card.restart();
  card.readOnly = true;
  EXPECT_FALSE(RefreshControl::boot(true));
  card.readOnly = false;
  uint32_t flags = 0;
  EXPECT_FALSE(RefreshControl::load(flags));
  EXPECT_TRUE(flags & RefreshControl::Active);
  ProjectionStore held(7, 1, Scope);
  EXPECT_FALSE(held.recover());
  ASSERT_TRUE(RefreshControl::request(true));
  EXPECT_TRUE(RefreshControl::flags() & RefreshControl::Active);
  EXPECT_FALSE(RefreshControl::bootBlocked);
}
TEST_F(RefreshLifecycle, ActiveQuarantineCannotBeClearedByAnotherAccount) {
  ProjectionStore owned(7, 1, Scope), foreign(8, 2, {"fixture-server", "other-account"});
  ASSERT_TRUE(RefreshControl::enterDecode(owned.cacheNamespace()));
  card.restart();
  ASSERT_TRUE(RefreshControl::boot(true));
  EXPECT_FALSE(RefreshControl::mayRepair(foreign.cacheNamespace(), 0));
  EXPECT_TRUE(RefreshControl::mayRepair(owned.cacheNamespace(), 0));
  card.restart();
  ASSERT_TRUE(RefreshControl::boot(false));
  EXPECT_FALSE(RefreshControl::mayRepair(foreign.cacheNamespace(), 0));
}
TEST_F(RefreshLifecycle, OrdinaryInterruptedExplicitRefreshReturnsToProgressAtBoot) {
  ASSERT_TRUE(RefreshControl::request());
  ASSERT_TRUE(RefreshControl::change(RefreshControl::Worker));
  card.restart();
  ASSERT_TRUE(RefreshControl::boot(false));
  EXPECT_TRUE(RefreshControl::resumedBoot);
  EXPECT_FALSE(RefreshControl::flags() & RefreshControl::Quarantine);
  EXPECT_TRUE(RefreshControl::prepareRestart());
}
TEST(RefreshProgress, RealSamplesIdleClockWrapAndResumeNeverRegressPercent) {
  RefreshProgress p;
  p.sample(RefreshStep::Inventory, 200, 10020, 2, 1000);
  p.sample(RefreshStep::Inventory, 400, 10020, 4, 3000);
  const auto eta = p.read().etaSeconds;
  EXPECT_GT(eta, 0u);
  p.sample(RefreshStep::Inventory, 400, 10020, 3, 50000);
  EXPECT_EQ(p.read().etaSeconds, eta);
  EXPECT_EQ(p.read().percent, 4);
  p.seed(76);
  p.sample(RefreshStep::Metadata, 100, 10020, 2, 51000);
  EXPECT_EQ(p.read().percent, 76);
  EXPECT_EQ(p.read().etaSeconds, 0u);
  p.sample(RefreshStep::Metadata, 200, 10020, 3, 53000);
  EXPECT_GT(p.read().etaSeconds, 0u);
  p.sample(RefreshStep::Complete, 10020, 10020, 100, 54000, false);
  EXPECT_EQ(p.read().percent, 100);
  EXPECT_EQ(p.read().done, 10020u);
  EXPECT_FALSE(p.read().running);
}
TEST(RefreshProgress, EtaSmoothsBurstsAndSaturatesInsteadOfOverflowing) {
  RefreshProgress p;
  p.sample(RefreshStep::Inventory, 200, 10020, 2, 1000);
  p.sample(RefreshStep::Inventory, 400, 10020, 4, 3000);
  const auto first = p.read().etaSeconds;
  p.sample(RefreshStep::Inventory, 600, 10020, 5, 7000);
  const auto slower = p.read().etaSeconds;
  EXPECT_GT(slower, first);
  EXPECT_LE(slower, first + std::max(1u, first / 10));
  p.sample(RefreshStep::Inventory, 1200, 10020, 12, 9000);
  EXPECT_LT(p.read().etaSeconds, slower);
  p.reset();
  p.sample(RefreshStep::Inventory, 0, 20000, 0, 0);
  p.sample(RefreshStep::Inventory, 1, 20000, 0, UINT32_MAX);
  EXPECT_EQ(p.read().etaSeconds, UINT32_MAX);
}

}  // namespace
