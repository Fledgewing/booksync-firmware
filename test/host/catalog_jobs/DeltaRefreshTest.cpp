// SPDX-License-Identifier: GPL-3.0-or-later
#include <gtest/gtest.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <vector>

#include "booksync/server/bookorbit/CatalogClock.h"
#include "booksync/server/bookorbit/DeltaRefresh.h"
using namespace booksync;
namespace {
constexpr storage::ScopeView Scope{"delta-server", "delta-account"};
struct DeltaFixture : testing::Test, server::DeltaPort, CatalogSource {
  storage::ProjectionCheckpointScratch scratch;
  storage::ProjectionStore store{7, 1, Scope, {}, &scratch}, inventory{7, 1, Scope, "inventory-v1", &scratch};
  server::DeltaWorkspace work;
  CatalogRow row;
  storage::IndexRecord record;
  std::array<char, 5504> metadata{};
  std::vector<CatalogRow> live;
  std::vector<size_t> selected;
  server::CatalogFeed feed = server::CatalogFeed::Inventory;
  size_t at = 0;
  unsigned calls = 0, selectedCalls = 0;
  int failAfter = -1;
  bool allowed = true;
  uint64_t clockValue = 0;
  CatalogError failure = CatalogError::None;
  void SetUp() override {
    card = {};
    ASSERT_TRUE(server::catalogClock("2026-12-06T12:10:00.000Z", clockValue));
    live.resize(600);
    for (size_t n = 0; n < live.size(); ++n) {
      auto& r = live[n];
      snprintf(r.alias.data(), r.alias.size(), "%u", unsigned(n + 1));
      snprintf(r.title.data(), r.title.size(), "Book %04u", unsigned(n + 1));
      strcpy(r.updated.data(), "2026-12-06T12:00:00.000Z");
      strcpy(r.authors[0].data(), "First author");
      r.authorCount = 1;
      strcpy(r.formats[0].data(), "epub");
      r.formatCount = 1;
      r.reading = CatalogReading::Unstarted;
    }
    ASSERT_TRUE(store.begin());
    for (const auto& r : live) {
      record = {};
      record.title = r.title;
      ASSERT_TRUE(store.append(r, record));
    }
    auto totals = this->totals();
    totals.updatedThrough = clockValue - 600000;
    ASSERT_TRUE(store.commit(totals));
    store.cancel();
    store.retainReads();
    inventory.retainReads();
  }
  bool permitted() override { return allowed; }
  bool clock(uint64_t& out) override {
    out = clockValue;
    return true;
  }
  bool bind(const CatalogRow& r, storage::IndexRecord& out) override {
    out.title = r.title;
    return true;
  }
  bool start(server::CatalogRequest request) override {
    ++calls;
    feed = request.feed;
    at = 0;
    selected.clear();
    failure = CatalogError::None;
    if (feed == server::CatalogFeed::Selected) {
      ++selectedCalls;
      std::string ids(request.ids);
      size_t pos = 0;
      while (pos < ids.size()) {
        const auto end = ids.find(',', pos);
        const auto id = std::stoull(ids.substr(pos, end - pos));
        for (size_t n = 0; n < live.size(); ++n)
          if (std::stoull(live[n].alias.data()) == id) selected.push_back(n);
        if (end == ids.npos) break;
        pos = end + 1;
      }
      std::reverse(selected.begin(), selected.end());
    } else if (feed == server::CatalogFeed::Recent) {
      for (size_t n = 0; n < live.size(); ++n) {
        uint64_t t = 0;
        if (server::catalogClock(live[n].updated.data(), t) && t >= request.since) selected.push_back(n);
      }
      std::sort(selected.begin(), selected.end(), [&](size_t a, size_t b) {
        const int c = strcmp(live[a].updated.data(), live[b].updated.data());
        return c ? c > 0 : a < b;
      });
    } else {
      for (size_t n = 0; n < live.size(); ++n) selected.push_back(n);
      if (feed == server::CatalogFeed::Metadata) std::reverse(selected.begin(), selected.end());
    }
    return true;
  }
  CatalogStep next(CatalogRow& out) override {
    if (failAfter == 0) {
      failure = CatalogError::Unavailable;
      return CatalogStep::Error;
    }
    if (failAfter > 0) --failAfter;
    if (at == selected.size()) return CatalogStep::End;
    out = live[selected[at++]];
    if (feed == server::CatalogFeed::Inventory) {
      out.seriesAlias.fill(0);
      out.added.fill(0);
      out.updated.fill(0);
      out.lastOpened.fill(0);
      out.artwork.fill(0);
      out.detail.fill(0);
      out.fraction = 0;
      out.fractionKnown = out.artworkKnown = out.artworkPresent = false;
      out.reading = CatalogReading::Unknown;
    } else {
      out.files = {};
      out.fileCount = 0;
    }
    return CatalogStep::Record;
  }
  CatalogError error() const override { return failure; }
  void cancel() override {}
  CatalogTotals totals() const override {
    CatalogTotals t;
    t.books = live.size();
    t.authors = 1;
    t.known = true;
    return t;
  }
  server::DeltaResult run(bool rebind = false) {
    server::DeltaRefresh delta(store, inventory, *this, *this, work, row, record, metadata.data(), metadata.size());
    return delta.run("synthetic-device", rebind);
  }
  void verify(size_t ordinal) {
    ASSERT_TRUE(store.read({store.index().provenance(), uint32_t(ordinal)}, row));
    EXPECT_EQ(row.alias, live[ordinal].alias);
    EXPECT_EQ(row.title, live[ordinal].title);
    EXPECT_EQ(row.authors, live[ordinal].authors);
    EXPECT_EQ(row.reading, live[ordinal].reading);
  }
};
TEST_F(DeltaFixture, NoChangeReusesAllPayloadsAndCommitsWatermark) {
  ASSERT_EQ(run(), server::DeltaResult::Complete);
  EXPECT_EQ(selectedCalls, 0u);
  EXPECT_EQ(store.totals().updatedThrough, clockValue);
  verify(599);
}
TEST_F(DeltaFixture, CatalogWithoutWatermarkRequestsOneFullBaseline) {
  ASSERT_TRUE(store.begin());
  for (const auto& r : live) {
    record = {};
    record.title = r.title;
    ASSERT_TRUE(store.append(r, record));
  }
  ASSERT_TRUE(store.commit(totals()));
  store.cancel();
  ASSERT_EQ(run(), server::DeltaResult::BaselineNeeded);
  EXPECT_EQ(calls, 0u);
  verify(599);
}
TEST_F(DeltaFixture, MoreThanOnePageOfClockedChanges) {
  for (size_t n = 0; n < 500; ++n) {
    strcpy(live[n].updated.data(), "2026-12-06T12:09:59.000Z");
    strcpy(live[n].title.data(), "Changed title");
  }
  ASSERT_EQ(run(), server::DeltaResult::Complete);
  EXPECT_GT(selectedCalls, 1u);
  for (size_t n = 0; n < live.size(); ++n) verify(n);
}
TEST_F(DeltaFixture, AuthorOnlyEditIsFoundWithoutClock) {
  strcpy(live[400].authors[0].data(), "Second author");
  ASSERT_EQ(run(), server::DeltaResult::Complete);
  EXPECT_EQ(selectedCalls, 1u);
  verify(400);
}
TEST_F(DeltaFixture, ClockedCoverAndSeriesEditsHydrateUnchangedManifestRows) {
  auto& cover = live[200];
  cover.artworkKnown = cover.artworkPresent = true;
  strcpy(cover.artwork.data(), "/cover");
  strcpy(cover.updated.data(), "2026-12-06T12:09:59.000Z");
  auto& series = live[300];
  strcpy(series.series.data(), "Replacement series");
  strcpy(series.sequence.data(), "2");
  strcpy(series.updated.data(), "2026-12-06T12:09:59.000Z");
  ASSERT_EQ(run(), server::DeltaResult::Complete);
  ASSERT_TRUE(store.read({store.index().provenance(), 200}, row));
  EXPECT_EQ(row.artwork, cover.artwork);
  EXPECT_TRUE(row.artworkPresent);
  ASSERT_TRUE(store.read({store.index().provenance(), 300}, row));
  EXPECT_EQ(row.series, series.series);
  EXPECT_EQ(row.sequence, series.sequence);
}
TEST_F(DeltaFixture, EveryUnclockedReadStateAndEqualCountSwapIsCurrent) {
  const CatalogReading states[] = {CatalogReading::InProgress, CatalogReading::Finished,  CatalogReading::Unstarted,
                                   CatalogReading::WantToRead, CatalogReading::Rereading, CatalogReading::OnHold,
                                   CatalogReading::Abandoned};
  for (const auto value : states) {
    live[200].reading = value;
    live[300].reading = value == CatalogReading::Finished ? CatalogReading::InProgress : CatalogReading::Finished;
    ASSERT_EQ(run(), server::DeltaResult::Complete);
    verify(200);
    verify(300);
  }
}
TEST_F(DeltaFixture, RemovalAndNetZeroReplacementUseExactCensus) {
  live.erase(live.begin() + 200);
  CatalogRow added = live.back();
  strcpy(added.alias.data(), "900");
  strcpy(added.title.data(), "New book");
  live.push_back(added);
  ASSERT_EQ(run(), server::DeltaResult::Complete);
  EXPECT_EQ(store.index().count(), 600u);
  storage::IndexReference ref;
  EXPECT_FALSE(store.index().findReference(201, ref));
  verify(599);
}
TEST_F(DeltaFixture, AnAddedAccessibleIdIsHydratedEvenWithAnOldClock) {
  auto added = live.back();
  strcpy(added.alias.data(), "601");
  strcpy(added.title.data(), "Newly accessible old book");
  live.push_back(added);
  ASSERT_EQ(run(), server::DeltaResult::Complete);
  EXPECT_EQ(store.index().count(), 601u);
  EXPECT_EQ(selectedCalls, 1u);
  verify(600);
}
TEST_F(DeltaFixture, MissingServerStartClockPreservesCommittedCatalog) {
  clockValue = 0;
  const auto prior = store.index().provenance();
  ASSERT_EQ(run(), server::DeltaResult::Failed);
  EXPECT_EQ(store.index().provenance(), prior);
  verify(599);
}
TEST_F(DeltaFixture, LibraryMoveUpdatesTransferHints) {
  auto& r = live[350];
  r.fileCount = 1;
  strcpy(r.files[0].alias.data(), "1001");
  strcpy(r.files[0].destination.data(), "Other library/book.epub");
  strcpy(r.updated.data(), "2026-12-06T12:09:59.000Z");
  ASSERT_EQ(run(), server::DeltaResult::Complete);
  ASSERT_TRUE(store.read({store.index().provenance(), 350}, row));
  EXPECT_EQ(row.files[0].destination, r.files[0].destination);
}
TEST_F(DeltaFixture, UnclockedFileHintMoveIsFoundByInventoryFingerprint) {
  auto& moved = live[350];
  moved.fileCount = 1;
  strcpy(moved.files[0].alias.data(), "1001");
  strcpy(moved.files[0].destination.data(), "Other library/book.epub");
  ASSERT_EQ(run(), server::DeltaResult::Complete);
  ASSERT_TRUE(store.read({store.index().provenance(), 350}, row));
  EXPECT_EQ(row.files[0].destination, moved.files[0].destination);
  EXPECT_EQ(selectedCalls, 1u);
}
TEST_F(DeltaFixture, UnclockedReadingStateIsCurrent) {
  live[250].reading = CatalogReading::Finished;
  live[250].fractionKnown = true;
  live[250].fraction = 100;
  ASSERT_EQ(run(), server::DeltaResult::Complete);
  verify(250);
}
TEST_F(DeltaFixture, InterruptedDeltaCannotAdvanceThePointerOrWatermark) {
  const auto prior = store.index().provenance();
  const auto clock = store.totals().updatedThrough;
  strcpy(live[200].title.data(), "Unpublished");
  failAfter = 200;
  ASSERT_EQ(run(), server::DeltaResult::Failed);
  storage::ProjectionStore recovered{8, 2, Scope};
  ASSERT_TRUE(recovered.recover());
  EXPECT_EQ(recovered.index().provenance(), prior);
  EXPECT_EQ(recovered.totals().updatedThrough, clock);
  ASSERT_TRUE(recovered.read({prior, 200}, row));
  EXPECT_STREQ(row.title.data(), "Book 0201");
}
TEST_F(DeltaFixture, AnInventoryOnlyCommitCannotHideAnAuthorChange) {
  strcpy(live[400].authors[0].data(), "Second author");
  failAfter = 1202;  // 600 recent rows + end, 600 inventory rows + end.
  ASSERT_EQ(run(), server::DeltaResult::Failed);
  failAfter = -1;
  ASSERT_EQ(run(), server::DeltaResult::Complete);
  verify(400);
}
TEST_F(DeltaFixture, RegressedServerClockCannotAdvanceWatermark) {
  clockValue -= 700000;
  const auto prior = store.index().provenance();
  ASSERT_EQ(run(), server::DeltaResult::Failed);
  EXPECT_EQ(store.index().provenance(), prior);
}

TEST_F(DeltaFixture, EmptyLibraryPublishesExactTombstonesAndWatermark) {
  live.clear();
  ASSERT_EQ(run(), server::DeltaResult::Complete);
  EXPECT_EQ(store.index().count(), 0u);
  EXPECT_EQ(store.totals().updatedThrough, clockValue);
}
TEST_F(DeltaFixture, EveryCommitPointerCutKeepsCatalogAndWatermarkTogether) {
  store.cancel();
  inventory.cancel();
  const auto stable = card.disk;
  const auto oldClock = clockValue - 600000;
  live.pop_back();
  strcpy(live[0].title.data(), "Changed at commit");
  auto attempt = [&] {
    storage::ProjectionCheckpointScratch cp;
    storage::ProjectionStore current{8, 2, Scope, {}, &cp}, census{8, 2, Scope, "inventory-v1", &cp};
    current.retainReads();
    census.retainReads();
    server::DeltaRefresh delta(current, census, *this, *this, work, row, record, metadata.data(), metadata.size());
    (void)delta.run("synthetic-device");
    card.stop = -1;
  };
  card.events.clear();
  attempt();
  std::vector<size_t> cuts;
  for (size_t n = 0; n < card.events.size(); ++n)
    if (card.events[n].find("rename:") == 0 || card.events[n] == "fs-sync:before" || card.events[n] == "fs-sync:after")
      cuts.push_back(n);
  ASSERT_FALSE(cuts.empty());
  for (const auto cut : cuts) {
    card = {};
    card.disk = stable;
    card.files = stable;
    card.stop = int(cut);
    try {
      attempt();
    } catch (const PowerCut&) {
    }
    card.restart();
    storage::ProjectionStore recovered{9, 3, Scope};
    ASSERT_TRUE(recovered.recover()) << cut;
    const auto count = recovered.index().count();
    ASSERT_TRUE(count == 599 || count == 600) << cut;
    EXPECT_EQ(recovered.totals().updatedThrough, count == 600 ? oldClock : clockValue) << cut;
    ASSERT_TRUE(recovered.read({recovered.index().provenance(), 0}, row)) << cut;
    EXPECT_STREQ(row.title.data(), count == 600 ? "Book 0001" : "Changed at commit");
  }
}
}  // namespace
