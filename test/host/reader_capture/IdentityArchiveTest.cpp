// SPDX-License-Identifier: GPL-3.0-or-later
#include <HalStorage.h>
#include <gtest/gtest.h>

#include "booksync/reader/IdentityArchive.h"

using namespace booksync;
namespace {
struct IdentityArchiveTest : testing::Test {
  reader::IdentityArchiveKey key;
  reader::IdentityClaim claim;
  std::array<char, reader::IdentityClaimCodec::MaxBytes> buffer{};
  std::string_view encoded;
  bool admitted = true;
  static bool admit(void* p) { return static_cast<IdentityArchiveTest*>(p)->admitted; }
  void SetUp() override {
    card = {};
    claim.nativeOpen = 1;
    claim.scope = {"server-token", "account-token"};
    claim.source.book.bytes[0] = 2;
    claim.source.edition.bytes[0] = 3;
    claim.source.revision.bytes[0] = 4;
    claim.nativeId[0] = 5;
    claim.kind = reader::IdentityKind::Bookmark;
    key = {claim.scope, claim.source, claim.kind, claim.nativeId};
    ASSERT_TRUE(reader::IdentityClaimCodec::encode(claim, buffer.data(), buffer.size(), encoded));
  }
  reader::IdentityArchive file() { return {{"/claim", "/claim.tmp", "/claim.bak"}, key, admit, this}; }
};
TEST_F(IdentityArchiveTest, MissingArchiveDoesNotInferOwnership) {
  reader::IdentityClaim value;
  EXPECT_EQ(file().load(value), reader::IdentityArchiveLoad::Missing);
  EXPECT_TRUE(card.files.empty());
}
TEST_F(IdentityArchiveTest, WholeClaimAndIdentitySurviveArchiveAndRestart) {
  ASSERT_TRUE(file().put(encoded));
  card.restart();
  auto archive = file();
  reader::IdentityClaim value;
  ASSERT_EQ(archive.load(value), reader::IdentityArchiveLoad::Ready);
  EXPECT_EQ(value.nativeOpen, 1U);
  EXPECT_EQ(value.scope, key.scope);
  EXPECT_EQ(value.source, key.source);
  EXPECT_EQ(value.kind, key.kind);
  EXPECT_EQ(value.nativeId, key.nativeId);
  const auto original = card.files;
  ASSERT_TRUE(file().put(encoded));
  EXPECT_EQ(card.files, original);
}
TEST_F(IdentityArchiveTest, SourceAccountKindAndUuidConflictsNeverReplaceEvidence) {
  ASSERT_TRUE(file().put(encoded));
  const auto original = card.files;
  const auto expected = key;
  for (int mismatch = 0; mismatch < 7; ++mismatch) {
    key = expected;
    if (mismatch == 0) key.scope.server = "other-server-token";
    if (mismatch == 1) key.scope.account = "other-account-token";
    if (mismatch == 2) ++key.source.book.bytes[0];
    if (mismatch == 3) ++key.source.edition.bytes[0];
    if (mismatch == 4) ++key.source.revision.bytes[0];
    if (mismatch == 5) key.kind = reader::IdentityKind::Highlight;
    if (mismatch == 6) ++key.nativeId[0];
    reader::IdentityClaim value;
    EXPECT_EQ(file().load(value), reader::IdentityArchiveLoad::Conflict);
    EXPECT_FALSE(file().put(encoded));
    EXPECT_EQ(card.files, original);
  }
}
TEST_F(IdentityArchiveTest, SameUuidUnderAnotherNativeOpenIsNotSilentlyReissued) {
  ASSERT_TRUE(file().put(encoded));
  const auto original = card.files;
  claim.nativeOpen = 9;
  ASSERT_TRUE(reader::IdentityClaimCodec::encode(claim, buffer.data(), buffer.size(), encoded));
  EXPECT_FALSE(file().put(encoded));
  EXPECT_EQ(card.files, original);
}
TEST_F(IdentityArchiveTest, CorruptCurrentCannotFallBackToAValidBackup) {
  ASSERT_TRUE(file().put(encoded));
  card.files["/claim.bak"] = card.files.at("/claim");
  card.files["/claim"][4] ^= 64;
  const auto damaged = card.files;
  reader::IdentityClaim value;
  EXPECT_EQ(file().load(value), reader::IdentityArchiveLoad::Unreadable);
  EXPECT_FALSE(file().put(encoded));
  EXPECT_EQ(card.files, damaged);
}
TEST_F(IdentityArchiveTest, BackupRecoveryNeedsTheExactRetainedClaim) {
  ASSERT_TRUE(file().put(encoded));
  card.files["/claim.bak"] = card.files.at("/claim");
  card.files.erase("/claim");
  reader::IdentityClaim value;
  EXPECT_EQ(file().load(value), reader::IdentityArchiveLoad::Unreadable);
  const auto retained = card.files;
  claim.nativeOpen = 9;
  std::array<char, reader::IdentityClaimCodec::MaxBytes> other{};
  std::string_view changed;
  ASSERT_TRUE(reader::IdentityClaimCodec::encode(claim, other.data(), other.size(), changed));
  EXPECT_FALSE(file().put(changed));
  EXPECT_EQ(card.files, retained);
  ASSERT_TRUE(file().put(encoded));
  auto archive = file();
  ASSERT_EQ(archive.load(value), reader::IdentityArchiveLoad::Ready);
  EXPECT_EQ(value.nativeOpen, 1U);
}
TEST_F(IdentityArchiveTest, RevokedAdmissionAndMalformedClaimsNeverCreateAuthority) {
  admitted = false;
  EXPECT_FALSE(file().put(encoded));
  admitted = true;
  buffer[4] ^= 64;
  EXPECT_FALSE(file().put(encoded));
  EXPECT_TRUE(card.files.empty());
}
TEST_F(IdentityArchiveTest, EveryArchivePublicationCutRetainsEitherNoClaimOrOneWholeClaim) {
  ASSERT_TRUE(file().put(encoded));
  const auto events = card.events.size();
  ASSERT_GT(events, 20U);
  for (bool eager : {false, true}) {
    for (size_t cut = 0; cut < events; ++cut) {
      SCOPED_TRACE(testing::Message() << "eager=" << eager << " cut=" << cut);
      card = {};
      card.eager = eager;
      card.stop = static_cast<int>(cut);
      try {
        (void)file().put(encoded);
      } catch (const PowerCut&) {
      }
      card.restart();
      ASSERT_TRUE(file().put(encoded));
      auto archive = file();
      reader::IdentityClaim value;
      ASSERT_EQ(archive.load(value), reader::IdentityArchiveLoad::Ready);
      EXPECT_EQ(value.nativeId, key.nativeId);
      EXPECT_EQ(value.scope, key.scope);
      EXPECT_EQ(card.handles, 0);
    }
  }
}
}  // namespace
