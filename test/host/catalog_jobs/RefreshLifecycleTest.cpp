// SPDX-License-Identifier: GPL-3.0-or-later
#include <gtest/gtest.h>

#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>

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
TEST_F(RefreshLifecycle, SerializedFeedsShareCheckpointScratchWithoutSharingDurableState) {
  ProjectionCheckpointScratch scratch;
  ProjectionStore metadata(7, 1, Scope, {}, &scratch);
  ProjectionStore inventory(7, 1, Scope, "inventory-v1", &scratch);
  static CatalogRow data;
  IndexRecord index;
  CatalogCheckpoint cp;
  ASSERT_TRUE(metadata.begin());
  row(1, data, index);
  ASSERT_TRUE(metadata.append(data, index));
  cp.rows = 1;
  cp.lastId = 1;
  strcpy(cp.cursor.data(), "metadata-page");
  ASSERT_TRUE(metadata.checkpoint(cp));
  ASSERT_TRUE(inventory.begin());
  row(2, data, index);
  ASSERT_TRUE(inventory.append(data, index));
  cp.lastId = 2;
  strcpy(cp.cursor.data(), "inventory-page");
  ASSERT_TRUE(inventory.checkpoint(cp));
  metadata.cancel();
  inventory.cancel();
  scratch.bytes.fill(0xa5);
  ASSERT_TRUE(metadata.beginResume(cp, data));
  EXPECT_EQ(cp.lastId, 1u);
  EXPECT_STREQ(cp.cursor.data(), "metadata-page");
  ASSERT_TRUE(inventory.beginResume(cp, data));
  EXPECT_EQ(cp.lastId, 2u);
  EXPECT_STREQ(cp.cursor.data(), "inventory-page");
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
TEST_F(RefreshLifecycle, TenThousandRowCheckpointUsesBlockReadsAndReportsCancelableProgress) {
  card.recordEvents = false;
  static CatalogRow data;
  IndexRecord index;
  CatalogCheckpoint cp;
  {
    ProjectionStore writer(7, 1, Scope);
    ASSERT_TRUE(writer.begin());
    for (unsigned n = 1; n <= 10020; ++n) {
      row(n, data, index);
      ASSERT_TRUE(writer.append(data, index));
    }
    cp.rows = cp.total = cp.lastId = 10020;
    ASSERT_TRUE(writer.checkpoint(cp));
  }
  struct Progress {
    unsigned last = 0, calls = 0, stop = UINT32_MAX;
    static bool sample(void* raw, uint32_t done, uint32_t total) {
      auto& self = *static_cast<Progress*>(raw);
      EXPECT_LE(done, total);
      EXPECT_GE(done, self.last);
      self.last = done;
      ++self.calls;
      return done < self.stop;
    }
  } progress;
  const auto writes = card.bytesWritten;
  const auto reads = card.readCalls;
  {
    ProjectionStore reader(8, 2, Scope);
    ASSERT_TRUE(reader.beginResume(cp, data, {&progress, Progress::sample}));
    EXPECT_EQ(progress.last, 10020u);
    EXPECT_GE(progress.calls, 10020u);
    // Two bounded index walks plus one block read for each small fixture row;
    // the former field-by-field decoder takes hundreds of thousands of reads.
    EXPECT_LT(card.readCalls - reads, 40000u);
    EXPECT_EQ(card.bytesWritten, writes);
  }
  progress = {};
  progress.stop = 64;
  {
    ProjectionStore reader(9, 3, Scope);
    EXPECT_FALSE(reader.beginResume(cp, data, {&progress, Progress::sample}));
    EXPECT_EQ(progress.last, 64u);
    EXPECT_FALSE(RefreshControl::flags() & RefreshControl::Quarantine);
  }
  EXPECT_EQ(card.handles, 0);
  EXPECT_EQ(card.bytesWritten, writes);
  // Cancel retains the saved prefix intact for the next admitted attempt.
  ProjectionStore next(10, 4, Scope);
  ASSERT_TRUE(next.beginResume(cp, data));
  EXPECT_EQ(cp.rows, 10020u);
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
TEST_F(RefreshLifecycle, WorkerPrefetchKeepsLogicalExtentsAndReducesFieldReads) {
  static CatalogRow data;
  IndexRecord index;
  ProjectionCheckpointScratch scratch;
  ProjectionStore store(7, 1, Scope, {}, &scratch);
  ASSERT_TRUE(store.begin());
  for (unsigned n = 1; n <= 3; ++n) {
    row(n, data, index);
    // Span multiple prefetch blocks, including a short final read.
    data.files[0].destination.fill('x');
    data.files[0].destination.back() = 0;
    data.fileCount = 1;
    data.authorCount = data.authors.size();
    for (auto& author : data.authors) {
      author.fill('a');
      author.back() = 0;
    }
    ASSERT_TRUE(store.append(data, index));
  }
  ASSERT_TRUE(store.commit());
  const auto provenance = store.index().provenance();
  storage::IndexReference extent;
  ASSERT_TRUE(store.index().reference({provenance, 1}, extent));
  ASSERT_GT(extent.bytes, 1024u);
  auto reads = []() { return std::count(card.events.begin(), card.events.end(), "read"); };
  const auto before = reads();
  ASSERT_TRUE(store.read({provenance, 1}, data));
  ASSERT_TRUE(store.index().read({provenance, 1}, index));
  const auto unbuffered = reads() - before;
  const auto cardBytes = card.files;
  store.retainReads();
  const auto start = reads();
  ASSERT_TRUE(store.read({provenance, 1}, data));
  ASSERT_TRUE(store.index().read({provenance, 1}, index));
  const auto buffered = reads() - start;
  EXPECT_LT(buffered * 3, unbuffered);
  EXPECT_STREQ(data.alias.data(), "2");
  EXPECT_STREQ(index.title.data(), "Book 2");
  ASSERT_TRUE(store.read({provenance, 2}, data));
  EXPECT_STREQ(data.alias.data(), "3");
  EXPECT_EQ(card.files, cardBytes);
  // Failed repositioning must reject the row and retire the cached payload.
  const auto probeStart = card.events.size();
  ASSERT_TRUE(store.read({provenance, 0}, data));
  const auto seek = std::find(card.events.begin() + probeStart, card.events.end(), "seek");
  ASSERT_NE(seek, card.events.end());
  const auto seekOffset = size_t(seek - card.events.begin()) - probeStart;
  card.fail = int(card.events.size() + seekOffset);
  EXPECT_FALSE(store.read({provenance, 0}, data));
  ASSERT_EQ(card.events[size_t(card.fail)], "seek");
  card.fail = -1;
  ASSERT_TRUE(store.read({provenance, 0}, data));
  store.cancel();
  EXPECT_EQ(card.handles, 0);
}
TEST_F(RefreshLifecycle, WorkerSharesPrefetchAcrossTheTwoIndependentRecordChecksums) {
  static CatalogRow data;
  IndexRecord index;
  ProjectionCheckpointScratch scratch;
  ProjectionStore store(7, 1, Scope, {}, &scratch);
  store.retainReads();
  ASSERT_TRUE(store.begin());
  for (unsigned n = 1; n <= 2; ++n) {
    row(n, data, index);
    ASSERT_TRUE(store.append(data, index));
  }
  ASSERT_TRUE(store.commit());
  const auto provenance = store.index().provenance();
  ASSERT_TRUE(store.read({provenance, 0}, data));  // Warm the two validated read leases.
  storage::IndexReference ref;
  const auto beforeReference = card.bytesRead;
  ASSERT_TRUE(store.index().reference({provenance, 1}, ref));
  const auto referenceBytes = card.bytesRead - beforeReference;
  ASSERT_LT(ref.bytes, 512u);
  const auto bytes = card.files;
  const auto start = card.events.size();
  const auto before = card.bytesRead;
  ASSERT_TRUE(store.read({provenance, 1}, data));
  const auto begin = card.events.begin() + start;
  EXPECT_LE(std::count(begin, card.events.end(), "read"), 2);
  EXPECT_LE(std::count(begin, card.events.end(), "seek"), 2);
  EXPECT_EQ(card.bytesRead - before, referenceBytes + ref.bytes);
  EXPECT_STREQ(data.alias.data(), "2");
  EXPECT_STREQ(data.title.data(), "Book 2");
  EXPECT_EQ(card.files, bytes);
  store.cancel();
  EXPECT_EQ(card.handles, 0);
}
TEST_F(RefreshLifecycle, WorkerReadLeasesReuseFilesAndRetireAtGenerationBoundaries) {
  static CatalogRow data;
  IndexRecord index;
  ProjectionStore store(7, 1, Scope);
  store.retainReads();
  ASSERT_TRUE(store.begin());
  for (unsigned n = 1; n <= 100; ++n) {
    row(n, data, index);
    ASSERT_TRUE(store.append(data, index));
  }
  ASSERT_TRUE(store.commit());
  const auto key = store.index().provenance();
  const auto opens = card.opens;
  const auto syncs = card.syncs;
  for (unsigned n = 0; n < 100; ++n) {
    ASSERT_TRUE(store.read({key, n}, data));
    ASSERT_TRUE(store.index().read({key, n}, index));
    EXPECT_STREQ(data.title.data(), index.title.data());
  }
  EXPECT_EQ(card.opens - opens, 2u);  // One index and one pack, not four opens per row.
  EXPECT_EQ(card.syncs, syncs);       // Read leases introduce no publication barrier.
  EXPECT_EQ(card.readers, 2);
  ASSERT_TRUE(store.begin());
  EXPECT_EQ(card.readers, 0);
  row(101, data, index);
  ASSERT_TRUE(store.append(data, index));
  ASSERT_TRUE(store.commit());
  EXPECT_FALSE(store.read({key, 0}, data));
  ASSERT_TRUE(store.read({store.index().provenance(), 0}, data));
  EXPECT_STREQ(data.alias.data(), "101");
  // Reused handles still validate every referenced row, including its checksum.
  storage::IndexReference ref;
  ASSERT_TRUE(store.index().reference({store.index().provenance(), 0}, ref));
  for (auto& [path, bytes] : card.files) {
    const auto suffix = (ref.offset >> 63) ? ".pack-b" : ".pack-a";
    if (path.find(suffix) != path.npos) bytes[size_t(ref.offset & ~(uint64_t(1) << 63)) + ref.bytes - 1] ^= 1;
  }
  EXPECT_FALSE(store.read({store.index().provenance(), 0}, data));
  EXPECT_EQ(card.readers, 1);  // Failed payload handle retired immediately.
  store.cancel();
  EXPECT_EQ(card.handles, 0);
}
TEST_F(RefreshLifecycle, WorkerDeltaComparePrefetchNeverWritesReusedPayload) {
  static CatalogRow data;
  IndexRecord index;
  ProjectionCheckpointScratch scratch;
  ProjectionStore store(7, 1, Scope, {}, &scratch);
  ASSERT_TRUE(store.begin());
  for (unsigned n = 1; n <= 3; ++n) {
    row(n, data, index);
    data.files[0].destination.fill('x');
    data.files[0].destination.back() = 0;
    data.fileCount = 1;
    ASSERT_TRUE(store.append(data, index));
  }
  ASSERT_TRUE(store.commit());
  const auto previous = card.files;
  store.retainReads();
  ASSERT_TRUE(store.begin());
  const auto before = std::count(card.events.begin(), card.events.end(), "read");
  for (unsigned n = 1; n <= 3; ++n) {
    row(n, data, index);
    data.files[0].destination.fill('x');
    data.files[0].destination.back() = 0;
    data.fileCount = 1;
    ASSERT_TRUE(store.append(data, index));
  }
  const auto reads = std::count(card.events.begin(), card.events.end(), "read") - before;
  EXPECT_LT(reads, 30);  // Three exact comparisons use bounded prefetch, not field-sized reads.
  ASSERT_TRUE(store.commit());
  for (const auto& [path, bytes] : previous)
    if (path.find(".pack-") != path.npos) EXPECT_EQ(card.files.at(path), bytes);
  for (unsigned n = 0; n < 3; ++n) {
    ASSERT_TRUE(store.read({store.index().provenance(), n}, data));
    EXPECT_EQ(strlen(data.files[0].destination.data()), 512u);
  }
  store.cancel();
  EXPECT_EQ(card.handles, 0);
}
TEST_F(RefreshLifecycle, CompactDeltaReusesPayloadAndWritesOnlyChangedRows) {
  card.recordEvents = false;
  static CatalogRow data;
  IndexRecord index;
  ProjectionStore store(7, 1, Scope);
  store.retainReads();
  ASSERT_TRUE(store.begin());
  for (unsigned n = 1; n <= 10020; ++n) {
    row(n, data, index);
    ASSERT_TRUE(store.append(data, index));
  }
  ASSERT_TRUE(store.commit());
  auto packs = []() {
    size_t total = 0;
    for (const auto& f : card.files)
      if (f.first.find(".pack-") != f.first.npos) total += f.second.size();
    return total;
  };
  const auto initial = packs();
  EXPECT_LT(initial, 5u * 1024 * 1024);
  const auto before = card.bytesWritten;
  ASSERT_TRUE(store.begin());
  for (unsigned n = 1; n <= 10020; ++n) {
    row(n, data, index);
    ASSERT_TRUE(store.append(data, index));
  }
  EXPECT_EQ(store.index().count(), 10020u);
  ASSERT_TRUE(store.commit());
  EXPECT_EQ(packs(), initial);
  EXPECT_LT(card.bytesWritten - before,
            10020u * 96u + 4096u);  // SHA/reference map plus bounded headers and sector seal.
  ASSERT_TRUE(store.begin());
  for (unsigned n = 1; n <= 10020; ++n) {
    row(n, data, index);
    if (n == 7600) strcpy(data.title.data(), "Changed title");
    ASSERT_TRUE(store.append(data, index));
  }
  ASSERT_TRUE(store.commit());
  EXPECT_GT(packs(), initial);
  EXPECT_LT(packs() - initial, 1024u);
  ASSERT_TRUE(store.read({store.index().provenance(), 7599}, data));
  EXPECT_STREQ(data.title.data(), "Changed title");
}
TEST_F(RefreshLifecycle, CompactDeletionAndReorderingKeepPublishedRowsUntilCommit) {
  static CatalogRow data;
  IndexRecord index;
  ProjectionStore store(7, 1, Scope);
  ASSERT_TRUE(store.begin());
  for (unsigned n : {1u, 2u, 3u}) {
    row(n, data, index);
    ASSERT_TRUE(store.append(data, index));
  }
  ASSERT_TRUE(store.commit());
  ASSERT_TRUE(store.begin());
  for (unsigned n : {3u, 1u}) {
    row(n, data, index);
    ASSERT_TRUE(store.append(data, index));
  }
  ASSERT_TRUE(store.read({store.index().provenance(), 1}, data));
  EXPECT_STREQ(data.alias.data(), "2");
  ASSERT_TRUE(store.commit());
  EXPECT_EQ(store.index().count(), 2u);
  ASSERT_TRUE(store.read({store.index().provenance(), 0}, data));
  EXPECT_STREQ(data.alias.data(), "3");
}
TEST_F(RefreshLifecycle, CompactPackRolloverDoesNotDestroyPublishedGeneration) {
  card.recordEvents = false;
  static CatalogRow data;
  IndexRecord index;
  ProjectionStore store(7, 1, Scope);
  ASSERT_TRUE(store.begin());
  row(1, data, index);
  ASSERT_TRUE(store.append(data, index));
  ASSERT_TRUE(store.commit());
  for (auto& f : card.files)
    if (f.first.find(".pack-a") != f.first.npos) f.second.resize(33u * 1024 * 1024, 0);
  card.disk = card.files;
  ASSERT_TRUE(store.begin());
  row(2, data, index);
  ASSERT_TRUE(store.append(data, index));
  ASSERT_TRUE(store.read({store.index().provenance(), 0}, data));
  EXPECT_STREQ(data.alias.data(), "1");
  store.cancel();
  card.restart();
  ProjectionStore resumed(8, 2, Scope);
  ASSERT_TRUE(resumed.recover());
  ASSERT_TRUE(resumed.read({resumed.index().provenance(), 0}, data));
  EXPECT_STREQ(data.alias.data(), "1");
  ASSERT_TRUE(resumed.begin());
  row(2, data, index);
  ASSERT_TRUE(resumed.append(data, index));
  ASSERT_TRUE(resumed.commit());
  ASSERT_TRUE(resumed.read({resumed.index().provenance(), 0}, data));
  EXPECT_STREQ(data.alias.data(), "2");
}
TEST_F(RefreshLifecycle, DeltaCompareSeekFailureCannotOverwritePublishedPayload) {
  static CatalogRow data;
  IndexRecord index;
  {
    ProjectionStore seed(7, 1, Scope);
    ASSERT_TRUE(seed.begin());
    for (unsigned n : {1u, 2u}) {
      row(n, data, index);
      ASSERT_TRUE(seed.append(data, index));
    }
    ASSERT_TRUE(seed.commit());
  }
  const auto stable = card.disk;
  card.events.clear();
  {
    ProjectionStore writer(8, 2, Scope);
    ASSERT_TRUE(writer.begin());
    row(1, data, index);
    ASSERT_TRUE(writer.append(data, index));
  }
  const auto events = card.events;
  for (size_t n = 0; n < events.size(); ++n) {
    card = {};
    card.disk = stable;
    card.files = stable;
    card.fail = int(n);
    {
      ProjectionStore writer(8, 2, Scope);
      if (writer.begin()) {
        row(1, data, index);
        writer.append(data, index);
      }
    }
    card.fail = -1;
    card.restart();
    ProjectionStore published(9, 3, Scope);
    ASSERT_TRUE(published.recover()) << n;
    ASSERT_TRUE(published.read({published.index().provenance(), 0}, data)) << n;
    EXPECT_STREQ(data.title.data(), "Book 1");
  }
}
TEST_F(RefreshLifecycle, HistoricalR4CheckpointResumesBeforeNextGenerationMigrates) {
  for (const auto& file : std::filesystem::directory_iterator(std::filesystem::path(REFRESH_FIXTURES) / "r4-pending")) {
    if (file.path().extension() != ".fixture") continue;
    std::ifstream input(file.path(), std::ios::binary);
    card.files["/.booksync/" + file.path().stem().string()] = std::string(std::istreambuf_iterator<char>(input), {});
    input.close();
  }
  card.disk = card.files;
  static CatalogRow data;
  IndexRecord index;
  CatalogCheckpoint cp;
  ProjectionStore store(7, 1, Scope);
  ASSERT_TRUE(store.recover());
  EXPECT_FALSE(store.index().compact());
  ASSERT_TRUE(store.read({store.index().provenance(), 0}, data));
  EXPECT_STREQ(data.title.data(), "Prior complete");
  ASSERT_TRUE(store.beginResume(cp, data));
  EXPECT_EQ(cp.rows, 1u);
  EXPECT_TRUE(cp.complete);
  ASSERT_TRUE(store.commit());
  EXPECT_FALSE(store.index().compact());
  ASSERT_TRUE(store.read({store.index().provenance(), 0}, data));
  EXPECT_STREQ(data.title.data(), "Synthetic book 1");
  ASSERT_TRUE(store.retireStage());
  ASSERT_TRUE(store.index().read({store.index().provenance(), 0}, index));
  ASSERT_TRUE(store.begin());
  strcpy(data.title.data(), "Migrated");
  ASSERT_TRUE(store.append(data, index));
  ASSERT_TRUE(store.commit());
  EXPECT_TRUE(store.index().compact());
  ASSERT_TRUE(store.read({store.index().provenance(), 0}, data));
  EXPECT_STREQ(data.title.data(), "Migrated");
}
TEST_F(RefreshLifecycle, SavedPackBoundariesAreSectorSealedBeforeLaterAppends) {
  static CatalogRow data;
  IndexRecord index;
  ProjectionStore store(7, 1, Scope);
  ASSERT_TRUE(store.begin());
  row(1, data, index);
  ASSERT_TRUE(store.append(data, index));
  ASSERT_TRUE(store.commit());
  std::string path;
  for (const auto& f : card.files)
    if (f.first.find(".pack-a") != f.first.npos) path = f.first;
  ASSERT_FALSE(path.empty());
  const auto published = card.files.at(path);
  EXPECT_EQ(published.size() % 512, 0u);
  ASSERT_TRUE(store.begin());
  row(1, data, index);
  strcpy(data.title.data(), "Changed");
  ASSERT_TRUE(store.append(data, index));
  EXPECT_EQ(card.files.at(path).substr(0, published.size()), published);
  CatalogCheckpoint cp;
  cp.rows = 1;
  cp.lastId = 1;
  cp.total = 2;
  strcpy(cp.cursor.data(), "1");
  ASSERT_TRUE(store.checkpoint(cp));
  const auto saved = card.disk.at(path);
  EXPECT_EQ(saved.size() % 512, 0u);
  row(2, data, index);
  ASSERT_TRUE(store.append(data, index));
  EXPECT_EQ(card.files.at(path).substr(0, saved.size()), saved);
}
TEST_F(RefreshLifecycle, NewBackgroundRefreshResetsProgressButRetryRetainsIt) {
  ASSERT_TRUE(RefreshControl::request());
  ASSERT_TRUE(RefreshControl::progress(60));
  ASSERT_TRUE(RefreshControl::beginProgress());
  EXPECT_EQ(RefreshControl::highWater, 60u);
  ASSERT_TRUE(RefreshControl::cancel());
  ASSERT_TRUE(RefreshControl::beginProgress());
  EXPECT_EQ(RefreshControl::highWater, 0u);
  EXPECT_FALSE(RefreshControl::prepareRestart());
  ASSERT_TRUE(RefreshControl::request());
  ASSERT_TRUE(RefreshControl::change(RefreshControl::Worker));
  ASSERT_TRUE(RefreshControl::finishProgress());
  card.restart();
  ASSERT_TRUE(RefreshControl::boot(false));
  EXPECT_FALSE(RefreshControl::resumedBoot);
  EXPECT_EQ(RefreshControl::highWater, 100u);
  ASSERT_TRUE(RefreshControl::beginProgress());
  EXPECT_EQ(RefreshControl::highWater, 0u);
}
TEST(RefreshProgress, OverallAndThreeStepCountersCannotBeMistakenForOnePhaseEta) {
  RefreshProgress p;
  p.catalogSample(0, false, 7600, 10020, 1000);
  EXPECT_EQ(p.read().percent, 22);
  EXPECT_EQ(p.read().etaSeconds, 0u);
  p.catalogSample(0, true, 7600, 10020, 5000);
  EXPECT_EQ(p.read().percent, 60);
  EXPECT_EQ(p.read().done, 7600u);
  EXPECT_EQ(p.read().total, 10020u);
  EXPECT_EQ(p.read().step, RefreshStep::Metadata);
  p.catalogSample(1, false, 10020, 10020, 10000);
  EXPECT_EQ(p.read().percent, 74);
  EXPECT_EQ(p.read().step, RefreshStep::Finishing);
  p.catalogSample(1, true, 100, 10020, 11000);
  EXPECT_GT(p.read().done, 10020u);
  EXPECT_EQ(p.read().total, 50100u);
  EXPECT_GE(p.read().percent, 74);
  p.catalogSample(2, true, 10020, 10020, 20000);
  EXPECT_EQ(p.read().percent, 98);
  EXPECT_EQ(p.read().done, 50100u);
  EXPECT_EQ(p.read().etaSeconds, 0u);
  p.finishRefresh(10020, 21000);
  EXPECT_EQ(p.read().done, 10020u);
  EXPECT_EQ(p.read().total, 10020u);
  EXPECT_EQ(p.read().percent, 100);
}
TEST(RefreshProgress, CompletedLocalRowsBridgeTheCatalogVerificationPasses) {
  RefreshProgress p;
  constexpr uint32_t books = 10020;
  p.catalogSample(1, true, books, books, 1000);
  uint8_t percent = p.read().percent;
  for (uint32_t rows = 0; rows <= books; rows += 100) {
    p.copySample(rows, books, 1000 + rows * 100);
    const auto value = p.read();
    EXPECT_EQ(value.step, RefreshStep::Finishing);
    EXPECT_EQ(value.done, books * 2 + rows);
    EXPECT_EQ(value.total, books * 5);
    EXPECT_EQ(value.etaSeconds, 0u);
    EXPECT_GE(value.percent, percent);
    EXPECT_TRUE(value.running);
    percent = value.percent;
  }
  p.copySample(books, books, 1100000);
  EXPECT_EQ(p.read().done, books * 3);
  EXPECT_EQ(p.read().percent, 85);
  // Inventory omits its total until the final page. Reuse only a published
  // earlier-pass count, keeping completed verification work in the counter.
  p.catalogSample(2, false, 0, 0, 1101000, books);
  EXPECT_EQ(p.read().done, books * 3);
  EXPECT_EQ(p.read().percent, 85);
  EXPECT_EQ(p.read().total, books * 5);
  p.catalogSample(2, false, 100, 0, 1101500, books);
  EXPECT_EQ(p.read().done, books * 3 + 100);
  p.catalogSample(2, true, 0, books, 1102000);
  EXPECT_EQ(p.read().done, books * 4);
  EXPECT_EQ(p.read().percent, 88);
  p.catalogSample(2, true, books, books, 1200000);
  EXPECT_EQ(p.read().done, books * 5);
  EXPECT_EQ(p.read().percent, 98);
  p.finishRefresh(books, 1201000);
  EXPECT_EQ(p.read().percent, 100);
  EXPECT_FALSE(p.read().running);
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

TEST_F(RefreshLifecycle, FullIntentSurvivesBootAndClearsOnlyAtCompletionOrCancellation) {
  ASSERT_TRUE(RefreshControl::request(true));
  ASSERT_TRUE(RefreshControl::prepareRestart());
  ASSERT_TRUE(RefreshControl::boot(false));
  EXPECT_TRUE(RefreshControl::flags() & RefreshControl::Full);
  ASSERT_TRUE(RefreshControl::request());
  EXPECT_TRUE(RefreshControl::flags() & RefreshControl::Full);
  ASSERT_TRUE(RefreshControl::finishProgress());
  EXPECT_FALSE(RefreshControl::flags() & RefreshControl::Full);
  ASSERT_TRUE(RefreshControl::request(true));
  ASSERT_TRUE(RefreshControl::cancel());
  EXPECT_FALSE(RefreshControl::flags() & RefreshControl::Full);
}
