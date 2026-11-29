#include <HalStorage.h>
#include <gtest/gtest.h>

#include <cstring>

#include "booksync/reader/Capture.h"
#include "booksync/reader/IdentityClaim.h"

using namespace std::string_view_literals;
using namespace booksync::reader;
using namespace booksync::storage;
namespace {
constexpr PublishPaths paths{"/bound", "/bound.tmp", "/bound.bak"};
SourceIdentity source() {
  SourceIdentity value{};
  value.book.bytes[0] = 1;
  value.edition.bytes[0] = 2;
  value.revision.bytes[0] = 3;
  return value;
}
}  // namespace
TEST(BoundCapture, AccountSourceAndOpaqueProofSurviveRestart) {
  card = {};
  LifecycleJournal journal(paths);
  ASSERT_EQ(journal.recover(), JournalResult::Ok);
  Capture capture(journal);
  ASSERT_EQ(capture.open("/book.epub", 1, {source(), {"server-a", "account-a"}, "opaque\0proof"sv}), JournalResult::Ok);
  Sample sample{};
  sample.pageBegin = 4;
  sample.pageEnd = 12;
  sample.observedAt = 200;
  ASSERT_EQ(capture.update(sample, true), JournalResult::Ok);
  card.restart();
  LifecycleJournal restored(paths);
  ASSERT_EQ(restored.recover(), JournalResult::Ok);
  char bytes[4096];
  JournalEntry entry;
  ASSERT_EQ(restored.read(capture.id(), entry, bytes, sizeof(bytes)), JournalResult::Ok);
  OpenCapture opened;
  ASSERT_TRUE(Capture::decodeOpen(entry.payload, opened));
  EXPECT_EQ(opened.path, "/book.epub");
  EXPECT_EQ(opened.binding.scope.account, "account-a");
  EXPECT_EQ(opened.binding.source, source());
  EXPECT_EQ(opened.binding.proof, "opaque\0proof"sv);
  bool closed = false;
  ASSERT_TRUE(Capture::decode(entry.checkpoint, sample, closed));
  EXPECT_TRUE(closed);
  EXPECT_EQ(sample.pageBegin, 4);
  EXPECT_EQ(sample.pageEnd, 12);
  EXPECT_EQ(sample.observedAt, 200);
  EXPECT_EQ(entry.acknowledged, 0);
}
TEST(BoundCapture, ClosedBoundSnapshotCannotChangeOrReopen) {
  card = {};
  LifecycleJournal journal(paths);
  ASSERT_EQ(journal.recover(), JournalResult::Ok);
  Capture capture(journal);
  ASSERT_EQ(capture.open("/book", 1, {source(), {"server", "account"}, "proof"}), JournalResult::Ok);
  Sample sample{};
  sample.observedAt = 200;
  ASSERT_EQ(capture.update(sample, true), JournalResult::Ok);
  sample.pageEnd = 1;
  EXPECT_EQ(capture.update(sample, true), JournalResult::Invalid);
  EXPECT_EQ(capture.update(sample, false), JournalResult::Invalid);
}
TEST(BoundCapture, LegacyObservationRemainsUnbound) {
  card = {};
  LifecycleJournal journal(paths);
  ASSERT_EQ(journal.recover(), JournalResult::Ok);
  Capture capture(journal);
  ASSERT_EQ(capture.open("/book", 1), JournalResult::Ok);
  char bytes[4096];
  JournalEntry entry;
  ASSERT_EQ(journal.read(capture.id(), entry, bytes, sizeof(bytes)), JournalResult::Ok);
  OpenCapture opened;
  ASSERT_TRUE(Capture::decodeOpen(entry.payload, opened));
  EXPECT_FALSE(opened.bound);
  EXPECT_EQ(opened.path, "/book");
  EXPECT_TRUE(opened.binding.scope.account.empty());
}
TEST(BoundCapture, InvalidBindingDoesNotSilentlyBecomeBoundOrWrite) {
  card = {};
  LifecycleJournal journal(paths);
  ASSERT_EQ(journal.recover(), JournalResult::Ok);
  Capture capture(journal);
  EXPECT_EQ(capture.open("/book", 1, {{}, {"server", "account"}, "proof"}), JournalResult::Invalid);
  EXPECT_EQ(journal.pending(), 0);
  EXPECT_EQ(capture.open("/book", 1, {source(), {"server", ""}, "proof"}), JournalResult::Invalid);
  EXPECT_EQ(journal.pending(), 0);
}
TEST(BoundCapture, TruncatedOrUnknownRecordsNeverProduceBindingEvidence) {
  card = {};
  LifecycleJournal journal(paths);
  ASSERT_EQ(journal.recover(), JournalResult::Ok);
  Capture capture(journal);
  ASSERT_EQ(capture.open("/book", 1, {source(), {"server", "account"}, "proof"}), JournalResult::Ok);
  char bytes[4096];
  JournalEntry entry;
  ASSERT_EQ(journal.read(capture.id(), entry, bytes, sizeof(bytes)), JournalResult::Ok);
  OpenCapture output;
  for (size_t length = 0; length < entry.payload.size(); ++length)
    EXPECT_FALSE(Capture::decodeOpen(entry.payload.substr(0, length), output)) << length;
  std::string unknown(entry.payload);
  unknown[3] = '4';
  EXPECT_FALSE(Capture::decodeOpen(unknown, output));
}
TEST(BoundCapture, EveryCloseCutRetainsWholeSourceBoundCheckpoint) {
  card = {};
  LifecycleJournal initial(paths);
  ASSERT_EQ(initial.recover(), JournalResult::Ok);
  Capture capture(initial);
  ASSERT_EQ(capture.open("/book", 1, {source(), {"server", "account"}, "proof"}), JournalResult::Ok);
  Sample sample{};
  sample.observedAt = 100;
  ASSERT_EQ(capture.update(sample, false), JournalResult::Ok);
  const auto seed = card.disk;
  sample.pageEnd = 3;
  sample.observedAt = 200;
  card.events.clear();
  ASSERT_EQ(capture.update(sample, true), JournalResult::Ok);
  const auto steps = card.events.size();
  for (bool eager : {false, true})
    for (size_t cut = 0; cut < steps; ++cut) {
      card = {};
      card.files = card.disk = seed;
      card.eager = eager;
      LifecycleJournal writer(paths);
      ASSERT_EQ(writer.recover(), JournalResult::Ok);
      // A resumed object is deliberately not permitted to invent source binding.
      // Cut the journal checkpoint itself using the exact newly encoded bytes.
      char bytes[4096];
      JournalEntry entry;
      ASSERT_EQ(writer.read(capture.id(), entry, bytes, sizeof(bytes)), JournalResult::Ok);
      std::string next(entry.checkpoint);
      next[4] = 1;
      next[120] = 3;
      next[124] = char(200);
      card.events.clear();
      card.stop = int(cut);
      try {
        writer.checkpoint(capture.id(), next);
      } catch (const PowerCut&) {
      }
      card.restart();
      LifecycleJournal restored(paths);
      ASSERT_EQ(restored.recover(), JournalResult::Ok);
      ASSERT_EQ(restored.read(capture.id(), entry, bytes, sizeof(bytes)), JournalResult::Ok);
      OpenCapture opened;
      ASSERT_TRUE(Capture::decodeOpen(entry.payload, opened));
      EXPECT_EQ(opened.binding.source, source());
      bool closed = false;
      ASSERT_TRUE(Capture::decode(entry.checkpoint, sample, closed));
      EXPECT_EQ(sample.observedAt, closed ? 200 : 100);
      EXPECT_EQ(sample.pageEnd, closed ? 3 : 0);
      EXPECT_EQ(entry.acknowledged, 0);
    }
}
TEST(BoundCapture, UnchangedObservationNeedsNoNewWriteOrNativeIdFromCaller) {
  card = {};
  LifecycleJournal journal(paths);
  ASSERT_EQ(journal.recover(), JournalResult::Ok);
  Capture capture(journal);
  ASSERT_EQ(capture.open("/book", 1, {source(), {"server", "account"}, "proof"}), JournalResult::Ok);
  Sample sample{};
  sample.observedAt = 100;
  ASSERT_EQ(capture.update(sample, false), JournalResult::Ok);
  card.events.clear();
  EXPECT_TRUE(capture.unchanged(sample, false));
  EXPECT_EQ(capture.update(sample, false), JournalResult::Ok);
  EXPECT_TRUE(card.events.empty());
}

