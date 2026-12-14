#include <HalStorage.h>
#include <gtest/gtest.h>

#include <array>
#include <new>

namespace {
bool denyHistoryScratch = false;
}
void* operator new[](size_t bytes, const std::nothrow_t&) noexcept {
  return denyHistoryScratch && bytes == 5504 ? nullptr : ::operator new[](bytes);
}

#include "booksync/services/NativeHistory.h"
#include "booksync/storage/NativeArchive.h"
using namespace booksync::storage;
namespace {
constexpr PublishPaths producerPaths{"/producer", "/producer.tmp", "/producer.bak"};
constexpr PublishPaths manifestPaths{"/history", "/history.tmp", "/history.bak"};
struct ArchiveTest : testing::Test {
  LifecycleJournal producer{producerPaths};
  NativeArchive archive{manifestPaths, "/visit-"};
  std::array<char, 6000> scratch{};
  uint64_t add(std::string_view payload) {
    uint64_t id = 0;
    EXPECT_EQ(producer.enqueue({0, "native", "local-unbound", "native-source", payload, "closed"}, id),
              JournalResult::Ok);
    return id;
  }
  void SetUp() override {
    card = {};
    ASSERT_EQ(producer.recover(), JournalResult::Ok);
  }
};
}  // namespace
TEST_F(ArchiveTest, EmptyHistoryNeedsNoRowScratchAndFailedAdmissionCanRetry) {
  static_assert(sizeof(booksync::NativeHistory) < 1024);
  booksync::NativeHistory history;
  denyHistoryScratch = true;
  const bool emptyStarted = history.start();
  denyHistoryScratch = false;
  ASSERT_TRUE(emptyStarted);
  booksync::ReadingVisit visit;
  auto source = history.source();
  EXPECT_EQ(source.next(source.context, visit), booksync::HistoryStep::End);
  LifecycleJournal live(
      {"/.booksync/reader.journal", "/.booksync/reader.journal.tmp", "/.booksync/reader.journal.bak"});
  ASSERT_EQ(live.recover(), JournalResult::Ok);
  booksync::reader::Capture capture(live);
  ASSERT_EQ(capture.open("/retained.epub", 1), JournalResult::Ok);
  booksync::reader::Sample sample;
  sample.page = 3;
  ASSERT_EQ(capture.update(sample, true), JournalResult::Ok);
  const auto bytes = card.files;
  denyHistoryScratch = true;
  const bool admitted = history.start();
  denyHistoryScratch = false;
  EXPECT_FALSE(admitted);
  EXPECT_EQ(card.files, bytes);
  ASSERT_TRUE(history.start());
  ASSERT_EQ(source.next(source.context, visit), booksync::HistoryStep::Record);
  EXPECT_EQ(visit.path, "/retained.epub");
  EXPECT_EQ(visit.sample.page, 3u);
  EXPECT_EQ(source.next(source.context, visit), booksync::HistoryStep::End);
  EXPECT_TRUE(visit.path.empty());  // No view into the retired allocation.
  EXPECT_EQ(card.files, bytes);
}
TEST_F(ArchiveTest, ArchivesGenerationsAndKeepsMonotonicSourceIds) {
  const auto a = add("first");
  ASSERT_EQ(archive.preserve(producer, scratch.data(), scratch.size()), JournalResult::Ok);
  EXPECT_EQ(producer.pending(), 0);
  const auto b = add("second");
  EXPECT_GT(b, a);
  ASSERT_EQ(archive.preserve(producer, scratch.data(), scratch.size()), JournalResult::Ok);
  ASSERT_EQ(archive.recover(), JournalResult::Ok);
  EXPECT_EQ(archive.count(), 2u);
  for (uint32_t i = 0; i < 2; ++i) {
    PublishPaths p{};
    ASSERT_EQ(archive.paths(i, p), JournalResult::Ok);
    LifecycleJournal saved(p);
    ASSERT_EQ(saved.recover(), JournalResult::Ok);
    JournalEntry row;
    ASSERT_EQ(saved.read(i ? b : a, row, scratch.data(), scratch.size()), JournalResult::Ok);
    EXPECT_EQ(row.payload, i ? "second" : "first");
  }
}
TEST_F(ArchiveTest, UnknownManifestAndRemoteQueueCannotConsumeSource) {
  add("retained");
  ASSERT_EQ(archive.preserve(producer, scratch.data(), scratch.size()), JournalResult::Ok);
  add("later");
  card.files[manifestPaths.current][4] ^= 2;
  const auto disk = card.files;
  EXPECT_EQ(archive.preserve(producer, scratch.data(), scratch.size()), JournalResult::RecoveryRequired);
  EXPECT_EQ(producer.pending(), 1);
  EXPECT_EQ(card.files, disk);
}
TEST_F(ArchiveTest, EveryManifestAndSourceCutPreservesCompleteProducerOrArchive) {
  const auto id = add("first");
  const auto before = card.disk;
  card.events.clear();
  ASSERT_EQ(archive.preserve(producer, scratch.data(), scratch.size()), JournalResult::Ok);
  const auto operations = card.events.size();
  for (bool eager : {false, true})
    for (size_t cut = 0; cut < operations; ++cut) {
      SCOPED_TRACE(cut);
      SCOPED_TRACE(eager);
      card = {};
      card.disk = before;
      card.restart();
      card.eager = eager;
      LifecycleJournal interrupted(producerPaths);
      ASSERT_EQ(interrupted.recover(), JournalResult::Ok);
      NativeArchive working(manifestPaths, "/visit-");
      card.events.clear();
      card.stop = cut;
      EXPECT_THROW(working.preserve(interrupted, scratch.data(), scratch.size()), PowerCut);
      card.restart();
      LifecycleJournal reboot(producerPaths);
      ASSERT_EQ(reboot.recover(), JournalResult::Ok);
      NativeArchive recovered(manifestPaths, "/visit-");
      ASSERT_EQ(recovered.recover(), JournalResult::Ok);
      EXPECT_TRUE(reboot.pending() == 1 || recovered.count() == 1);
      ASSERT_EQ(recovered.preserve(reboot, scratch.data(), scratch.size()), JournalResult::Ok);
      EXPECT_EQ(reboot.pending(), 0);
      ASSERT_EQ(recovered.count(), 1u);
      PublishPaths p{};
      ASSERT_EQ(recovered.paths(0, p), JournalResult::Ok);
      LifecycleJournal saved(p);
      ASSERT_EQ(saved.recover(), JournalResult::Ok);
      JournalEntry entry;
      ASSERT_EQ(saved.read(id, entry, scratch.data(), scratch.size()), JournalResult::Ok);
      EXPECT_EQ(entry.payload, "first");
    }
}

