#include <HalStorage.h>
#include <gtest/gtest.h>

#include <array>
#include <string>

#include "booksync/server/bookorbit/SyncScopes.h"
using namespace booksync::server;
namespace {
constexpr booksync::storage::PublishPaths paths{"/scope", "/scope.tmp", "/scope.bak"};
struct ScopesTest : testing::Test {
  std::array<uint8_t, 32> key{};
  uint8_t entropy = 1;
  unsigned calls = 0;
  bool allowed = true;
  SyncScopes scopes{paths};
  static bool issue(uint8_t* out, size_t size, void* raw) {
    auto& f = *static_cast<ScopesTest*>(raw);
    ++f.calls;
    if (!f.allowed) return false;
    for (size_t i = 0; i < size; ++i) out[i] = f.entropy++;
    return true;
  }
  void SetUp() override {
    card = {};
    key[0] = 7;
  }
};
}  // namespace
TEST_F(ScopesTest, RestoresIndependentOpaqueScopesWithoutNewEntropy) {
  SyncScope first, second;
  ASSERT_TRUE(scopes.select(key, issue, this, first));
  EXPECT_NE(std::string(first.server.data()), std::string(first.account.data()));
  const auto disk = card.disk;
  card.restart();
  allowed = false;
  ASSERT_TRUE(scopes.select(key, issue, this, second));
  EXPECT_EQ(first.server, second.server);
  EXPECT_EQ(first.account, second.account);
  EXPECT_EQ(calls, 1u);
  EXPECT_EQ(card.disk, disk);
}
TEST_F(ScopesTest, AnotherLookupCannotOverwriteKnownAuthorityAndSwitchBackKeepsItsScope) {
  SyncScope first, other;
  ASSERT_TRUE(scopes.select(key, issue, this, first));
  const auto disk = card.disk;
  auto different = key;
  different[1] = 8;
  EXPECT_FALSE(scopes.select(different, issue, this, other));
  EXPECT_EQ(card.disk, disk);
  ASSERT_TRUE(scopes.select(key, issue, this, other));
  EXPECT_EQ(first.server, other.server);
  EXPECT_EQ(first.account, other.account);
}
TEST_F(ScopesTest, UnknownOrDamagedAuthorityCannotReissueIdentity) {
  SyncScope output;
  ASSERT_TRUE(scopes.select(key, issue, this, output));
  card.files[paths.current][4] ^= 2;
  const auto bytes = card.files;
  EXPECT_FALSE(scopes.select(key, issue, this, output));
  EXPECT_EQ(card.files, bytes);
  EXPECT_EQ(calls, 1u);
}
TEST_F(ScopesTest, MissingEntropyAndZeroKeysCannotCreateScopes) {
  SyncScope output;
  allowed = false;
  EXPECT_FALSE(scopes.select(key, issue, this, output));
  allowed = true;
  EXPECT_FALSE(scopes.select({}, issue, this, output));
  EXPECT_TRUE(card.disk.empty());
}
TEST_F(ScopesTest, EveryCreationCutKeepsKnownScopesOrAllowsAFirstUnpublishedIssue) {
  SyncScope original;
  card.events.clear();
  ASSERT_TRUE(scopes.select(key, issue, this, original));
  const auto operations = card.events.size();
  for (bool eager : {false, true})
    for (size_t cut = 0; cut < operations; ++cut) {
      SCOPED_TRACE(cut);
      SCOPED_TRACE(eager);
      card = {};
      card.eager = eager;
      calls = 0;
      entropy = 1;
      card.stop = cut;
      SyncScope interrupted;
      EXPECT_THROW(scopes.select(key, issue, this, interrupted), PowerCut);
      card.restart();
      SyncScope recovered;
      ASSERT_TRUE(scopes.select(key, issue, this, recovered));
      EXPECT_FALSE(std::string(recovered.server.data()).empty());
      EXPECT_FALSE(std::string(recovered.account.data()).empty());
      allowed = false;
      SyncScope repeat;
      ASSERT_TRUE(scopes.select(key, issue, this, repeat));
      EXPECT_EQ(recovered.server, repeat.server);
      EXPECT_EQ(recovered.account, repeat.account);
      allowed = true;
    }
}
