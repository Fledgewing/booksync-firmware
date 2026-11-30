#include <gtest/gtest.h>
#include <openssl/sha.h>

#include <algorithm>
#include <cstring>
#include <map>
#include <string>

#include "../../fixtures/update_descriptor/Signer.h"
#include "booksync/system/UpdateFetch.h"
namespace {
using namespace booksync;
using namespace booksync::update;
using update_test::hexBytes;
struct Reply {
  std::string body;
  int status = 200;
  bool complete = true;
};
struct Transport {
  std::map<std::string, Reply> replies;
  Reply* current = nullptr;
  size_t offset = 0, chunk = 73, opens = 0, cancelAfter = SIZE_MAX;
  uint64_t space = 16 * 1024 * 1024;
  bool allow = true;
  FetchIo ports() {
    return {this,
            [](void* p, const char* url, const char* spool, size_t maximum, bool firmware) {
              auto& t = *static_cast<Transport*>(p);
              ++t.opens;
              t.offset = 0;
              t.current = nullptr;
              const auto it = t.replies.find(url);
              if (it == t.replies.end() || it->second.body.size() > maximum) return 0;
              t.current = &it->second;
              if (firmware) card.files[spool] = t.current->body;
              return t.current->status;
            },
            [](void* p, char* out, size_t capacity) {
              auto& t = *static_cast<Transport*>(p);
              if (!t.current) return -1;
              if (t.offset >= t.cancelAfter) {
                t.allow = false;
                return -1;
              }
              const auto n = std::min({t.chunk, capacity, t.current->body.size() - t.offset});
              memcpy(out, t.current->body.data() + t.offset, n);
              t.offset += n;
              return int(n);
            },
            [](void* p) {
              auto& t = *static_cast<Transport*>(p);
              return t.current && t.current->complete && t.offset == t.current->body.size() ? t.current->status : 0;
            },
            [](void* p) { static_cast<Transport*>(p)->current = nullptr; },
            [](void* p) { return static_cast<Transport*>(p)->allow; },
            [](void* p) { return static_cast<Transport*>(p)->space; }};
  }
};
struct Fixture {
  update_test::Signer signer;
  Transport transport;
  Device device{Board::Pro, {}, "firmware-x4-pro", 128 * 1024, signer.rootHex.c_str()};
  std::string body = std::string(65584, 'e');
  Feed::Release release{};
  std::string feed, detached;
  static constexpr const char* feedUrl = "https://synthetic/releases.json";
  Fixture() {
    card = {};
    card.oneReader = true;
    strcpy(release.booksyncVersion, "0.12.0-preview.2");
    strcpy(release.tagName, "xteink-v0.12.0-preview.2+crossink.2.0.0");
    strcpy(release.firmwareUrl, "https://synthetic/firmware-x4-pro-v0.12.0-preview.2-crossink.2.0.0.bin");
    uint8_t digest[32];
    SHA256(reinterpret_cast<const uint8_t*>(body.data()), body.size(), digest);
    strcpy(release.firmwareSha256, hexBytes(digest, 32).c_str());
    release.firmwareSize = body.size();
    release.tagFound = release.booksyncVersionFound = release.firmwareFound = release.prerelease = true;
    signer.artifact(release);
    const char* asset = strrchr(release.firmwareUrl, '/') + 1;
    feed = "[{\"tag_name\":\"" + std::string(release.tagName) + "\",\"booksync_version\":\"" + release.booksyncVersion +
           "\",\"prerelease\":true,\"draft\":false,\"assets\":[{\"name\":\"" + asset +
           "\",\"browser_download_url\":\"" + release.firmwareUrl + "\",\"size\":" + std::to_string(body.size()) +
           ",\"sha256\":\"" + release.firmwareSha256 + "\",\"orbify_signature\":\"" +
           hexBytes(release.firmwareSignature, 164) + "\"}]}]";
    signFeed();
    transport.replies[release.firmwareUrl] = {body};
  }
  void signFeed() {
    Feed::Release r{};
    strcpy(r.tagName, "xteink-feed");
    strcpy(r.firmwareUrl, "releases.json");
    uint8_t digest[32];
    SHA256(reinterpret_cast<const uint8_t*>(feed.data()), feed.size(), digest);
    strcpy(r.firmwareSha256, hexBytes(digest, 32).c_str());
    signer.artifact(r);
    detached = "release-key " + hexBytes(r.firmwareSignature, 100) + "\n" + hexBytes(r.firmwareSignature + 100, 64) +
               "  releases.json\n";
    transport.replies[feedUrl] = {feed};
    transport.replies[std::string(feedUrl) + ".sig"] = {detached};
  }
  FetchConfig config() { return {device, update_pick::Channel::Preview, feedUrl}; }
};
}  // namespace
TEST(UpdateFetch, CompleteRootVerifiedFeedSelectsAndPublishesExactSignedBytes) {
  Fixture f;
  UpdateFetch source(f.config(), f.transport.ports());
  Feed::Release selected{};
  ASSERT_EQ(source.check(selected), Transfer::VerifiedFeed);
  EXPECT_STREQ(selected.booksyncVersion, "0.12.0-preview.2");
  ASSERT_EQ(source.download(selected), Transfer::Downloaded);
  EXPECT_EQ(card.files.at("/.booksync/update.image"), f.body);
  EXPECT_LE(card.maxReaders, 1);
  EXPECT_EQ(card.handles, 0);
}
TEST(UpdateFetch, CorruptOrIncompleteFeedNeverPublishesAProvisionalSelection) {
  for (unsigned failure = 0; failure < 4; ++failure) {
    Fixture f;
    if (failure == 0) f.transport.replies[Fixture::feedUrl].body.back() ^= 1;
    if (failure == 1) f.transport.replies[Fixture::feedUrl].complete = false;
    if (failure == 2) f.transport.replies[std::string(Fixture::feedUrl) + ".sig"].body[30] ^= 1;
    if (failure == 3) f.transport.replies[Fixture::feedUrl].status = 302;
    UpdateFetch source(f.config(), f.transport.ports());
    Feed::Release out = f.release;
    EXPECT_NE(source.check(out), Transfer::VerifiedFeed);
    EXPECT_FALSE(out.tagFound);
    EXPECT_EQ(out.firmwareUrl[0], 0);
  }
}
TEST(UpdateFetch, MissingRootCancellationAndWithdrawalCannotKeepAnOldOffer) {
  Fixture f;
  auto config = f.config();
  config.device.root = "";
  UpdateFetch noRoot(config, f.transport.ports());
  Feed::Release out = f.release;
  EXPECT_EQ(noRoot.check(out), Transfer::Root);
  EXPECT_FALSE(out.tagFound);
  EXPECT_EQ(f.transport.opens, 0u);
  UpdateFetch source(f.config(), f.transport.ports());
  ASSERT_EQ(source.check(out), Transfer::VerifiedFeed);
  f.feed = "[]";
  f.signFeed();
  ASSERT_EQ(source.check(out), Transfer::VerifiedFeed);
  EXPECT_FALSE(out.tagFound);
  f.transport.allow = false;
  EXPECT_EQ(source.check(out), Transfer::Cancelled);
}
TEST(UpdateFetch, WrongBytesTruncationAndBadSignaturePreservePriorCurrent) {
  for (unsigned failure = 0; failure < 3; ++failure) {
    Fixture f;
    card.files["/.booksync/update.image"] = "previous staged bytes";
    if (failure == 0) f.transport.replies[f.release.firmwareUrl].body[500] ^= 1;
    if (failure == 1) f.transport.replies[f.release.firmwareUrl].body.pop_back();
    if (failure == 2) f.release.firmwareSignature[120] ^= 1;
    UpdateFetch source(f.config(), f.transport.ports());
    EXPECT_NE(source.download(f.release), Transfer::Downloaded);
    EXPECT_EQ(card.files.at("/.booksync/update.image"), "previous staged bytes");
    EXPECT_EQ(card.handles, 0);
  }
}
TEST(UpdateFetch, SpaceCancellationAndUnverifiedOriginsNeverPublish) {
  Fixture f;
  UpdateFetch source(f.config(), f.transport.ports());
  f.transport.space = 100;
  EXPECT_EQ(source.download(f.release), Transfer::Space);
  EXPECT_EQ(f.transport.opens, 0u);
  f.transport.space = 16 * 1024 * 1024;
  f.transport.cancelAfter = 500;
  EXPECT_EQ(source.download(f.release), Transfer::Cancelled);
  EXPECT_EQ(card.files.count("/.booksync/update.image"), 0u);
  f.transport.allow = true;
  strcpy(f.release.firmwareUrl, "http://synthetic/firmware-x4-pro-v0.12.0.bin");
  EXPECT_EQ(source.download(f.release), Transfer::Signature);
  EXPECT_EQ(card.handles, 0);
}

