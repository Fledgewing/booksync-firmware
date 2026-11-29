// SPDX-License-Identifier: GPL-3.0-or-later
#include <HalStorage.h>
#include <gtest/gtest.h>

#include "booksync/server/bookorbit/NativeAnnotationLedger.h"

using namespace booksync;
namespace {
struct NativeAnnotationLedgerTest : testing::Test {
  server::NativeAnnotationLedgerKey key;
  storage::Revision before{}, after{}, changed{};
  std::array<uint8_t, 16> id{};
  bool admitted = true;
  static bool admit(void* p) { return static_cast<NativeAnnotationLedgerTest*>(p)->admitted; }
  void SetUp() override {
    card = {};
    key.scope = {"server-token", "account-token"};
    key.source.book.bytes[0] = 1;
    key.source.edition.bytes[0] = 2;
    key.source.revision.bytes[0] = 3;
    key.document = "document-token";
    key.kind = server::AnnotationKind::Bookmark;
    before.bytes[0] = 4;
    after.bytes[0] = 5;
    changed.bytes[0] = 6;
    id[0] = 7;
  }
  server::NativeAnnotationLedger file() { return {{"/ledger", "/ledger.tmp", "/ledger.bak"}, key, admit, this}; }
  void observe() {
    server::NativeAnnotationLedgerValue value;
    ASSERT_TRUE(file().observe(before, value));
    EXPECT_EQ(value.generation, 1U);
  }
};
TEST_F(NativeAnnotationLedgerTest, InitialClosedObservationCreatesOneStableGeneration) {
  server::NativeAnnotationLedgerValue value;
  EXPECT_EQ(file().load(value), server::NativeAnnotationLedgerLoad::Missing);
  ASSERT_TRUE(file().observe(before, value));
  EXPECT_EQ(value.generation, 1U);
  EXPECT_EQ(value.before, before);
  EXPECT_EQ(value.after, before);
  EXPECT_FALSE(value.pending);
  EXPECT_FALSE(value.known);
  const auto original = card.files;
  ASSERT_TRUE(file().observe(before, value));
  EXPECT_EQ(value.generation, 1U);
  EXPECT_EQ(card.files, original);
}
TEST_F(NativeAnnotationLedgerTest, UnknownNativeChangesAdvanceGenerationAndRetainKnownHistory) {
  observe();
  ASSERT_TRUE(file().markKnown());
  server::NativeAnnotationLedgerValue value;
  ASSERT_TRUE(file().observe(changed, value));
  EXPECT_EQ(value.generation, 2U);
  EXPECT_EQ(value.before, changed);
  EXPECT_EQ(value.after, changed);
  EXPECT_TRUE(value.known);
  EXPECT_EQ(value.target, (std::array<uint8_t, 16>{}));
}
TEST_F(NativeAnnotationLedgerTest, PreparedNativeWriteIsBoundToTheCurrentHashAndGeneration) {
  observe();
  const auto stable = card.files;
  EXPECT_FALSE(file().prepare(id, 2, before, after));
  EXPECT_FALSE(file().prepare(id, 1, changed, after));
  EXPECT_EQ(card.files, stable);
  ASSERT_TRUE(file().prepare(id, 1, before, after));
  server::NativeAnnotationLedgerValue value;
  ASSERT_EQ(file().load(value), server::NativeAnnotationLedgerLoad::Ready);
  EXPECT_TRUE(value.pending);
  EXPECT_EQ(value.target, id);
  EXPECT_EQ(value.before, before);
  EXPECT_EQ(value.after, after);
  EXPECT_EQ(value.generation, 1U);
}
TEST_F(NativeAnnotationLedgerTest, PendingWritesCannotBecomeUserChangesOrDifferentTransactions) {
  observe();
  ASSERT_TRUE(file().prepare(id, 1, before, after));
  const auto pending = card.files;
  server::NativeAnnotationLedgerValue value;
  EXPECT_FALSE(file().observe(before, value));
  EXPECT_FALSE(file().observe(after, value));
  EXPECT_FALSE(file().observe(changed, value));
  auto other = id;
  ++other[0];
  EXPECT_FALSE(file().prepare(other, 1, before, after));
  EXPECT_FALSE(file().prepare(id, 1, before, changed));
  EXPECT_FALSE(file().markKnown());
  EXPECT_EQ(card.files, pending);
}
TEST_F(NativeAnnotationLedgerTest, NativeCompletionPreservesUserGenerationAndReplaysExactly) {
  observe();
  ASSERT_TRUE(file().prepare(id, 1, before, after));
  const auto pending = card.files;
  EXPECT_FALSE(file().finish(id, 1, before));
  auto other = id;
  ++other[0];
  EXPECT_FALSE(file().finish(other, 1, after));
  EXPECT_EQ(card.files, pending);
  ASSERT_TRUE(file().finish(id, 1, after));
  server::NativeAnnotationLedgerValue value;
  ASSERT_EQ(file().load(value), server::NativeAnnotationLedgerLoad::Ready);
  EXPECT_FALSE(value.pending);
  EXPECT_EQ(value.before, after);
  EXPECT_EQ(value.after, after);
  EXPECT_EQ(value.generation, 1U);
  EXPECT_EQ(value.target, id);
  const auto complete = card.files;
  ASSERT_TRUE(file().finish(id, 1, after));
  EXPECT_FALSE(file().finish(other, 1, after));
  EXPECT_EQ(card.files, complete);
}
TEST_F(NativeAnnotationLedgerTest, EmptyNativeFileObservationIsDistinctFromAbsentNativeFile) {
  server::NativeAnnotationLedgerValue value;
  ASSERT_TRUE(file().observe({}, value));
  EXPECT_EQ(value.generation, 1U);
  ASSERT_TRUE(file().observe(before, value));
  EXPECT_EQ(value.generation, 2U);
  ASSERT_TRUE(file().observe({}, value));
  EXPECT_EQ(value.generation, 3U);
}
TEST_F(NativeAnnotationLedgerTest, ScopeSourceKindAndDocumentAreAllAuthority) {
  observe();
  const auto original = key;
  const auto stable = card.files;
  for (int mismatch = 0; mismatch < 7; ++mismatch) {
    key = original;
    if (mismatch == 0) key.scope.server = "other-server-token";
    if (mismatch == 1) key.scope.account = "other-account-token";
    if (mismatch == 2) ++key.source.book.bytes[0];
    if (mismatch == 3) ++key.source.edition.bytes[0];
    if (mismatch == 4) ++key.source.revision.bytes[0];
    if (mismatch == 5) key.kind = server::AnnotationKind::Highlight;
    if (mismatch == 6) key.document = "other-document-token";
    server::NativeAnnotationLedgerValue value;
    EXPECT_EQ(file().load(value), server::NativeAnnotationLedgerLoad::Conflict);
    EXPECT_FALSE(file().observe(before, value));
    EXPECT_EQ(card.files, stable);
  }
}
TEST_F(NativeAnnotationLedgerTest, PendingBackupRecoveryRequiresBeforeOrAfterNativeBytes) {
  observe();
  ASSERT_TRUE(file().prepare(id, 1, before, after));
  card.files["/ledger.bak"] = card.files.at("/ledger");
  card.files.erase("/ledger");
  const auto retained = card.files;
  EXPECT_FALSE(file().recover(changed));
  EXPECT_EQ(card.files, retained);
  ASSERT_TRUE(file().recover(after));
  server::NativeAnnotationLedgerValue value;
  ASSERT_EQ(file().load(value), server::NativeAnnotationLedgerLoad::Ready);
  EXPECT_TRUE(value.pending);
}
TEST_F(NativeAnnotationLedgerTest, UnknownCurrentAndBackupOnlyNeverAuthorizeBlindObservation) {
  observe();
  const auto stable = card.files.at("/ledger");
  card.files["/ledger.bak"] = stable;
  card.files["/ledger"][8] ^= 1;
  server::NativeAnnotationLedgerValue value;
  EXPECT_EQ(file().load(value), server::NativeAnnotationLedgerLoad::Unreadable);
  EXPECT_FALSE(file().recover(before));
  card.files.erase("/ledger");
  EXPECT_EQ(file().load(value), server::NativeAnnotationLedgerLoad::Unreadable);
  EXPECT_FALSE(file().observe(before, value));
}
TEST_F(NativeAnnotationLedgerTest, RevokedAdmissionCreatesNoFilesAndCannotAdvancePendingState) {
  admitted = false;
  server::NativeAnnotationLedgerValue value;
  EXPECT_FALSE(file().observe(before, value));
  EXPECT_TRUE(card.files.empty());
  admitted = true;
  observe();
  ASSERT_TRUE(file().prepare(id, 1, before, after));
  const auto pending = card.files;
  admitted = false;
  EXPECT_FALSE(file().finish(id, 1, after));
  EXPECT_EQ(card.files, pending);
}

TEST_F(NativeAnnotationLedgerTest, AbsentFileDeletionStillNeedsAnIndependentTargetAndDurableTransaction) {
  server::NativeAnnotationLedgerValue value;
  ASSERT_TRUE(file().observe({}, value));
  EXPECT_FALSE(file().finish({}, 1, {}));
  ASSERT_TRUE(file().prepare(id, 1, {}, {}));
  ASSERT_TRUE(file().finish(id, 1, {}));
  ASSERT_EQ(file().load(value), server::NativeAnnotationLedgerLoad::Ready);
  EXPECT_FALSE(value.pending);
  EXPECT_EQ(value.generation, 1U);
  EXPECT_EQ(value.target, id);
}
TEST_F(NativeAnnotationLedgerTest, UserGenerationExhaustionDefersWithoutWrappingOrLosingHistory) {
  observe();
  auto& bytes = card.files.at("/ledger");
  for (size_t i = 0; i < 8; ++i) bytes[20 + i] = char((UINT64_MAX - 1) >> (8 * i));
  uint32_t sum = 2166136261U;
  for (size_t i = 12; i < bytes.size(); ++i) sum = (sum ^ uint8_t(bytes[i])) * 16777619U;
  for (size_t i = 0; i < 4; ++i) bytes[8 + i] = char(sum >> (8 * i));
  const auto retained = card.files;
  server::NativeAnnotationLedgerValue value;
  ASSERT_EQ(file().load(value), server::NativeAnnotationLedgerLoad::Ready);
  ASSERT_EQ(value.generation, UINT64_MAX - 1);
  EXPECT_FALSE(file().observe(changed, value));
  EXPECT_EQ(card.files, retained);
}
TEST_F(NativeAnnotationLedgerTest, EveryPublicationCutKeepsUserAndWorkerGenerationsDistinct) {
  for (bool eager : {false, true}) {
    for (int phase = 0; phase < 5; ++phase) {
      card = {};
      card.eager = eager;
      if (phase) observe();
      if (phase == 3) ASSERT_TRUE(file().prepare(id, 1, before, after));
      const auto baseline = card;
      auto perform = [&] {
        server::NativeAnnotationLedgerValue value;
        if (phase == 0) return file().observe(before, value);
        if (phase == 1) return file().observe(changed, value);
        if (phase == 2) return file().prepare(id, 1, before, after);
        if (phase == 3) return file().finish(id, 1, after);
        return file().markKnown();
      };
      card.events.clear();
      ASSERT_TRUE(perform());
      const auto events = card.events.size();
      ASSERT_GT(events, 20U);
      for (size_t cut = 0; cut < events; ++cut) {
        SCOPED_TRACE(testing::Message() << "eager=" << eager << " phase=" << phase << " cut=" << cut);
        card = baseline;
        card.events.clear();
        card.stop = static_cast<int>(cut);
        try {
          (void)perform();
        } catch (const PowerCut&) {
        }
        card.restart();
        server::NativeAnnotationLedgerValue value;
        auto status = file().load(value);
        if (status == server::NativeAnnotationLedgerLoad::Unreadable && !card.files.contains("/ledger"))
          ASSERT_TRUE(file().recover(phase == 1 ? changed : phase == 3 ? after : before));
        ASSERT_TRUE(perform());
        ASSERT_EQ(file().load(value), server::NativeAnnotationLedgerLoad::Ready);
        EXPECT_EQ(value.generation, phase == 1 ? 2U : 1U);
        EXPECT_EQ(value.pending, phase == 2);
        EXPECT_EQ(value.known, phase == 4);
        EXPECT_EQ(card.handles, 0);
      }
    }
  }
}

TEST_F(NativeAnnotationLedgerTest, TombstoneRetirementIsNotReplayedAsAnOrdinaryProjection) {
  observe();
  ASSERT_TRUE(file().prepare(id, 1, before, after, true));
  server::NativeAnnotationLedgerValue value;
  ASSERT_EQ(file().load(value), server::NativeAnnotationLedgerLoad::Ready);
  EXPECT_TRUE(value.retireDeletion);
  const auto pending = card.files;
  EXPECT_FALSE(file().prepare(id, 1, before, after));
  EXPECT_EQ(card.files, pending);
  ASSERT_TRUE(file().finish(id, 1, after));
  ASSERT_EQ(file().load(value), server::NativeAnnotationLedgerLoad::Ready);
  EXPECT_FALSE(value.pending);
  EXPECT_TRUE(value.retireDeletion);
  ASSERT_TRUE(file().observe(changed, value));
  EXPECT_FALSE(value.retireDeletion);
}
}  // namespace
