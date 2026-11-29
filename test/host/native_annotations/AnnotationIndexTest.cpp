#include <HalStorage.h>
#include <gtest/gtest.h>

#include "booksync/server/bookorbit/AnnotationIndex.h"
using namespace booksync;
namespace {
class AnnotationIndexTest : public testing::Test {
 protected:
  server::NativeAnnotationLedgerKey key;
  bool allow = true;
  static bool admit(void* p) { return static_cast<AnnotationIndexTest*>(p)->allow; }
  void SetUp() override {
    card = {};
    key.scope = {"server-token", "account-token"};
    key.document = "document-token";
    key.source.book.bytes[0] = 1;
    key.source.edition.bytes[0] = 2;
    key.source.revision.bytes[0] = 3;
  }
  server::AnnotationIndex index() { return {{"/index", "/index.tmp", "/index.bak"}, key, admit, this}; }
  static std::array<uint8_t, 16> id(uint8_t n) {
    std::array<uint8_t, 16> result{};
    result[0] = n;
    return result;
  }
};
TEST_F(AnnotationIndexTest, InsertsSortedIdsAndKeepsAnExactDuplicateReadOnly) {
  uint32_t count = 0;
  EXPECT_EQ(index().load(count), server::AnnotationIndexLoad::Missing);
  ASSERT_TRUE(index().ensure(id(5)));
  ASSERT_TRUE(index().ensure(id(1)));
  ASSERT_TRUE(index().ensure(id(9)));
  ASSERT_EQ(index().load(count), server::AnnotationIndexLoad::Ready);
  EXPECT_EQ(count, 3u);
  const auto original = card.files;
  ASSERT_TRUE(index().ensure(id(5)));
  EXPECT_EQ(card.files, original);
  auto source = index();
  for (size_t n = 0; n < 3; ++n) {
    std::array<uint8_t, 16> value;
    bool done = true;
    ASSERT_TRUE(source.at(n, value, done));
    EXPECT_FALSE(done);
    EXPECT_EQ(value, id(n == 0 ? 1 : n == 1 ? 5 : 9));
  }
  std::array<uint8_t, 16> value;
  bool done = false;
  ASSERT_TRUE(source.at(3, value, done));
  EXPECT_TRUE(done);
  EXPECT_EQ(card.handles, 0);
}
TEST_F(AnnotationIndexTest, FullScopeSourceDocumentAndKindMismatchNeverMutates) {
  ASSERT_TRUE(index().ensure(id(5)));
  const auto original = card.files;
  const auto saved = key;
  for (size_t field = 0; field < 7; ++field) {
    key = saved;
    if (field == 0) key.scope.server = "foreign-server";
    if (field == 1) key.scope.account = "foreign-account";
    if (field == 2) key.source.book.bytes[0]++;
    if (field == 3) key.source.edition.bytes[0]++;
    if (field == 4) key.source.revision.bytes[0]++;
    if (field == 5) key.document = "foreign-document";
    if (field == 6) key.kind = server::AnnotationKind::Bookmark;
    uint32_t count = 0;
    EXPECT_NE(index().load(count), server::AnnotationIndexLoad::Ready);
    EXPECT_FALSE(index().ensure(id(7)));
    EXPECT_EQ(card.files, original);
  }
}
TEST_F(AnnotationIndexTest, CorruptCurrentNeverAdoptsBackupOrOverwritesEvidence) {
  ASSERT_TRUE(index().ensure(id(5)));
  card.files["/index.bak"] = card.files["/index"];
  card.files["/index"][0] ^= 1;
  const auto damaged = card.files;
  EXPECT_FALSE(index().recover());
  EXPECT_FALSE(index().ensure(id(7)));
  EXPECT_EQ(card.files, damaged);
}
TEST_F(AnnotationIndexTest, MissingCurrentBackupNeedsExplicitSameTupleRecovery) {
  ASSERT_TRUE(index().ensure(id(5)));
  card.files["/index.bak"] = card.files["/index"];
  card.files.erase("/index");
  uint32_t count = 0;
  EXPECT_EQ(index().load(count), server::AnnotationIndexLoad::Unreadable);
  const auto pending = card.files;
  key.document = "foreign-document";
  EXPECT_FALSE(index().recover());
  EXPECT_EQ(card.files, pending);
  key.document = "document-token";
  ASSERT_TRUE(index().recover());
  ASSERT_TRUE(index().ensure(id(7)));
  ASSERT_EQ(index().load(count), server::AnnotationIndexLoad::Ready);
  EXPECT_EQ(count, 2u);
}
TEST_F(AnnotationIndexTest, RevokedOrZeroIdentityCannotCreateAFile) {
  EXPECT_FALSE(index().ensure(id(0)));
  EXPECT_TRUE(card.files.empty());
  allow = false;
  EXPECT_FALSE(index().ensure(id(7)));
  EXPECT_TRUE(card.files.empty());
}
TEST_F(AnnotationIndexTest, EveryInsertionPublicationCutRetainsTheOldOrNewSortedInventory) {
  ASSERT_TRUE(index().ensure(id(5)));
  card.disk = card.files;
  const auto original = card.files;
  card.events.clear();
  ASSERT_TRUE(index().ensure(id(1)));
  const auto events = card.events;
  for (bool eager : {false, true})
    for (size_t cut = 0; cut < events.size(); ++cut) {
      card = {};
      card.oneReader = true;
      card.files = card.disk = original;
      card.eager = eager;
      card.stop = int(cut);
      try {
        index().ensure(id(1));
      } catch (const PowerCut&) {
      }
      card.restart();
      auto recovered = index();
      uint32_t count = 0;
      if (!Storage.exists("/index")) ASSERT_TRUE(recovered.recover());
      ASSERT_TRUE(recovered.ensure(id(1))) << "cut " << cut << " eager " << eager;
      ASSERT_EQ(recovered.load(count), server::AnnotationIndexLoad::Ready);
      ASSERT_EQ(count, 2u);
      std::array<uint8_t, 16> uuid;
      bool done = false;
      ASSERT_TRUE(recovered.at(0, uuid, done));
      EXPECT_EQ(uuid, id(1));
      ASSERT_TRUE(recovered.at(1, uuid, done));
      EXPECT_EQ(uuid, id(5));
      EXPECT_EQ(card.handles, 0);
      EXPECT_LE(card.maxReaders, 1);
    }
  RecordProperty("interruption_cases", int(2 * events.size()));
}
TEST_F(AnnotationIndexTest, FullInventoryDefersInsertionWithoutDroppingAnExistingUuid) {
  ASSERT_TRUE(index().ensure(id(5)));
  auto& bytes = card.files["/index"];
  const size_t header = bytes.size() - 16;
  bytes.resize(header);
  for (uint32_t n = 1; n <= server::AnnotationIndex::MaxRows; ++n) {
    std::array<char, 16> uuid{};
    uuid[0] = char(n >> 8);
    uuid[1] = char(n);
    bytes.append(uuid.data(), uuid.size());
  }
  auto put = [&](size_t at, uint32_t value) {
    for (size_t i = 0; i < 4; ++i) bytes[at + i] = char(value >> (8 * i));
  };
  put(4, bytes.size());
  put(16, server::AnnotationIndex::MaxRows);
  uint32_t sum = 2166136261U;
  for (size_t i = 12; i < bytes.size(); ++i) sum = (sum ^ uint8_t(bytes[i])) * 16777619U;
  put(8, sum);
  uint32_t count = 0;
  ASSERT_EQ(index().load(count), server::AnnotationIndexLoad::Ready);
  EXPECT_EQ(count, server::AnnotationIndex::MaxRows);
  const auto original = card.files;
  EXPECT_FALSE(index().ensure(id(255)));
  EXPECT_EQ(card.files, original);
}

}  // namespace
