#include <HalStorage.h>
#include <gtest/gtest.h>
#include <openssl/pem.h>
#include <openssl/sha.h>

#include <cstring>
#include <memory>
#include <string>
#include <vector>

#include "Fixture.h"
#include "booksync/server/bookorbit/NativeTrust.h"
#include "booksync/server/bookorbit/TransportTrust.h"
using namespace booksync::server;
namespace {
bool permitted() { return true; }
bool denied() { return false; }
class NativeTrustTest : public testing::Test {
 protected:
  NativeTrust trust;
  void SetUp() override {
    card = {};
    card.oneReader = true;
  }
  std::string pem(size_t ordinal = 0) { return trust_fixture::pem(ordinal); }
  std::string record(std::string host = "a", size_t ordinal = 0) { return trust_fixture::record(host, ordinal); }
  void store(const std::string& text) { card.files[NativeTrust::Path] = text; }
  void publicOnly() { EXPECT_STREQ(trust.selectedRoots(), defaultTransportRoots()); }
};
TEST_F(NativeTrustTest, MissingRecordUsesVerifiedPublicRootsWithoutWriting) {
  ASSERT_TRUE(trust.prepare("https://a", permitted));
  publicOnly();
  EXPECT_EQ(trust.evidence(), TrustEvidence::PublicRoots);
  EXPECT_TRUE(card.files.empty());
  EXPECT_EQ(card.handles, 0);
}
TEST_F(NativeTrustTest, MatchingCanonicalHostAddsExactlyTheRetainedAnchor) {
  const auto text = record();
  store(text);
  ASSERT_TRUE(trust.prepare("HTTPS://A.:44/api/v1", permitted));
  EXPECT_EQ(std::string(trust.selectedRoots()), std::string(defaultTransportRoots()) + pem());
  EXPECT_EQ(trust.evidence(), TrustEvidence::RetainedAnchor);
  EXPECT_EQ(card.files.at(NativeTrust::Path), text);
  EXPECT_EQ(card.handles, 0);
  EXPECT_EQ(card.maxReaders, 1);
}
TEST_F(NativeTrustTest, DifferentHostCannotBorrowTheRetainedAnchor) {
  store(record());
  ASSERT_TRUE(trust.prepare("https://b", permitted));
  publicOnly();
  EXPECT_EQ(trust.evidence(), TrustEvidence::PublicRoots);
}
TEST_F(NativeTrustTest, RemovalAndHostSwitchCannotReuseAnEarlierSnapshot) {
  store(record());
  ASSERT_TRUE(trust.prepare("https://a", permitted));
  ASSERT_EQ(trust.evidence(), TrustEvidence::RetainedAnchor);
  ASSERT_TRUE(trust.prepare("https://b", permitted));
  publicOnly();
  ASSERT_TRUE(trust.prepare("https://a", permitted));
  card.files.erase(NativeTrust::Path);
  ASSERT_TRUE(trust.prepare("https://a", permitted));
  publicOnly();
}
TEST_F(NativeTrustTest, ReplacingTheNativeRecordIsObservedOnTheNextRequest) {
  store(record());
  ASSERT_TRUE(trust.prepare("https://a", permitted));
  store(record("a", 1));
  ASSERT_TRUE(trust.prepare("https://a", permitted));
  EXPECT_EQ(std::string(trust.selectedRoots()), std::string(defaultTransportRoots()) + pem(1));
}
TEST_F(NativeTrustTest, IndependentAccountRequestsShareOnlyTheExplicitHostTrust) {
  store(record());
  NativeTrust other;
  ASSERT_TRUE(trust.prepare("https://a", permitted));
  ASSERT_TRUE(other.prepare("https://a:45/other", permitted));
  EXPECT_STREQ(other.selectedRoots(), trust.selectedRoots());
  trust.reset();
  EXPECT_EQ(other.evidence(), TrustEvidence::RetainedAnchor);
  ASSERT_TRUE(other.prepare("https://b", permitted));
  EXPECT_STREQ(other.selectedRoots(), defaultTransportRoots());
}
TEST_F(NativeTrustTest, MalformedRecordsNeverAddTrustOrAlterNativeBytes) {
  const auto good = record();
  auto wrongHash = good;
  wrongHash[NativeTrust::RecordHeader.size() + 2] ^= 1;
  auto nul = good;
  nul[nul.size() / 2] = '\0';
  for (const auto& text : std::vector<std::string>{"", "bad", wrongHash, nul, good.substr(0, good.size() - 10),
                                                   good + pem(1), std::string(NativeTrust::MaxRecordBytes + 1, 'x')}) {
    store(text);
    ASSERT_TRUE(trust.prepare("https://a", permitted));
    publicOnly();
    EXPECT_EQ(trust.evidence(), TrustEvidence::RejectedAnchor);
    EXPECT_EQ(card.files.at(NativeTrust::Path), text);
    EXPECT_EQ(card.handles, 0);
  }
}
TEST_F(NativeTrustTest, RevokedAdmissionDoesNotReadOrPublishRetainedTrust) {
  store(record());
  const auto before = card.files;
  EXPECT_FALSE(trust.prepare("https://a", denied));
  EXPECT_TRUE(card.events.empty());
  EXPECT_EQ(card.files, before);
  publicOnly();
}
TEST_F(NativeTrustTest, ReadAndCloseFailuresDeferWithNoOpenHandle) {
  const auto text = record();
  store(text);
  ASSERT_TRUE(trust.prepare("https://a", permitted));
  const auto events = card.events;
  for (size_t i = 0; i < events.size(); ++i) {
    if (events[i] != "read" && events[i] != "close") continue;
    card = {};
    card.oneReader = true;
    store(text);
    card.fail = i;
    EXPECT_FALSE(trust.prepare("https://a", permitted));
    EXPECT_EQ(card.handles, 0);
    EXPECT_EQ(card.files.at(NativeTrust::Path), text);
  }
}
TEST_F(NativeTrustTest, PlainHttpDoesNotConsultTheAnchorAndInvalidOriginsFail) {
  store(record());
  ASSERT_TRUE(trust.prepare("http://a", permitted));
  publicOnly();
  EXPECT_TRUE(card.events.empty());
  for (auto url : {"", "https:///x", "https://a@b", "ftp://a", "https://a\r\n"})
    EXPECT_FALSE(trust.prepare(url, permitted));
}
}  // namespace
