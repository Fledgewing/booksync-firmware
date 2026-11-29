#include <HalStorage.h>
#include <gtest/gtest.h>
#include <openssl/sha.h>

#include <cstring>

#include "booksync/reader/Capture.h"
#include "booksync/server/bookorbit/MatchBindings.h"
using namespace booksync;
using namespace booksync::server;
using namespace booksync::storage;
namespace {
constexpr ScopeView scope{"server-a", "account-a"};
bool allowed(void* p) { return *static_cast<bool*>(p); }
class MatchBindingsTest : public testing::Test {
 protected:
  bool admitted = true;
  SourceIdentity source{{{1}}, {{2}}, {}};
  LifecycleJournal queue{{"/queue", "/queue.tmp", "/queue.bak"}};
  std::array<char, 6000> entryBytes{}, scratch{};
  std::string checkpoint;
  JournalEntry entry;
  CatalogRow row;
  IndexRecord record;
  void SetUp() override {
    card = {};
    card.files["/book.epub"] = "synthetic edition";
    SHA256(reinterpret_cast<const uint8_t*>("synthetic edition"), 17, source.revision.bytes.data());
    ASSERT_EQ(queue.recover(), JournalResult::Ok);
    reader::Capture capture(queue);
    ASSERT_EQ(capture.inspect("/book.epub", 1, {source, scope, "proof"}, {}), JournalResult::Ok);
    ASSERT_EQ(queue.read(capture.id(), entry, entryBytes.data(), entryBytes.size()), JournalResult::Ok);
    checkpoint.assign(LifecycleMatch::HeaderBytes, 0);
    std::memcpy(checkpoint.data(), "BSM1", 4);
    std::memcpy(checkpoint.data() + 4, source.book.bytes.data(), 16);
    std::memcpy(checkpoint.data() + 20, source.edition.bytes.data(), 16);
    std::memcpy(checkpoint.data() + 36, source.revision.bytes.data(), 32);
    checkpoint[68] = 7;
    checkpoint[76] = 9;
    checkpoint[84] = 1;
    std::memcpy(checkpoint.data() + 85, "0123456789abcdef0123456789abcdef", 32);
    checkpoint[117] = char(entry.checkpoint.size());
    checkpoint[118] = char(entry.checkpoint.size() >> 8);
    checkpoint.append(entry.checkpoint);
    entry.checkpoint = checkpoint;
    entry.acknowledged = 1;
    std::strcpy(row.alias.data(), "7");
  }
};
}  // namespace
TEST_F(MatchBindingsTest, ConfirmedTupleBindsOnlyExactClosedFileAndSurvivesRestart) {
  MatchBindings bindings(scope, allowed, &admitted);
  ASSERT_TRUE(bindings.remember(entry, scratch.data(), scratch.size()));
  ASSERT_TRUE(bindings.remember(entry, scratch.data(), scratch.size()));
  card.restart();
  MatchBindings restored(scope, allowed, &admitted);
  ASSERT_TRUE(restored.bind(row, record, scratch.data(), scratch.size()));
  EXPECT_EQ(record.source, source);
  EXPECT_STREQ(record.path.data(), "/book.epub");
  EXPECT_EQ(card.handles, 0);
}
TEST_F(MatchBindingsTest, ChangedSourceAndOtherAccountNeverBecomeCurrentPathAuthority) {
  MatchBindings bindings(scope, allowed, &admitted);
  ASSERT_TRUE(bindings.remember(entry, scratch.data(), scratch.size()));
  card.files["/book.epub"] = "changed source";
  ASSERT_TRUE(bindings.bind(row, record, scratch.data(), scratch.size()));
  EXPECT_EQ(record.source, SourceIdentity{});
  EXPECT_EQ(record.path[0], 0);
  MatchBindings other({"server-a", "account-b"}, allowed, &admitted);
  EXPECT_FALSE(other.remember(entry, scratch.data(), scratch.size()));
  ASSERT_TRUE(other.bind(row, record, scratch.data(), scratch.size()));
  EXPECT_EQ(record.source, SourceIdentity{});
}
TEST_F(MatchBindingsTest, UnacknowledgedAndAliasedScratchCannotCreateReceipts) {
  MatchBindings bindings(scope, allowed, &admitted);
  entry.acknowledged = 0;
  const auto before = card.files;
  EXPECT_FALSE(bindings.remember(entry, scratch.data(), scratch.size()));
  entry.acknowledged = 1;
  EXPECT_FALSE(bindings.remember(entry, entryBytes.data(), entryBytes.size()));
  EXPECT_EQ(card.files, before);
}
