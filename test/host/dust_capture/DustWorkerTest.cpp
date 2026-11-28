#include <gtest/gtest.h>
#include <openssl/sha.h>

#include <cstring>

#include "booksync/reader/Capture.h"
#include "booksync/services/DustWorker.h"
using namespace booksync;
namespace {
constexpr storage::PublishPaths history{"/reader", "/reader.tmp", "/reader.bak"};
constexpr Provenance provenance{1, 1, 0, 0};
struct DustWorkerTest : testing::Test {
  storage::LifecycleJournal journal{history};
  storage::LifecycleJournal nativeJournal{{"/native", "/native.tmp", "/native.bak"}};
  storage::Index index{{"/index", "/index.tmp", "/index.bak"}, "/a", "/b"};
  DustCapture capture{journal,
                      [](void*, uint8_t* bytes, size_t n) {
                        std::memset(bytes, 7, n);
                        return true;
                      },
                      nullptr};
  ClockStatus clock{ClockEvidence::Synchronized, 1795867200, 0, {2026, 11, 28, 6, 12, 0, 0}};
  void SetUp() override {
    card = {};
    ASSERT_EQ(journal.recover(), storage::JournalResult::Ok);
    ASSERT_EQ(nativeJournal.recover(), storage::JournalResult::Ok);
    ASSERT_TRUE(index.begin(provenance));
  }
  DownloadSpec file(const char* path, const char* title, bool claim = true) {
    DownloadSpec spec;
    std::strcpy(spec.server.data(), "server");
    std::strcpy(spec.account.data(), "account");
    std::strcpy(spec.path.data(), path);
    spec.identity.book.bytes[0] = 1;
    spec.identity.edition.bytes[0] = 2;
    SHA256(reinterpret_cast<const uint8_t*>("abc"), 3, spec.identity.revision.bytes.data());
    spec.bytes = 3;
    spec.sizeKnown = true;
    card.files[path] = "abc";
    storage::IndexRecord row;
    std::strcpy(row.path.data(), path);
    std::strcpy(row.title.data(), title);
    EXPECT_TRUE(index.append(row));
    if (claim) EXPECT_TRUE(capture.acquired(spec));
    return spec;
  }
  void run(DustWorker& worker) {
    for (unsigned n = 0; n < 20000 && worker.busy(); ++n) worker.tick(clock);
    ASSERT_FALSE(worker.busy());
    EXPECT_EQ(card.handles, 0);
  }
};
}  // namespace
TEST_F(DustWorkerTest, MissingPositiveAcquisitionNeverBecomesNeverOpened) {
  file("/book.epub", "Existing file", false);
  ASSERT_TRUE(index.commit());
  DustWorker worker(index, history);
  worker.begin(&capture, clock);
  run(worker);
  EXPECT_EQ(worker.result().status.state, TimeCardState::NotSaved);
}
TEST_F(DustWorkerTest, VerifiedAcquiredFilePublishesExactNativeBookAndPool) {
  file("/book.epub", "Synthetic local book");
  ASSERT_TRUE(index.commit());
  DustWorker worker(index, history);
  worker.begin(&capture, clock);
  run(worker);
  ASSERT_EQ(worker.result().status.state, TimeCardState::Ready);
  EXPECT_EQ(worker.result().files, 1u);
  EXPECT_EQ(worker.result().totalBytes, 3u);
  EXPECT_STREQ(worker.result().book.title.data(), "Synthetic local book");
  EXPECT_EQ(worker.result().book.key.provenance, provenance);
  EXPECT_FALSE(worker.result().fileAgeKnown);
}
TEST_F(DustWorkerTest, RecordedNativeOpeningExcludesItsFullPath) {
  file("/book.epub", "Opened");
  ASSERT_TRUE(capture.opened("/book.epub"));
  reader::Capture opened(nativeJournal);
  ASSERT_EQ(opened.open("/book.epub", 1), storage::JournalResult::Ok);
  ASSERT_TRUE(index.commit());
  DustWorker worker(index, history);
  worker.begin(&capture, clock);
  run(worker);
  EXPECT_EQ(worker.result().status.state, TimeCardState::Empty);
}
TEST_F(DustWorkerTest, ChangedBytesAndDeletedFilesCannotRemainEligible) {
  file("/changed.epub", "Changed");
  file("/deleted.epub", "Deleted");
  ASSERT_TRUE(index.commit());
  card.files["/changed.epub"] = "xyz";
  card.files.erase("/deleted.epub");
  DustWorker worker(index, history);
  worker.begin(&capture, clock);
  run(worker);
  EXPECT_NE(worker.result().status.state, TimeCardState::Ready);
}
TEST_F(DustWorkerTest, NextIsDeferredAndRejectsOldPublicationThenPersistsPick) {
  file("/first.epub", "First");
  file("/second.epub", "Second");
  ASSERT_TRUE(index.commit());
  DustWorker worker(index, history);
  worker.begin(&capture, clock);
  run(worker);
  ASSERT_EQ(worker.result().files, 2u);
  const auto old = worker.result().nextToken;
  const auto book = worker.result().book.key.ordinal;
  const auto events = card.events.size();
  ASSERT_TRUE(worker.queueNext(old));
  EXPECT_EQ(card.events.size(), events);
  EXPECT_FALSE(worker.queueNext(old));
  run(worker);
  EXPECT_NE(worker.result().book.key.ordinal, book);
  EXPECT_FALSE(worker.queueNext(old));
  EXPECT_EQ(capture.pick(), 1u);
  DustWorker restored(index, history);
  restored.begin(&capture, clock);
  run(restored);
  EXPECT_EQ(restored.result().book.key.ordinal, worker.result().book.key.ordinal);
}
TEST_F(DustWorkerTest, UnknownClockRetainsFileTruthWithoutInventingFileAge) {
  file("/book.epub", "Local");
  ASSERT_TRUE(index.commit());
  clock = {};
  DustWorker worker(index, history);
  worker.begin(&capture, clock);
  run(worker);
  ASSERT_EQ(worker.result().status.state, TimeCardState::Ready);
  EXPECT_FALSE(worker.result().fileAgeKnown);
}
TEST_F(DustWorkerTest, LostContinuityClearsPreviouslyReadyData) {
  file("/book.epub", "Local");
  ASSERT_TRUE(index.commit());
  DustWorker worker(index, history);
  worker.begin(&capture, clock);
  run(worker);
  capture.breakContinuity();
  worker.tick(clock);
  EXPECT_EQ(worker.result().status.state, TimeCardState::NotSaved);
  EXPECT_EQ(worker.result().nextToken, 0u);
}
TEST(DustFileAge, UsesOnlyValidKnownClockAndActualFatModificationDate) {
  const ClockStatus clock{ClockEvidence::Synchronized, 1795867200, 0, {2026, 11, 28, 6, 12, 0, 0}};
  const uint32_t packed = ((2026 - 1980) << 9 | 5 << 5 | 28) << 16;
  uint32_t days = 0;
  EXPECT_TRUE(DustWorker::fileAge(packed, clock, days));
  EXPECT_EQ(days, 184u);
  EXPECT_FALSE(DustWorker::fileAge(packed, {}, days));
  EXPECT_FALSE(DustWorker::fileAge(0, clock, days));
  EXPECT_FALSE(DustWorker::fileAge(((2027 - 1980) << 9 | 1 << 5 | 1) << 16, clock, days));
}
TEST_F(DustWorkerTest, ActualModificationDateIsPublishedAsFileAgeOnly) {
  file("/book.epub", "Local");
  ASSERT_TRUE(index.commit());
  card.modificationTimes["/book.epub"] = ((2026 - 1980) << 9 | 5 << 5 | 28) << 16;
  DustWorker worker(index, history);
  worker.begin(&capture, clock);
  run(worker);
  ASSERT_EQ(worker.result().status.state, TimeCardState::Ready);
  EXPECT_TRUE(worker.result().fileAgeKnown);
  EXPECT_EQ(worker.result().fileAgeDays, 184u);
}
TEST_F(DustWorkerTest, DuplicatePathsCannotInflateEligibleCountOrBytes) {
  file("/book.epub", "Local");
  file("/book.epub", "Duplicate");
  ASSERT_TRUE(index.commit());
  DustWorker worker(index, history);
  worker.begin(&capture, clock);
  run(worker);
  ASSERT_EQ(worker.result().status.state, TimeCardState::Ready);
  EXPECT_EQ(worker.result().files, 1u);
  EXPECT_EQ(worker.result().totalBytes, 3u);
}
TEST_F(DustWorkerTest, AnExplicitConflictingEditionCannotAdoptTheSamePathClaim) {
  const auto spec = file("/book.epub", "Local");
  storage::IndexRecord row;
  std::strcpy(row.path.data(), "/other.epub");
  std::strcpy(row.title.data(), "Other");
  row.source = spec.identity;
  ++row.source.book.bytes[0];
  card.files["/other.epub"] = "abc";
  ASSERT_TRUE(index.append(row));
  auto other = spec;
  std::strcpy(other.path.data(), "/other.epub");
  ASSERT_TRUE(capture.acquired(other));
  ASSERT_TRUE(index.commit());
  DustWorker worker(index, history);
  worker.begin(&capture, clock);
  run(worker);
  ASSERT_EQ(worker.result().status.state, TimeCardState::Ready);
  EXPECT_EQ(worker.result().files, 1u);
}
TEST_F(DustWorkerTest, CachedFileAgeHidesImmediatelyWhenClockIsUnknownOrAnotherDay) {
  file("/book.epub", "Local");
  ASSERT_TRUE(index.commit());
  card.modificationTimes["/book.epub"] = ((2026 - 1980) << 9 | 5 << 5 | 28) << 16;
  DustWorker worker(index, history);
  worker.begin(&capture, clock);
  run(worker);
  DustWidget value;
  const auto events = card.events.size();
  worker.copyDustPublication(clock, value);
  ASSERT_TRUE(value.fileAgeKnown);
  worker.copyDustPublication({}, value);
  EXPECT_FALSE(value.fileAgeKnown);
  EXPECT_EQ(value.status.state, TimeCardState::Ready);
  auto next = clock;
  next.utcSeconds += 86400;
  ++next.local.day;
  next.local.weekday = 0;
  worker.copyDustPublication(next, value);
  EXPECT_FALSE(value.fileAgeKnown);
  EXPECT_EQ(card.events.size(), events);
}
TEST_F(DustWorkerTest, ARecordedOpeningBeforeAcquisitionStillExcludesThatFullPath) {
  reader::Capture old(nativeJournal);
  ASSERT_EQ(old.open("/book.epub", 1), storage::JournalResult::Ok);
  file("/book.epub", "Recorded old path");
  ASSERT_TRUE(index.commit());
  DustWorker worker(index, history, {"/native", "/native.tmp", "/native.bak"});
  worker.begin(&capture, clock);
  run(worker);
  EXPECT_EQ(worker.result().status.state, TimeCardState::Empty);
}
TEST_F(DustWorkerTest, AnotherFullPathWithTheSameBasenameDoesNotExcludeANewFile) {
  reader::Capture old(nativeJournal);
  ASSERT_EQ(old.open("/other/book.epub", 1), storage::JournalResult::Ok);
  file("/book.epub", "New local path");
  ASSERT_TRUE(index.commit());
  DustWorker worker(index, history, {"/native", "/native.tmp", "/native.bak"});
  worker.begin(&capture, clock);
  run(worker);
  EXPECT_EQ(worker.result().status.state, TimeCardState::Ready);
}
