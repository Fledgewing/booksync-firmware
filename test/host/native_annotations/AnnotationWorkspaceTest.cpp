// SPDX-License-Identifier: GPL-3.0-or-later
#include <HalStorage.h>
#include <gtest/gtest.h>
#include <openssl/sha.h>

#include <cstring>
#include <memory>
#include <vector>

#include "booksync/server/bookorbit/AnnotationWorkspaceSD.h"
using namespace booksync;
using namespace booksync::server;
using namespace booksync::storage;
namespace {
constexpr ScopeView scope{"server-a", "account-a"};
constexpr AnnotationKind kind = AnnotationKind::Bookmark;
class Login final : public AuthAdapter {
 public:
  AuthCapabilities authCapabilities() const override { return {false, true, false, false}; }
  AuthResult restoreLogin(const CredentialCapture&) override { return {AuthError::None, 42}; }
  AuthError removeLogin(LoginKind) override { return AuthError::None; }
};
class Native final : public AnnotationNative, public AnnotationProjection, public AnnotationRecordReader {
 public:
  bool closed = true, available = true, enabled = true, current = true;
  size_t snapshotCount = 0, projected = 0, knownCount = 0, rowCount = 2;
  std::vector<AnnotationOp> projectedOps;
  uint32_t issued = 0;
  AnnotationRecord record;
  AnnotationProjection& projection(AnnotationKind) override { return *this; }
  bool annotationAdmitted() const override { return closed; }
  bool annotationEnabled() const override { return enabled; }
  bool annotationLegacyEnabled() const override { return true; }
  bool annotationSnapshotCurrent(AnnotationKind, uint64_t generation) const override {
    return current && generation == 9;
  }
  bool snapshot(AnnotationKind, const JournalEntry&, AnnotationSnapshot& out) override {
    ++snapshotCount;
    out.state.rows = uint32_t(rowCount);
    out.state.flags = 63;
    out.state.nativeGeneration = 9;
    out.rows = static_cast<AnnotationRecordReader*>(this);
    return true;
  }
  const AnnotationRecord* at(size_t i) override {
    if (i >= rowCount) return nullptr;
    record = {};
    record.nativeId[0] = uint8_t(i + 100);
    record.origin = AnnotationOrigin::Native;
    record.change.row.datetime = "2026-11-28 10:00:00";
    record.change.row.start = "/native/raw/locator";
    record.change.row.format = "xpointer";
    return &record;
  }
  bool issue(std::array<uint8_t, 16>& id) override {
    ++issued;
    id[0] = uint8_t(issued);
    id[1] = uint8_t(issued >> 8);
    return true;
  }
  bool resolve(AnnotationKind, const AnnotationChange& change, std::array<uint8_t, 16>& id) override {
    id = {};
    const auto path = "/projected-" + std::to_string(change.row.serverId);
    if (card.files.contains(path)) std::memcpy(id.data(), card.files.at(path).data(), id.size());
    return true;
  }
  bool project(const AnnotationRecord& incoming, uint64_t generation, bool& applied) override {
    ++projected;
    EXPECT_EQ(generation, 9U);
    if (!available || !current) return false;
    projectedOps.push_back(incoming.change.op);
    const auto path = "/projected-" + std::to_string(incoming.change.row.serverId);
    if (card.files.contains(path))
      EXPECT_EQ(card.files.at(path), std::string(reinterpret_cast<const char*>(incoming.nativeId.data()), 16));
    card.files[path] = std::string(reinterpret_cast<const char*>(incoming.nativeId.data()), 16);
    applied = Storage.syncFilesystem();
    return applied;
  }
  bool known(const AnnotationSpoolBinding&) override {
    ++knownCount;
    return true;
  }
};
class AnnotationWorkspaceTest : public testing::Test {
 protected:
  Login login;
  Account account{login};
  Native native;
  SourceIdentity source{{{1}}, {{2}}, {}};
  std::optional<SourceFile> file;
  std::array<char, AnnotationRecordCodec::MaxBytes> scratch{}, intentScratch{};
  std::array<char, 4096> journalScratch{};
  LifecycleJournal journal{{"/native", "/native.tmp", "/native.bak"}};
  JournalEntry entry;
  MatchCheckpoint match;
  std::unique_ptr<AnnotationWorkspaceSD> workspace;
  AnnotationChange change;
  void SetUp() override {
    card = {};
    constexpr std::string_view bytes = "synthetic edition";
    card.files["/book.epub"] = bytes;
    card.disk = card.files;
    SHA256(reinterpret_cast<const uint8_t*>(bytes.data()), bytes.size(), source.revision.bytes.data());
    file.emplace(
        BindingView{scope, {}, "/book.epub", source}, [](void* c) { return static_cast<Native*>(c)->closed; }, &native);
    CredentialCapture credential;
    char secret[] = "synthetic";
    ASSERT_TRUE(credential.capture(LoginKind::Sync, "synthetic-origin", "synthetic-user", secret, sizeof(secret) - 1));
    ASSERT_EQ(account.restoreLogin(credential, account.snapshot().ticket), AuthError::None);
    ASSERT_EQ(journal.recover(), JournalResult::Ok);
    reader::Capture capture(journal);
    ASSERT_EQ(capture.open("/book.epub", 1, {source, scope, "opaque"}), JournalResult::Ok);
    ASSERT_EQ(capture.update({}, true), JournalResult::Ok);
    ASSERT_EQ(journal.read(capture.id(), entry, journalScratch.data(), journalScratch.size()), JournalResult::Ok);
    entry.adapter = scope.server;
    entry.owner = scope.account;
    entry.id = 900;
    match.source = source;
    change.row.serverId = 71;
    change.row.version = 3;
    change.row.start = "/remote/raw/locator";
    change.row.format = "xpointer";
    change.row.datetime = "2026-11-28 11:00:00";
    restore();
    card.maxHandles = card.handles;
  }
  void restore() {
    workspace = std::make_unique<AnnotationWorkspaceSD>(account, scope, *file, native, "/workspace", scratch.data(),
                                                        intentScratch.data(), scratch.size());
  }
  bool begin() {
    AnnotationCapture out;
    return workspace->begin(entry, match, out);
  }
  bool stage() {
    AnnotationProgress progress;
    AnnotationPending pending;
    return workspace->load(kind, progress, pending) &&
           workspace->stage(kind, {MatchResult::Ok, &change, 1}, {uint32_t(native.rowCount), true});
  }
  bool apply(AnnotationApplied& out) {
    AnnotationProgress progress;
    AnnotationPending pending;
    return workspace->load(kind, progress, pending) && workspace->apply(kind, pending, out);
  }
};
TEST_F(AnnotationWorkspaceTest, CaptureIsImmutableAndRestartDoesNotRecaptureOrAdvanceBeforeAcknowledgement) {
  ASSERT_TRUE(begin());
  ASSERT_EQ(native.snapshotCount, 2U);
  ASSERT_TRUE(stage());
  restore();
  ASSERT_TRUE(begin());
  EXPECT_EQ(native.snapshotCount, 2U);
  AnnotationApplied applied;
  ASSERT_TRUE(apply(applied));
  ASSERT_EQ(applied.count, 1U);
  ASSERT_NE(applied.reader->at(0), nullptr);
  EXPECT_TRUE(applied.reader->at(0)->applied);
  EXPECT_FALSE(applied.reader->at(0)->verified);
  restore();
  ASSERT_TRUE(begin());
  ASSERT_TRUE(apply(applied));
  EXPECT_EQ(native.projected, 1U);
  EXPECT_EQ(native.issued, 1U);
  ASSERT_TRUE(workspace->finish(kind, {2, true}));
  restore();
  ASSERT_TRUE(begin());
  AnnotationProgress progress;
  AnnotationPending pending;
  ASSERT_TRUE(workspace->load(kind, progress, pending));
  EXPECT_TRUE(progress.done);
  EXPECT_EQ(progress.cursor, 2U);
  EXPECT_FALSE(pending.exists);
}
TEST_F(AnnotationWorkspaceTest, PendingReaderSurvivesApplicationsAndReceiptReadsUsingTwoBuffers) {
  ASSERT_TRUE(begin());
  ASSERT_TRUE(stage());
  AnnotationProgress progress;
  AnnotationPending pending;
  ASSERT_TRUE(workspace->load(kind, progress, pending));
  AnnotationApplied applied;
  ASSERT_TRUE(workspace->apply(kind, pending, applied));
  EXPECT_EQ(pending.reader->at(0)->row.start, change.row.start);
  EXPECT_EQ(applied.reader->at(0)->change->row.start, change.row.start);
  EXPECT_EQ(pending.reader->at(0)->row.version, change.row.version);
  EXPECT_EQ(card.maxHandles, 1);
}
TEST_F(AnnotationWorkspaceTest, ApplicationsUseAddEditDeleteOrderWhileReceiptsKeepReplyOrder) {
  ASSERT_TRUE(begin());
  AnnotationProgress progress;
  AnnotationPending pending;
  ASSERT_TRUE(workspace->load(kind, progress, pending));
  std::array<AnnotationChange, 3> rows{change, change, change};
  rows[0].op = AnnotationOp::Delete;
  rows[1].op = AnnotationOp::Edit;
  rows[1].row.serverId = 72;
  rows[2].op = AnnotationOp::Add;
  rows[2].row.serverId = 73;
  ASSERT_TRUE(workspace->stage(kind, {MatchResult::Ok, rows.data(), rows.size()}, {2, true}));
  AnnotationApplied applied;
  ASSERT_TRUE(apply(applied));
  EXPECT_EQ(native.projectedOps,
            (std::vector<AnnotationOp>{AnnotationOp::Add, AnnotationOp::Edit, AnnotationOp::Delete}));
  ASSERT_EQ(applied.count, rows.size());
  for (size_t i = 0; i < rows.size(); ++i) {
    const auto* receipt = applied.reader->at(i);
    ASSERT_NE(receipt, nullptr);
    EXPECT_EQ(receipt->change->op, rows[i].op);
    EXPECT_EQ(receipt->change->row.serverId, rows[i].row.serverId);
  }
}
TEST_F(AnnotationWorkspaceTest, EmptyOutgoingRoundsOmitKeysAfterFirstRoundEvenWithZeroCursor) {
  native.rowCount = 0;
  ASSERT_TRUE(begin());
  AnnotationProgress progress;
  AnnotationPending pending;
  ASSERT_TRUE(workspace->load(kind, progress, pending));
  AnnotationBatch batch;
  ASSERT_TRUE(workspace->batch(kind, 0, batch));
  EXPECT_TRUE(batch.keysIncluded);
  ASSERT_TRUE(workspace->finish(kind, {0, false}));
  restore();
  ASSERT_TRUE(begin());
  ASSERT_TRUE(workspace->load(kind, progress, pending));
  ASSERT_TRUE(workspace->batch(kind, 0, batch));
  EXPECT_FALSE(batch.keysIncluded);
  EXPECT_EQ(batch.count, 0U);
  ASSERT_TRUE(workspace->finish(kind, {0, true}));
}
TEST_F(AnnotationWorkspaceTest, AcknowledgedPendingRoundCanExchangeTheNextFrozenBatchInTheSamePhaseCall) {
  native.rowCount = 33;
  ASSERT_TRUE(begin());
  AnnotationProgress progress;
  AnnotationPending pending;
  ASSERT_TRUE(workspace->load(kind, progress, pending));
  AnnotationBatch batch;
  ASSERT_TRUE(workspace->batch(kind, 0, batch));
  EXPECT_EQ(batch.count, 16U);
  EXPECT_FALSE(batch.last);
  ASSERT_TRUE(workspace->stage(kind, {MatchResult::Ok, &change, 1}, {16, false}));
  AnnotationApplied applied;
  ASSERT_TRUE(apply(applied));
  ASSERT_TRUE(workspace->finish(kind, {16, false}));
  ASSERT_TRUE(workspace->batch(kind, 16, batch));
  EXPECT_EQ(batch.count, 16U);
  EXPECT_FALSE(batch.last);
  EXPECT_FALSE(batch.keysIncluded);
  ASSERT_NE(batch.rowReader->at(0), nullptr);
  EXPECT_EQ(batch.rowReader->at(0)->start, "/native/raw/locator");
  ASSERT_TRUE(workspace->stage(kind, {MatchResult::Ok, &change, 1}, {32, false}));
}
TEST_F(AnnotationWorkspaceTest, FailedNativePublicationAndRevocationDoNotAdvance) {
  ASSERT_TRUE(begin());
  ASSERT_TRUE(stage());
  native.available = false;
  AnnotationApplied applied;
  EXPECT_FALSE(apply(applied));
  EXPECT_FALSE(workspace->finish(kind, {2, true}));
  native.closed = false;
  EXPECT_FALSE(apply(applied));
  native.closed = true;
  native.available = true;
  ASSERT_TRUE(apply(applied));
}
TEST_F(AnnotationWorkspaceTest, LiveDisableRetainsFrozenCaptureAndFinishesAlreadyStagedApplication) {
  ASSERT_TRUE(begin());
  ASSERT_TRUE(stage());
  native.enabled = false;
  AnnotationCapture capture;
  ASSERT_TRUE(workspace->begin(entry, match, capture));
  EXPECT_FALSE(capture.enabled);
  EXPECT_EQ(native.snapshotCount, 2U);
  AnnotationApplied applied;
  ASSERT_TRUE(apply(applied));
  ASSERT_TRUE(workspace->finish(kind, {2, true}));
}
TEST_F(AnnotationWorkspaceTest, NewerNativeGenerationCannotProveCompleteKeysOrApplyAnOlderReply) {
  ASSERT_TRUE(begin());
  ASSERT_TRUE(stage());
  native.current = false;
  AnnotationCapture capture;
  ASSERT_TRUE(workspace->begin(entry, match, capture));
  EXPECT_FALSE(capture.native);
  EXPECT_TRUE(capture.closed);
  EXPECT_TRUE(capture.present);
  AnnotationApplied applied;
  EXPECT_FALSE(apply(applied));
  EXPECT_FALSE(workspace->finish(kind, {2, true}));
}
TEST_F(AnnotationWorkspaceTest, SameRoutingPathNeverAdoptsAnotherDocumentOrRevisionOrAccount) {
  ASSERT_TRUE(begin());
  entry.document = "other-document";
  EXPECT_FALSE(begin());
  entry.document = {};
  source.revision.bytes[0] ^= 1;
  match.source = source;
  EXPECT_FALSE(begin());
  source.revision.bytes[0] ^= 1;
  match.source = source;
  entry.owner = "other-account";
  EXPECT_FALSE(begin());
}
TEST_F(AnnotationWorkspaceTest, FinishRequiresTheEntirePendingApplicationAndExactNextCursor) {
  ASSERT_TRUE(begin());
  ASSERT_TRUE(stage());
  AnnotationProgress progress;
  AnnotationPending pending;
  ASSERT_TRUE(workspace->load(kind, progress, pending));
  EXPECT_FALSE(workspace->finish(kind, pending.next));
  AnnotationApplied applied;
  ASSERT_TRUE(workspace->apply(kind, pending, applied));
  EXPECT_FALSE(workspace->finish(kind, {1, true}));
  ASSERT_TRUE(workspace->finish(kind, pending.next));
}
struct RemoteRows final : AnnotationChangeReader {
  AnnotationChange row;
  std::string text;
  explicit RemoteRows(size_t textBytes) : text(textBytes, 't') {}
  const AnnotationChange* at(size_t i) override {
    if (i >= 600) return nullptr;
    row = {};
    row.row.serverId = i + 1;
    row.row.version = 1;
    row.row.datetime = "2026-11-28 11:00:00";
    row.row.start = "/remote/raw/locator";
    row.row.format = "future-format";
    row.row.text = text;
    return &row;
  }
};
TEST_F(AnnotationWorkspaceTest, EntireSixHundredFullTextReplyIsDurableBeforeAnyNativeMutation) {
  ASSERT_TRUE(begin());
  AnnotationProgress progress;
  AnnotationPending pending;
  ASSERT_TRUE(workspace->load(kind, progress, pending));
  RemoteRows rows{10000};
  ASSERT_TRUE(workspace->stage(kind, {MatchResult::Ok, nullptr, 600, false, &rows}, {2, true}));
  EXPECT_EQ(native.projected, 0U);
  restore();
  ASSERT_TRUE(begin());
  ASSERT_TRUE(workspace->load(kind, progress, pending));
  ASSERT_EQ(pending.count, 600U);
  for (size_t i = 0; i < pending.count; ++i) {
    const auto* row = pending.reader->at(i);
    ASSERT_NE(row, nullptr);
    EXPECT_EQ(row->row.serverId, i + 1);
    EXPECT_EQ(row->row.text, rows.text);
    EXPECT_EQ(row->row.format, "future-format");
  }
  EXPECT_FALSE(workspace->finish(kind, pending.next));
}
TEST_F(AnnotationWorkspaceTest, SixHundredApplicationsAndReceiptsStreamAcrossRestartWithoutDuplicates) {
  ASSERT_TRUE(begin());
  AnnotationProgress progress;
  AnnotationPending pending;
  ASSERT_TRUE(workspace->load(kind, progress, pending));
  RemoteRows rows{0};
  ASSERT_TRUE(workspace->stage(kind, {MatchResult::Ok, nullptr, 600, false, &rows}, {2, true}));
  AnnotationApplied applied;
  ASSERT_TRUE(apply(applied));
  ASSERT_EQ(applied.count, 600U);
  for (size_t i = 0; i < applied.count; ++i) {
    const auto* receipt = applied.reader->at(i);
    ASSERT_NE(receipt, nullptr);
    EXPECT_EQ(receipt->change->row.serverId, i + 1);
    EXPECT_TRUE(receipt->applied);
  }
  restore();
  ASSERT_TRUE(begin());
  ASSERT_TRUE(apply(applied));
  EXPECT_EQ(native.issued, 600U);
  EXPECT_EQ(native.projected, 600U);
  ASSERT_TRUE(workspace->finish(kind, {2, true}));
}
TEST_F(AnnotationWorkspaceTest, EveryStageApplicationAndCursorPublicationCutRetainsRecoverableWork) {
  ASSERT_TRUE(begin());
  const auto initial = card;
  auto operation = [&] {
    AnnotationProgress progress;
    AnnotationPending pending;
    if (!workspace->load(kind, progress, pending)) return false;
    if (progress.done) return true;
    if (!pending.exists && !stage()) return false;
    AnnotationApplied applied;
    return apply(applied) && workspace->finish(kind, {2, true});
  };
  card.events.clear();
  ASSERT_TRUE(operation());
  const auto events = card.events.size();
  for (const bool eager : {false, true}) {
    for (size_t cut = 0; cut < events; ++cut) {
      SCOPED_TRACE(cut);
      card = initial;
      card.eager = eager;
      native.projected = native.issued = 0;
      restore();
      ASSERT_TRUE(begin());
      card.events.clear();
      card.stop = int(cut);
      try {
        operation();
      } catch (const PowerCut&) {
      }
      card.restart();
      restore();
      ASSERT_TRUE(begin());
      // A backup-only/ambiguous publication may conservatively defer. It must
      // never report a completed round without its durable native application.
      const bool completed = operation();
      if (completed) EXPECT_TRUE(card.files.contains("/projected-71"));
      if (card.files.contains("/projected-71")) {
        EXPECT_EQ(card.files.at("/projected-71").size(), 16U);
      }
      EXPECT_EQ(card.handles, 0);
    }
  }
}
}  // namespace
