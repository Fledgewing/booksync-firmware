// SPDX-License-Identifier: GPL-3.0-or-later
#include <HalStorage.h>
#include <gtest/gtest.h>

#include <array>
#include <cstring>

#include "booksync/server/bookorbit/AnnotationReplica.h"

using namespace booksync;
namespace {
struct NativeAnnotationReplicaTest : testing::Test {
  std::array<char, server::AnnotationRecordCodec::MaxBytes> scratch{};
  server::AnnotationReplicaKey key;
  server::AnnotationRecord native{}, remote{};
  storage::Revision before{}, after{}, other{};
  bool admitted = true;
  static bool admit(void* p) { return static_cast<NativeAnnotationReplicaTest*>(p)->admitted; }
  void SetUp() override {
    card = {};
    key.scope = {"server-token", "account-token"};
    key.source.book.bytes[0] = 1;
    key.source.edition.bytes[0] = 2;
    key.source.revision.bytes[0] = 3;
    key.kind = server::AnnotationKind::Bookmark;
    key.nativeId[0] = 4;
    key.document = "document-token";
    native.nativeId = key.nativeId;
    native.origin = server::AnnotationOrigin::Native;
    native.change.row.datetime = "2026-01-02 03:04:05";
    native.change.row.start = "exact native locator";
    native.change.row.title = "native title";
    remote = native;
    remote.origin = server::AnnotationOrigin::Remote;
    remote.change.row.serverId = 5;
    remote.change.row.version = 6;
    remote.change.row.note = "retained remote note";
    before.bytes[0] = 7;
    after.bytes[0] = 8;
    other.bytes[0] = 9;
  }
  server::AnnotationReplica file() {
    return {{"/replica", "/replica.tmp", "/replica.bak"}, key, scratch.data(), scratch.size(), admit, this};
  }
};
TEST_F(NativeAnnotationReplicaTest, MissingReplicaDoesNotIssueOrAdoptIdentity) {
  auto replica = file();
  server::AnnotationReplicaInfo info;
  EXPECT_EQ(replica.load(info), server::AnnotationReplicaLoad::Missing);
  EXPECT_EQ(replica.row(), nullptr);
  EXPECT_TRUE(card.files.empty());
}
TEST_F(NativeAnnotationReplicaTest, NativeClaimAndCanonicalValuesSurviveRestart) {
  ASSERT_TRUE(file().createNative(native, 10));
  auto replica = file();
  server::AnnotationReplicaInfo info;
  ASSERT_EQ(replica.load(info), server::AnnotationReplicaLoad::Ready);
  EXPECT_EQ(info.state, server::AnnotationReplicaState::Native);
  EXPECT_EQ(info.nativeGeneration, 10U);
  ASSERT_NE(replica.row(), nullptr);
  EXPECT_EQ(replica.row()->nativeId, key.nativeId);
  EXPECT_EQ(replica.row()->change.row.serverId, 0U);
  EXPECT_EQ(replica.row()->change.row.title, "native title");
  EXPECT_EQ(card.handles, 0);
}
TEST_F(NativeAnnotationReplicaTest, PreparedProjectionRetainsOldAndMergedCanonicalRows) {
  ASSERT_TRUE(file().createNative(native, 10));
  ASSERT_TRUE(file().prepare(remote, 10, before, after));
  auto replica = file();
  server::AnnotationReplicaInfo info;
  ASSERT_EQ(replica.load(info), server::AnnotationReplicaLoad::Ready);
  EXPECT_EQ(info.state, server::AnnotationReplicaState::Preparing);
  EXPECT_EQ(info.before, before);
  EXPECT_EQ(info.after, after);
  ASSERT_NE(replica.row(true), nullptr);
  EXPECT_EQ(replica.row(true)->change.row.title, "native title");
  EXPECT_EQ(replica.row(true)->change.row.serverId, 0U);
  ASSERT_NE(replica.row(), nullptr);
  EXPECT_EQ(replica.row()->change.row.serverId, 5U);
  EXPECT_EQ(replica.row()->change.row.note, "retained remote note");
}
TEST_F(NativeAnnotationReplicaTest, NewRemoteIdentityCanPrepareWithoutInventingNativeHistory) {
  ASSERT_TRUE(file().prepare(remote, 10, {}, after));
  auto replica = file();
  server::AnnotationReplicaInfo info;
  ASSERT_EQ(replica.load(info), server::AnnotationReplicaLoad::Ready);
  EXPECT_FALSE(info.previous);
  EXPECT_EQ(replica.row(true), nullptr);
  ASSERT_NE(replica.row(), nullptr);
  EXPECT_EQ(replica.row()->nativeId, key.nativeId);
}
TEST_F(NativeAnnotationReplicaTest, OnlyExactPublishedNativeHashCanCompleteProjection) {
  ASSERT_TRUE(file().prepare(remote, 10, before, after));
  const auto pending = card.files;
  EXPECT_FALSE(file().markApplied(other));
  EXPECT_EQ(card.files, pending);
  ASSERT_TRUE(file().markApplied(after));
  auto replica = file();
  server::AnnotationReplicaInfo info;
  ASSERT_EQ(replica.load(info), server::AnnotationReplicaLoad::Ready);
  EXPECT_EQ(info.state, server::AnnotationReplicaState::Applied);
  EXPECT_EQ(info.nativeGeneration, 10U);
  ASSERT_NE(replica.row(), nullptr);
  EXPECT_EQ(replica.row()->change.row.note, "retained remote note");
  const auto completed = card.files;
  ASSERT_TRUE(file().markApplied(after));
  EXPECT_EQ(card.files, completed);
}
TEST_F(NativeAnnotationReplicaTest, ScopeAndSourceMismatchesCannotReadOrReplaceCurrentAuthority) {
  ASSERT_TRUE(file().prepare(remote, 10, before, after));
  const auto originalKey = key;
  const auto originalFiles = card.files;
  for (int mismatch = 0; mismatch < 8; ++mismatch) {
    key = originalKey;
    if (mismatch == 0) key.scope.server = "other-server-token";
    if (mismatch == 1) key.scope.account = "other-account-token";
    if (mismatch == 2) ++key.source.book.bytes[0];
    if (mismatch == 3) ++key.source.edition.bytes[0];
    if (mismatch == 4) ++key.source.revision.bytes[0];
    if (mismatch == 5) ++key.nativeId[0];
    if (mismatch == 6) key.document = "other-document-token";
    if (mismatch == 7) key.kind = server::AnnotationKind::Highlight;
    server::AnnotationReplicaInfo info;
    EXPECT_EQ(file().load(info), server::AnnotationReplicaLoad::Conflict);
    EXPECT_FALSE(file().prepare(remote, 10, before, after));
    EXPECT_EQ(card.files, originalFiles);
  }
}
TEST_F(NativeAnnotationReplicaTest, ChangedPendingInputAndOlderUserGenerationRemainUncertain) {
  ASSERT_TRUE(file().prepare(remote, 10, before, after));
  const auto original = card.files;
  auto changed = remote;
  changed.change.row.note = "different reply";
  EXPECT_FALSE(file().prepare(changed, 10, before, after));
  EXPECT_FALSE(file().prepare(remote, 9, before, after));
  EXPECT_FALSE(file().prepare(remote, 10, other, after));
  EXPECT_EQ(card.files, original);
}
TEST_F(NativeAnnotationReplicaTest, CanonicalPartialMergeMayBorrowOldRecordStorage) {
  ASSERT_TRUE(file().createNative(native, 10));
  auto replica = file();
  server::AnnotationReplicaInfo info;
  ASSERT_EQ(replica.load(info), server::AnnotationReplicaLoad::Ready);
  const auto* previous = replica.row();
  ASSERT_NE(previous, nullptr);
  auto merged = remote;
  merged.change.row.datetime = previous->change.row.datetime;
  merged.change.row.title = previous->change.row.title;
  ASSERT_TRUE(replica.prepare(merged, 10, before, after));
  ASSERT_TRUE(replica.markApplied(after));
  ASSERT_NE(replica.row(), nullptr);
  EXPECT_EQ(replica.row()->change.row.datetime, "2026-01-02 03:04:05");
  EXPECT_EQ(replica.row()->change.row.title, "native title");
}
TEST_F(NativeAnnotationReplicaTest, MaximumRowsStreamIndividuallyWithoutWholeReplicaAllocation) {
  const std::string passage(10000, 't'), note(5000, 'n'), locator(4000, 'p');
  native.change.row.text = passage;
  native.change.row.note = note;
  native.change.row.start = locator;
  native.change.row.end = locator;
  remote.change.row = native.change.row;
  remote.change.row.serverId = 5;
  remote.change.row.version = 6;
  ASSERT_TRUE(file().createNative(native, 10));
  ASSERT_TRUE(file().prepare(remote, 10, before, after));
  auto replica = file();
  server::AnnotationReplicaInfo info;
  ASSERT_EQ(replica.load(info), server::AnnotationReplicaLoad::Ready);
  ASSERT_NE(replica.row(true), nullptr);
  EXPECT_EQ(replica.row(true)->change.row.text, passage);
  ASSERT_NE(replica.row(), nullptr);
  EXPECT_EQ(replica.row()->change.row.note, note);
  EXPECT_EQ(replica.row()->change.row.start, locator);
  EXPECT_LE(card.maxHandles, 2);
  EXPECT_EQ(card.handles, 0);
}
TEST_F(NativeAnnotationReplicaTest, CorruptCurrentAndBackupOnlyRecordsNeverAuthorizeReplay) {
  ASSERT_TRUE(file().prepare(remote, 10, before, after));
  const auto original = card.files.at("/replica");
  card.files["/replica.bak"] = original;
  card.files["/replica"][8] ^= 1;
  server::AnnotationReplicaInfo info;
  EXPECT_EQ(file().load(info), server::AnnotationReplicaLoad::Unreadable);
  EXPECT_FALSE(file().markApplied(after));
  card.files.erase("/replica");
  EXPECT_EQ(file().load(info), server::AnnotationReplicaLoad::Unreadable);
  EXPECT_FALSE(file().createNative(native, 10));
}
TEST_F(NativeAnnotationReplicaTest, RevokedAdmissionCannotPublishClaimOrProjection) {
  admitted = false;
  EXPECT_FALSE(file().createNative(native, 10));
  EXPECT_FALSE(file().prepare(remote, 10, before, after));
  EXPECT_TRUE(card.files.empty());
}

TEST_F(NativeAnnotationReplicaTest, InvalidPublicationPathsCannotCreateUnboundScratch) {
  server::AnnotationReplica replica({"/replica", "/unrelated", "/replica.bak"}, key, scratch.data(), scratch.size(),
                                    admit, this);
  EXPECT_FALSE(replica.createNative(native, 10));
  EXPECT_FALSE(replica.prepare(remote, 10, before, after));
  EXPECT_TRUE(card.files.empty());
}
TEST_F(NativeAnnotationReplicaTest, ExplicitRecoveryRequiresTheNativeLedgersExpectedHash) {
  ASSERT_TRUE(file().prepare(remote, 10, before, after));
  card.files["/replica.bak"] = card.files.at("/replica");
  card.files.erase("/replica");
  const auto retained = card.files;
  EXPECT_FALSE(file().recover(other, before));
  EXPECT_EQ(card.files, retained);
  ASSERT_TRUE(file().recover(before, before));
  server::AnnotationReplicaInfo info;
  ASSERT_EQ(file().load(info), server::AnnotationReplicaLoad::Ready);
  EXPECT_EQ(info.state, server::AnnotationReplicaState::Preparing);
}
TEST_F(NativeAnnotationReplicaTest, EveryPublicationCutRetainsRecoverableOldOrPreparedAuthority) {
  for (bool eager : {false, true}) {
    for (int phase = 0; phase < 3; ++phase) {
      card = {};
      card.eager = eager;
      if (phase) ASSERT_TRUE(file().createNative(native, 10));
      if (phase == 2) ASSERT_TRUE(file().prepare(remote, 10, before, after));
      const auto baseline = card;
      auto perform = [&] {
        if (phase == 0) return file().createNative(native, 10);
        if (phase == 1) return file().prepare(remote, 10, before, after);
        return file().markApplied(after);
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
        auto replica = file();
        server::AnnotationReplicaInfo info;
        auto status = replica.load(info);
        if (status == server::AnnotationReplicaLoad::Unreadable && !card.files.contains("/replica")) {
          ASSERT_TRUE(replica.recover(phase == 2 ? after : before, phase == 2 ? after : before));
          status = replica.load(info);
        }
        if (phase == 0) {
          if (status == server::AnnotationReplicaLoad::Missing) ASSERT_TRUE(replica.createNative(native, 10));
        } else if (phase == 1) {
          ASSERT_TRUE(replica.prepare(remote, 10, before, after));
        } else {
          ASSERT_TRUE(replica.markApplied(after));
        }
        ASSERT_EQ(replica.load(info), server::AnnotationReplicaLoad::Ready);
        EXPECT_EQ(info.state, phase == 0   ? server::AnnotationReplicaState::Native
                              : phase == 1 ? server::AnnotationReplicaState::Preparing
                                           : server::AnnotationReplicaState::Applied);
        EXPECT_EQ(card.handles, 0);
      }
    }
  }
}

TEST_F(NativeAnnotationReplicaTest, ProvenNativeAbsenceCanCompleteAnIdempotentDeletion) {
  remote.change.op = server::AnnotationOp::Delete;
  ASSERT_TRUE(file().prepare(remote, 10, {}, {}));
  ASSERT_TRUE(file().markApplied({}));
  auto replica = file();
  server::AnnotationReplicaInfo info;
  ASSERT_EQ(replica.load(info), server::AnnotationReplicaLoad::Ready);
  EXPECT_EQ(info.state, server::AnnotationReplicaState::Applied);
  ASSERT_NE(replica.row(), nullptr);
  EXPECT_EQ(replica.row()->change.op, server::AnnotationOp::Delete);
}

TEST_F(NativeAnnotationReplicaTest, NewNativeValuesCanRefreshWithoutInventingRemoteIdentityOrHistory) {
  ASSERT_TRUE(file().createNative(native, 10));
  native.change.row.text = "new local text";
  ASSERT_TRUE(file().refreshNative(native, 11));
  auto replica = file();
  server::AnnotationReplicaInfo info;
  ASSERT_EQ(replica.load(info), server::AnnotationReplicaLoad::Ready);
  EXPECT_EQ(info.state, server::AnnotationReplicaState::Native);
  EXPECT_EQ(info.nativeGeneration, 11U);
  EXPECT_FALSE(info.previous);
  ASSERT_NE(replica.row(), nullptr);
  EXPECT_EQ(replica.row()->change.row.text, "new local text");
  EXPECT_EQ(replica.row()->change.row.serverId, 0U);
  const auto current = card.files;
  ASSERT_TRUE(replica.refreshNative(native, 11));
  EXPECT_EQ(card.files, current);
}
TEST_F(NativeAnnotationReplicaTest, NativeRefreshPreservesKnownServerIdentityAndBorrowedCanonicalExtras) {
  ASSERT_TRUE(file().prepare(remote, 10, before, after));
  ASSERT_TRUE(file().markApplied(after));
  auto replica = file();
  server::AnnotationReplicaInfo info;
  ASSERT_EQ(replica.load(info), server::AnnotationReplicaLoad::Ready);
  const auto* row = replica.row();
  ASSERT_NE(row, nullptr);
  auto local = *row;
  local.origin = server::AnnotationOrigin::Native;
  local.change.row.text = "new local passage";
  ASSERT_TRUE(replica.refreshNative(local, 11));
  ASSERT_NE(replica.row(), nullptr);
  EXPECT_EQ(replica.row()->change.row.note, "retained remote note");
  EXPECT_EQ(replica.row()->change.row.serverId, 5U);
  EXPECT_EQ(replica.row()->change.row.version, 6U);
  auto changed = native;
  changed.change.row.serverId = 99;
  const auto current = card.files;
  EXPECT_FALSE(replica.refreshNative(changed, 12));
  EXPECT_FALSE(replica.refreshNative(local, 9));
  EXPECT_EQ(card.files, current);
}
}  // namespace
