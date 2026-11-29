#include <HalStorage.h>
#include <gtest/gtest.h>
#include <openssl/sha.h>

#include "booksync/storage/SourceFile.h"
using namespace booksync::storage;
namespace {
SourceIdentity source() {
  SourceIdentity value{{{1}}, {{2}}, {}};
  constexpr std::string_view bytes = "synthetic edition";
  SHA256(reinterpret_cast<const uint8_t*>(bytes.data()), bytes.size(), value.revision.bytes.data());
  return value;
}
bool closed(void* context) { return *static_cast<bool*>(context); }
}  // namespace
TEST(SourceFile, ProvesExactClosedSourceWithoutChangingNativeBytes) {
  card = {};
  card.files["/book.epub"] = "synthetic edition";
  bool allowed = true;
  const auto identity = source();
  SourceFile proof({{"server-a", "account-a"}, {}, "/book.epub", identity}, closed, &allowed);
  ASSERT_TRUE(proof.verify(identity, "/book.epub"));
  EXPECT_EQ(card.files["/book.epub"], "synthetic edition");
  EXPECT_EQ(card.handles, 0);
  EXPECT_LE(card.maxHandles, 1);
}
TEST(SourceFile, ChangedRevisionReusedPathAndDifferentIdentityFailClosed) {
  card = {};
  card.files["/book.epub"] = "synthetic edition";
  bool allowed = true;
  const auto identity = source();
  SourceFile proof({{"server-a", "account-a"}, {}, "/book.epub", identity}, closed, &allowed);
  auto other = identity;
  other.edition.bytes[0] = 3;
  EXPECT_FALSE(proof.verify(other, "/book.epub"));
  EXPECT_FALSE(proof.verify(identity, "/other.epub"));
  card.files["/book.epub"][0] = 'x';
  EXPECT_FALSE(proof.verify(identity, "/book.epub"));
  EXPECT_EQ(card.handles, 0);
}
TEST(SourceFile, OpenReadingOrMissingClosedProofNeverOpensTheFile) {
  card = {};
  card.files["/book.epub"] = "synthetic edition";
  bool allowed = false;
  const auto identity = source();
  SourceFile proof({{"server-a", "account-a"}, {}, "/book.epub", identity}, closed, &allowed);
  EXPECT_FALSE(proof.verify(identity, "/book.epub"));
  SourceFile unknown({{"server-a", "account-a"}, {}, "/book.epub", identity}, nullptr, nullptr);
  EXPECT_FALSE(unknown.verify(identity, "/book.epub"));
  EXPECT_EQ(card.maxHandles, 0);
}
TEST(SourceFile, EveryReadAndCloseFailureRejectsProofAndClosesHandle) {
  const auto identity = source();
  bool allowed = true;
  card = {};
  card.files["/book.epub"] = "synthetic edition";
  SourceFile baseline({{"server-a", "account-a"}, {}, "/book.epub", identity}, closed, &allowed);
  ASSERT_TRUE(baseline.verify(identity, "/book.epub"));
  const auto operations = card.events;
  for (size_t failure = 0; failure < operations.size(); ++failure) {
    card = {};
    card.files["/book.epub"] = "synthetic edition";
    card.fail = static_cast<int>(failure);
    SourceFile candidate({{"server-a", "account-a"}, {}, "/book.epub", identity}, closed, &allowed);
    EXPECT_FALSE(candidate.verify(identity, "/book.epub")) << operations[failure];
    EXPECT_EQ(card.handles, 0) << operations[failure];
  }
}
TEST(SourceFile, AReadingTransitionDuringHashingInvalidatesTheWholeProof) {
  card = {};
  card.files["/book.epub"] = "synthetic edition";
  unsigned checks = 0;
  const auto identity = source();
  SourceFile proof(
      {{"server-a", "account-a"}, {}, "/book.epub", identity},
      [](void* context) { return ++*static_cast<unsigned*>(context) < 3; }, &checks);
  EXPECT_FALSE(proof.verify(identity, "/book.epub"));
  EXPECT_EQ(card.handles, 0);
}
TEST(SourceFile, FingerprintsPreparedNativeBytesWithoutChangingTheRetainedSourceBinding) {
  card = {};
  card.files["/book.epub"] = "synthetic edition";
  card.files["/native.tmp"] = std::string(2049, 'x');
  bool allowed = true;
  const auto identity = source();
  SourceFile proof({{"server-a", "account-a"}, {}, "/book.epub", identity}, closed, &allowed);
  Revision expected, actual;
  const auto& bytes = card.files.at("/native.tmp");
  SHA256(reinterpret_cast<const uint8_t*>(bytes.data()), bytes.size(), expected.bytes.data());
  const auto original = card.files;
  ASSERT_TRUE(proof.fingerprint("/native.tmp", actual));
  EXPECT_EQ(actual, expected);
  ASSERT_TRUE(proof.verify(identity, "/book.epub"));
  card.files["/native.tmp"][2048] = 'y';
  ASSERT_TRUE(proof.fingerprint("/native.tmp", actual));
  EXPECT_NE(actual, expected);
  card.files["/native.tmp"][2048] = 'x';
  EXPECT_EQ(card.files, original);
  EXPECT_EQ(card.handles, 0);
  EXPECT_LE(card.maxHandles, 1);
}
TEST(SourceFile, MissingAndRevokedFingerprintNeverMasqueradeAsProvenNativeAbsence) {
  card = {};
  card.files["/book.epub"] = "synthetic edition";
  bool allowed = true;
  SourceFile proof({{"server-a", "account-a"}, {}, "/book.epub", source()}, closed, &allowed);
  Revision actual;
  actual.bytes.fill(7);
  EXPECT_FALSE(proof.fingerprint("/missing", actual));
  EXPECT_EQ(actual, Revision{});
  card.files["/native"] = "";
  ASSERT_TRUE(proof.fingerprint("/native", actual));
  EXPECT_NE(actual, Revision{});
  allowed = false;
  const auto events = card.events.size();
  EXPECT_FALSE(proof.fingerprint("/native", actual));
  EXPECT_EQ(actual, Revision{});
  EXPECT_EQ(card.events.size(), events);
  EXPECT_EQ(card.handles, 0);
}