TEST_F(ArchiveTest, HistoryReadsAllGenerationsAndDeduplicatesInterruptedRetirement) {
  constexpr PublishPaths live{"/.booksync/reader.journal", "/.booksync/reader.journal.tmp",
                              "/.booksync/reader.journal.bak"};
  NativeArchive historyArchive(
      {"/.booksync/reader.history", "/.booksync/reader.history.tmp", "/.booksync/reader.history.bak"},
      "/.booksync/reader-visit-");
  LifecycleJournal liveJournal(live);
  ASSERT_EQ(liveJournal.recover(), JournalResult::Ok);
  const auto capture = [&](const char* path) {
    booksync::reader::Capture source(liveJournal);
    EXPECT_EQ(source.open(path, 1), JournalResult::Ok);
    booksync::reader::Sample sample{};
    sample.page = 3;
    EXPECT_EQ(source.update(sample, true), JournalResult::Ok);
    return source.id();
  };
  const auto first = capture("/first.epub");
  ASSERT_EQ(historyArchive.preserve(liveJournal, scratch.data(), scratch.size()), JournalResult::Ok);
  const auto second = capture("/second.epub");
  const auto retained = card.disk;
  ASSERT_EQ(historyArchive.preserve(liveJournal, scratch.data(), scratch.size()), JournalResult::Ok);
  // A reset after manifest publication but before retirement leaves both copies.
  card.files[live.current] = retained.at(live.current);
  card.disk[live.current] = retained.at(live.current);
  booksync::NativeHistory history;
  ASSERT_TRUE(history.start());
  auto stream = history.source();
  booksync::ReadingVisit visit;
  ASSERT_EQ(stream.next(stream.context, visit), booksync::HistoryStep::Record);
  EXPECT_EQ(visit.path, "/first.epub");
  EXPECT_EQ(visit.revision, first);
  ASSERT_EQ(stream.next(stream.context, visit), booksync::HistoryStep::Record);
  EXPECT_EQ(visit.path, "/second.epub");
  EXPECT_EQ(visit.revision, second);
  EXPECT_EQ(stream.next(stream.context, visit), booksync::HistoryStep::End);
}