TEST(UpdateFetch, CachedSelectionSurvivesTheSessionButNeverResurrectsABackup) {
  Fixture f;
  {
    UpdateFetch source(f.config(), f.transport.ports());
    ASSERT_EQ(source.download(f.release), Transfer::Downloaded);
  }
  UpdateFetch reopened(f.config(), f.transport.ports());
  Feed::Release cached{};
  ASSERT_TRUE(reopened.stored(cached));
  EXPECT_STREQ(cached.firmwareSha256, f.release.firmwareSha256);
  EXPECT_STREQ(cached.booksyncVersion, f.release.booksyncVersion);
  auto& current = card.files.at("/.booksync/update.selection");
  card.files["/.booksync/update.selection.bak"] = current;
  current[700] ^= 1;
  EXPECT_FALSE(reopened.stored(cached));
  EXPECT_FALSE(cached.tagFound);
  EXPECT_EQ(card.handles, 0);
  EXPECT_LE(card.maxReaders, 1);
}
TEST(UpdateFetch, RootVerifiedSelectionUsesEachActualBoardMatcher) {
  for (auto board : {Board::Pro, Board::Classic, Board::C3}) {
    Fixture f;
    f.device.board = board;
    f.device.stem = board == Board::Pro       ? "firmware-x4-pro"
                    : board == Board::Classic ? "firmware-x4-classic"
                                              : "firmware-x3-x4";
    for (size_t at = 0; (at = f.feed.find("firmware-x4-pro", at)) != std::string::npos; at += strlen(f.device.stem))
      f.feed.replace(at, strlen("firmware-x4-pro"), f.device.stem);
    f.signFeed();
    UpdateFetch source(f.config(), f.transport.ports());
    Feed::Release selected{};
    ASSERT_EQ(source.check(selected), Transfer::VerifiedFeed);
    EXPECT_TRUE(selected.tagFound) << unsigned(board);
    EXPECT_STREQ(selected.booksyncVersion, "0.12.0-preview.2");
  }
}