TEST(SourceFile, CooperativeVerificationClosesEveryBoundedReadAndKeepsUnknownUntilDone) {
  card = {};
  card.files["/book.epub"] = "synthetic edition";
  bool allowed = true;
  const auto identity = source();
  SourceFile proof({{"server-a", "account-a"}, {}, "/book.epub", identity}, closed, &allowed);
  ASSERT_TRUE(proof.begin(identity, "/book.epub"));
  unsigned steps = 0;
  while (proof.step(3) == SourceFile::Step::Working) {
    EXPECT_EQ(card.handles, 0);
    ASSERT_LT(++steps, 20u);
  }
  EXPECT_EQ(proof.result(), SourceFile::Step::Verified);
  EXPECT_GT(steps, 1u);
  EXPECT_EQ(card.handles, 0);
  EXPECT_EQ(card.files["/book.epub"], "synthetic edition");
}
TEST(SourceFile, CooperativeVerificationRejectsMutationOrAdmissionLossBetweenTicks) {
  card = {};
  card.files["/book.epub"] = "synthetic edition";
  bool allowed = true;
  const auto identity = source();
  SourceFile proof({{"server-a", "account-a"}, {}, "/book.epub", identity}, closed, &allowed);
  ASSERT_TRUE(proof.begin(identity, "/book.epub"));
  ASSERT_EQ(proof.step(3), SourceFile::Step::Working);
  allowed = false;
  EXPECT_EQ(proof.step(3), SourceFile::Step::Unavailable);
  allowed = true;
  ASSERT_TRUE(proof.begin(identity, "/book.epub"));
  ASSERT_EQ(proof.step(3), SourceFile::Step::Working);
  card.files["/book.epub"].push_back('x');
  EXPECT_EQ(proof.step(3), SourceFile::Step::Mismatch);
  EXPECT_EQ(card.handles, 0);
}
TEST(SourceFile, CooperativeVerificationUsesWholeContentAndChecksFinalClose) {
  card = {};
  card.files["/book.epub"] = "synthetic edition";
  bool allowed = true;
  const auto identity = source();
  SourceFile proof({{"server-a", "account-a"}, {}, "/book.epub", identity}, closed, &allowed);
  ASSERT_TRUE(proof.begin(identity, "/book.epub"));
  ASSERT_EQ(proof.step(3), SourceFile::Step::Working);
  card.files["/book.epub"][10] = 'x';
  while (proof.step(3) == SourceFile::Step::Working) {
  }
  EXPECT_EQ(proof.result(), SourceFile::Step::Mismatch);
  EXPECT_EQ(card.handles, 0);
  card.files["/book.epub"] = "synthetic edition";
  ASSERT_TRUE(proof.begin(identity, "/book.epub"));
  card.fail = static_cast<int>(card.events.size()) + 3;
  EXPECT_NE(proof.step(256), SourceFile::Step::Verified);
  EXPECT_EQ(card.handles, 0);
}


TEST(SourceFile, InitialProbeHashesWithoutGrantingAnySourceIdentity) {
  card = {};
  card.files["/book.epub"] = "synthetic edition";
  bool allowed = true;
  SourceFile probe(closed, &allowed);
  Revision revision;
  ASSERT_TRUE(probe.fingerprint("/book.epub", revision));
  EXPECT_EQ(revision, source().revision);
  EXPECT_FALSE(probe.verify(source(), "/book.epub"));
  allowed = false;
  EXPECT_FALSE(probe.fingerprint("/book.epub", revision));
  EXPECT_EQ(revision, Revision{});
  EXPECT_EQ(card.handles, 0);
}