TEST(BoundCapture, NativeIdentityClaimRetainsFullScopeSourceAndKindAcrossRestart) {
  card = {};
  LifecycleJournal journal(paths);
  ASSERT_EQ(journal.recover(), JournalResult::Ok);
  Capture capture(journal);
  ASSERT_EQ(capture.open("/book", 1, {source(), {"server-a", "account-a"}, "proof"}), JournalResult::Ok);
  std::array<uint8_t, 16> nativeId{};
  nativeId[0] = 9;
  ASSERT_EQ(capture.identity(IdentityKind::Bookmark, nativeId), JournalResult::Ok);
  const auto nativeOpen = capture.id();
  card.restart();
  LifecycleJournal restored(paths);
  ASSERT_EQ(restored.recover(), JournalResult::Ok);
  uint64_t id = 0;
  ASSERT_EQ(restored.next("native", "local-unbound", nativeOpen, id), JournalResult::Ok);
  std::array<char, 4096> buffer{};
  JournalEntry entry;
  ASSERT_EQ(restored.read(id, entry, buffer.data(), buffer.size()), JournalResult::Ok);
  EXPECT_EQ(entry.document, "native-identity");
  IdentityClaim claim;
  ASSERT_TRUE(IdentityClaimCodec::decode(entry.payload, claim));
  EXPECT_EQ(claim.nativeOpen, nativeOpen);
  EXPECT_EQ(claim.kind, IdentityKind::Bookmark);
  EXPECT_EQ(claim.nativeId, nativeId);
  EXPECT_EQ(claim.source, source());
  EXPECT_EQ(claim.scope.server, "server-a");
  EXPECT_EQ(claim.scope.account, "account-a");
}
TEST(BoundCapture, UnboundAndClosedNativeSessionsCannotClaimExistingRows) {
  card = {};
  LifecycleJournal journal(paths);
  ASSERT_EQ(journal.recover(), JournalResult::Ok);
  std::array<uint8_t, 16> nativeId{};
  nativeId[0] = 9;
  Capture unbound(journal);
  ASSERT_EQ(unbound.open("/book", 1), JournalResult::Ok);
  const auto before = card.files;
  EXPECT_EQ(unbound.identity(IdentityKind::Bookmark, nativeId), JournalResult::Invalid);
  EXPECT_EQ(card.files, before);
  Capture bound(journal);
  ASSERT_EQ(bound.open("/book", 1, {source(), {"server-a", "account-a"}, "proof"}), JournalResult::Ok);
  Sample sample;
  ASSERT_EQ(bound.update(sample, true), JournalResult::Ok);
  const auto closed = card.files;
  EXPECT_EQ(bound.identity(IdentityKind::Highlight, nativeId), JournalResult::Invalid);
  EXPECT_EQ(card.files, closed);
}
TEST(BoundCapture, ClaimScopeIsOwnedRatherThanBorrowedFromTheOpenCaller) {
  card = {};
  LifecycleJournal journal(paths);
  ASSERT_EQ(journal.recover(), JournalResult::Ok);
  Capture capture(journal);
  std::string server = "server-a", account = "account-a";
  ASSERT_EQ(capture.open("/book", 1, {source(), {server, account}, "proof"}), JournalResult::Ok);
  server.assign(server.size(), 'x');
  account.assign(account.size(), 'y');
  std::array<uint8_t, 16> nativeId{};
  nativeId[0] = 9;
  ASSERT_EQ(capture.identity(IdentityKind::Highlight, nativeId), JournalResult::Ok);
  uint64_t id = 0;
  ASSERT_EQ(journal.next("native", "local-unbound", capture.id(), id), JournalResult::Ok);
  std::array<char, 4096> buffer{};
  JournalEntry entry;
  ASSERT_EQ(journal.read(id, entry, buffer.data(), buffer.size()), JournalResult::Ok);
  IdentityClaim claim;
  ASSERT_TRUE(IdentityClaimCodec::decode(entry.payload, claim));
  EXPECT_EQ(claim.scope.server, "server-a");
  EXPECT_EQ(claim.scope.account, "account-a");
}
TEST(BoundCapture, ZeroUnknownKindAndCapacityFailuresKeepIdentityUnclaimed) {
  card = {};
  LifecycleJournal journal(paths, {256 * 1024, 1});
  ASSERT_EQ(journal.recover(), JournalResult::Ok);
  Capture capture(journal);
  ASSERT_EQ(capture.open("/book", 1, {source(), {"server-a", "account-a"}, "proof"}), JournalResult::Ok);
  std::array<uint8_t, 16> nativeId{};
  EXPECT_EQ(capture.identity(IdentityKind::Bookmark, nativeId), JournalResult::Invalid);
  nativeId[0] = 9;
  EXPECT_EQ(capture.identity(static_cast<IdentityKind>(2), nativeId), JournalResult::Invalid);
  const auto original = card.files;
  EXPECT_EQ(capture.identity(IdentityKind::Bookmark, nativeId), JournalResult::Capacity);
  EXPECT_EQ(card.files, original);
}
TEST(BoundCapture, IdentityFramingRejectsTruncationUnknownFieldsAndMissingSource) {
  IdentityClaim input;
  input.scope = {"server-a", "account-a"};
  input.source = source();
  input.nativeOpen = 1;
  input.nativeId[0] = 9;
  std::array<char, IdentityClaimCodec::MaxBytes> buffer{};
  std::string_view bytes;
  ASSERT_TRUE(IdentityClaimCodec::encode(input, buffer.data(), buffer.size(), bytes));
  IdentityClaim output;
  for (size_t length = 0; length < bytes.size(); ++length)
    EXPECT_FALSE(IdentityClaimCodec::decode(bytes.substr(0, length), output));
  buffer[13] = 1;
  EXPECT_FALSE(IdentityClaimCodec::decode(bytes, output));
  buffer[13] = 0;
  std::memset(buffer.data() + 64, 0, 32);
  EXPECT_FALSE(IdentityClaimCodec::decode(bytes, output));
}
TEST(BoundCapture, StandaloneIdentityClaimRejectsChangedProvenanceBytes) {
  IdentityClaim input;
  input.scope = {"server-a", "account-a"};
  input.source = source();
  input.nativeOpen = 1;
  input.nativeId[0] = 9;
  std::array<char, IdentityClaimCodec::MaxBytes> buffer{};
  std::string_view bytes;
  ASSERT_TRUE(IdentityClaimCodec::encode(input, buffer.data(), buffer.size(), bytes));
  buffer[4] ^= 64;  // Still a nonzero open ID; integrity must cover provenance too.
  IdentityClaim output;
  EXPECT_FALSE(IdentityClaimCodec::decode(bytes, output));
}
TEST(BoundCapture, InspectionIsAtomicClosedEvidenceWithoutAReadingVisit) {
  card = {};
  LifecycleJournal journal(paths);
  ASSERT_EQ(journal.recover(), JournalResult::Ok);
  Capture capture(journal);
  Sample sample{};
  sample.pageBegin = sample.pageEnd = 7;
  ASSERT_EQ(capture.inspect("/book.epub", 1, {source(), {"server", "account"}, "proof"}, sample), JournalResult::Ok);
  char bytes[4096];
  JournalEntry entry;
  ASSERT_EQ(journal.read(capture.id(), entry, bytes, sizeof(bytes)), JournalResult::Ok);
  EXPECT_EQ(entry.adapter, "server");
  EXPECT_EQ(entry.owner, "account");
  OpenCapture open;
  ASSERT_TRUE(Capture::decodeOpen(entry.payload, open));
  EXPECT_TRUE(open.inspection);
  EXPECT_TRUE(open.bound);
  bool closed = false;
  ASSERT_TRUE(Capture::decode(entry.checkpoint, sample, closed));
  EXPECT_TRUE(closed);
  EXPECT_EQ(sample.nativeOpen, capture.id());
  EXPECT_EQ(sample.observedAt, 0);
  EXPECT_EQ(sample.pageBegin, sample.pageEnd);
  EXPECT_FALSE(sample.hasStats);
}
TEST(BoundCapture, InspectionCannotInventPageHistoryOrReadingTime) {
  card = {};
  LifecycleJournal journal(paths);
  ASSERT_EQ(journal.recover(), JournalResult::Ok);
  const CaptureBinding binding{source(), {"server", "account"}, "proof"};
  for (unsigned field = 0; field < 4; ++field) {
    Capture capture(journal);
    Sample sample{};
    if (field == 0) sample.pageEnd = 1;
    if (field == 1) sample.sessionSeconds = 1;
    if (field == 2) sample.forwardTurns = 1;
    if (field == 3) sample.hasStats = true;
    EXPECT_EQ(capture.inspect("/book", 1, binding, sample), JournalResult::Invalid);
  }
  EXPECT_EQ(journal.pending(), 0);
}
