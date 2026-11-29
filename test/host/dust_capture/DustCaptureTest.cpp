#include <gtest/gtest.h>

#include <cstring>

#include "booksync/reader/Capture.h"
#include "booksync/services/DustCapture.h"
using namespace booksync;
namespace {
constexpr storage::PublishPaths paths{"/reader", "/reader.tmp", "/reader.bak"};
bool randomBytes(void*, uint8_t* bytes, size_t count) {
  for (size_t i = 0; i < count; ++i) bytes[i] = i + 1;
  return true;
}
DownloadSpec acquired() {
  DownloadSpec s;
  std::strcpy(s.server.data(), "server");
  std::strcpy(s.account.data(), "account");
  std::strcpy(s.path.data(), "/book.epub");
  s.identity.book.bytes[0] = 1;
  s.identity.edition.bytes[0] = 2;
  s.identity.revision.bytes[0] = 3;
  s.bytes = 123;
  s.sizeKnown = true;
  return s;
}
}  // namespace
TEST(DustCapture, ClaimsRequirePositiveVerifiedAcquisitionAndIndependentSessionNonce) {
  card = {};
  storage::LifecycleJournal journal(paths);
  ASSERT_EQ(journal.recover(), storage::JournalResult::Ok);
  DustCapture capture(journal, randomBytes, nullptr);
  EXPECT_FALSE(capture.proof().known);
  auto value = acquired();
  ASSERT_TRUE(capture.acquired(value));
  const auto proof = capture.proof();
  EXPECT_TRUE(proof.known);
  EXPECT_NE(proof.session, 0u);
  EXPECT_EQ(proof.nonce[0], 1);
  EXPECT_EQ(journal.pending(), 2);
  EXPECT_EQ(capture.pick(), 0u);
}
TEST(DustCapture, RetainedSessionMustMatchCompleteNonceAndImmutableEpochRecord) {
  card = {};
  storage::LifecycleJournal journal(paths);
  ASSERT_EQ(journal.recover(), storage::JournalResult::Ok);
  DustCapture capture(journal, randomBytes, nullptr);
  ASSERT_TRUE(capture.acquired(acquired()));
  auto proof = capture.proof();
  DustCapture restored(journal, randomBytes, nullptr);
  ASSERT_TRUE(restored.restore(proof));
  ++proof.nonce[10];
  DustCapture foreign(journal, randomBytes, nullptr);
  EXPECT_FALSE(foreign.restore(proof));
  EXPECT_FALSE(foreign.proof().known);
}
TEST(DustCapture, FailedOpeningCaptureRevokesAllPriorNeverOpenedClaims) {
  card = {};
  storage::LifecycleJournal journal(paths);
  ASSERT_EQ(journal.recover(), storage::JournalResult::Ok);
  DustCapture capture(journal, randomBytes, nullptr);
  ASSERT_TRUE(capture.acquired(acquired()));
  auto previous = capture.proof();
  capture.breakContinuity();
  EXPECT_FALSE(capture.proof().known);
  ASSERT_TRUE(capture.acquired(acquired()));
  EXPECT_NE(capture.proof().session, previous.session);
}
TEST(DustCapture, PickCheckpointSurvivesTrustedRestoreAndRejectsStaleGeneration) {
  card = {};
  storage::LifecycleJournal journal(paths);
  ASSERT_EQ(journal.recover(), storage::JournalResult::Ok);
  DustCapture capture(journal, randomBytes, nullptr);
  ASSERT_TRUE(capture.acquired(acquired()));
  auto before = capture.proof();
  ASSERT_TRUE(capture.select(before, 123, true, 5));
  EXPECT_EQ(capture.pick(), 5u);
  EXPECT_FALSE(capture.select(before, 123, true, 6));
  DustCapture restored(journal, randomBytes, nullptr);
  ASSERT_TRUE(restored.restore(capture.proof()));
  EXPECT_EQ(restored.pick(), 5u);
  EXPECT_TRUE(restored.dayKnown());
  EXPECT_EQ(restored.day(), 123);
}
TEST(DustCapture, MissingEntropyUnknownIdentityAndFailedMetadataCannotBecomeProof) {
  card = {};
  storage::LifecycleJournal journal(paths);
  ASSERT_EQ(journal.recover(), storage::JournalResult::Ok);
  DustCapture noEntropy(journal, nullptr, nullptr);
  EXPECT_FALSE(noEntropy.acquired(acquired()));
  EXPECT_FALSE(noEntropy.proof().known);
  DustCapture capture(journal, randomBytes, nullptr);
  auto invalid = acquired();
  invalid.identity = {};
  EXPECT_FALSE(capture.acquired(invalid));
  EXPECT_EQ(journal.pending(), 0);
  card.readOnly = true;
  EXPECT_FALSE(capture.acquired(acquired()));
  EXPECT_FALSE(capture.proof().known);
}
TEST(DustCapture, FullPathAndScopeAreRetainedAndFuturePayloadsRejected) {
  card = {};
  storage::LifecycleJournal journal(paths);
  ASSERT_EQ(journal.recover(), storage::JournalResult::Ok);
  DustCapture capture(journal, randomBytes, nullptr);
  auto value = acquired();
  ASSERT_TRUE(capture.acquired(value));
  uint64_t id = 0;
  ASSERT_EQ(journal.next("native", "local-unbound", capture.proof().session, id), storage::JournalResult::Ok);
  char buffer[5504];
  storage::JournalEntry entry;
  ASSERT_EQ(journal.read(id, entry, buffer, sizeof(buffer)), storage::JournalResult::Ok);
  DustClaim claim;
  ASSERT_TRUE(DustCapture::decodeClaim(entry.payload, claim));
  EXPECT_EQ(claim.path, "/book.epub");
  EXPECT_EQ(claim.scope.server, "server");
  EXPECT_EQ(claim.source, value.identity);
  EXPECT_EQ(claim.bytes, 123u);
  std::string altered(entry.payload);
  altered[3] = '2';
  EXPECT_FALSE(DustCapture::decodeClaim(altered, claim));
}
TEST(DustCapture, SourceJournalCapacityNeverInventsAClaim) {
  card = {};
  storage::LifecycleJournal journal(paths, {256 * 1024, 1});
  ASSERT_EQ(journal.recover(), storage::JournalResult::Ok);
  DustCapture capture(journal, randomBytes, nullptr);
  EXPECT_FALSE(capture.acquired(acquired()));
  EXPECT_FALSE(capture.proof().known);
  EXPECT_EQ(journal.pending(), 1);  // Only the positive epoch, no partial claim.
}
TEST(DustCapture, OpenedClaimIsDurableAndNativeJournalIsNeverWritten) {
  card = {};
  storage::LifecycleJournal journal(paths);
  ASSERT_EQ(journal.recover(), storage::JournalResult::Ok);
  DustCapture capture(journal, randomBytes, nullptr);
  ASSERT_TRUE(capture.acquired(acquired()));
  const auto before = capture.proof();
  ASSERT_TRUE(capture.opened("/book.epub"));
  EXPECT_NE(capture.proof().generation, before.generation);
  const auto changed = capture.proof();
  ASSERT_TRUE(capture.opened("/book.epub"));
  EXPECT_EQ(capture.proof(), changed);
  DustCapture restored(journal, randomBytes, nullptr);
  EXPECT_TRUE(restored.restore(changed));
  EXPECT_FALSE(restored.restore(before));
  for (const auto& item : card.files) EXPECT_EQ(item.first.find("native"), std::string::npos);
}
TEST(DustCapture, FallbackToDirtyOrOlderEpochCannotRestoreCleanSleepAuthority) {
  card = {};
  storage::LifecycleJournal journal(paths);
  ASSERT_EQ(journal.recover(), storage::JournalResult::Ok);
  DustCapture capture(journal, randomBytes, nullptr);
  ASSERT_TRUE(capture.acquired(acquired()));
  const auto previous = card.files[paths.current];
  ASSERT_TRUE(capture.opened("/book.epub"));
  const auto clean = capture.proof();
  card.files[paths.backup] = previous;
  card.files.erase(paths.current);
  ASSERT_EQ(journal.recover(), storage::JournalResult::Ok);
  DustCapture restored(journal, randomBytes, nullptr);
  EXPECT_FALSE(restored.restore(clean));
  EXPECT_FALSE(restored.proof().known);
}
TEST(DustCapture, ExplicitSourceFailuresPreserveUnsupportedOversizeAndUnavailable) {
  card = {};
  storage::LifecycleJournal journal(paths);
  DustCapture capture(journal, randomBytes, nullptr);
  capture.unavailable(storage::JournalResult::Capacity);
  EXPECT_EQ(capture.sourceState(), TimeCardState::Oversize);
  capture.unavailable(storage::JournalResult::RecoveryRequired);
  EXPECT_EQ(capture.sourceState(), TimeCardState::Unsupported);
  capture.unavailable(storage::JournalResult::IoError);
  EXPECT_EQ(capture.sourceState(), TimeCardState::Unavailable);
  capture.breakContinuity();
  EXPECT_EQ(capture.sourceState(), TimeCardState::NotSaved);
}
TEST(DustCapture, UnrelatedOpeningsAndRepeatedOpenedClaimsPerformNoStorageIo) {
  card = {};
  storage::LifecycleJournal journal(paths);
  ASSERT_EQ(journal.recover(), storage::JournalResult::Ok);
  DustCapture capture(journal, randomBytes, nullptr);
  ASSERT_TRUE(capture.acquired(acquired()));
  auto events = card.events.size();
  ASSERT_TRUE(capture.opened("/unrelated.epub"));
  EXPECT_EQ(card.events.size(), events);
  ASSERT_TRUE(capture.opened("/book.epub"));
  events = card.events.size();
  ASSERT_TRUE(capture.opened("/book.epub"));
  EXPECT_EQ(card.events.size(), events);
}
TEST(DustCapture, ColdOrInterruptedBootCannotReuseEvenAnIntactCleanSleepRecord) {
  DustProof proof;
  proof.known = true;
  proof.session = 7;
  proof.generation = 3;
  proof.nonce[0] = 17;
  auto retained = makeDustSleepProof(proof);
  EXPECT_FALSE(consumeDustSleepProof(retained, false).known);
  EXPECT_EQ(retained.marker, 0u);
  EXPECT_FALSE(consumeDustSleepProof(retained, true).known);
  retained = makeDustSleepProof(proof);
  EXPECT_EQ(consumeDustSleepProof(retained, true), proof);
  EXPECT_FALSE(consumeDustSleepProof(retained, true).known);
}
TEST(DustCapture, SleepProofCoversTheFullSessionNonceAndMetadataRevision) {
  DustProof proof;
  proof.known = true;
  proof.session = 7;
  proof.generation = 3;
  proof.nonce[0] = 17;
  auto retained = makeDustSleepProof(proof);
  ++retained.nonce[10];
  EXPECT_FALSE(consumeDustSleepProof(retained, true).known);
  retained = makeDustSleepProof(proof);
  ++retained.generation;
  EXPECT_FALSE(consumeDustSleepProof(retained, true).known);
  proof.known = false;
  EXPECT_EQ(makeDustSleepProof(proof).marker, 0u);
}
TEST(DustCapture, EveryOpeningMetadataFailureRevokesTheLiveClaimWithoutTouchingNativeBytes) {
  card = {};
  storage::LifecycleJournal baselineJournal(paths);
  ASSERT_EQ(baselineJournal.recover(), storage::JournalResult::Ok);
  DustCapture baselineCapture(baselineJournal, randomBytes, nullptr);
  ASSERT_TRUE(baselineCapture.acquired(acquired()));
  const auto trusted = baselineCapture.proof();
  card.files["/book.epub"] = "original native bytes";
  const auto baseline = card;
  card.events.clear();
  ASSERT_TRUE(baselineCapture.opened("/book.epub"));
  const auto operations = card.events.size();
  ASSERT_GT(operations, 50u);
  for (size_t failure = 0; failure < operations; ++failure) {
    card = baseline;
    storage::LifecycleJournal journal(paths);
    ASSERT_EQ(journal.recover(), storage::JournalResult::Ok);
    DustCapture capture(journal, randomBytes, nullptr);
    ASSERT_TRUE(capture.restore(trusted));
    card.events.clear();
    card.fail = static_cast<int>(failure);
    const bool saved = capture.opened("/book.epub");
    if (!saved) EXPECT_FALSE(capture.proof().known) << failure;
    EXPECT_EQ(card.files["/book.epub"], "original native bytes") << failure;
    EXPECT_EQ(card.handles, 0) << failure;
  }
}
