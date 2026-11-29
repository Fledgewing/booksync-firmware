#include <HalStorage.h>
#include <gtest/gtest.h>

#include "booksync/reader/PreparedCapture.h"
using namespace booksync::reader;
using namespace booksync::storage;
namespace {
constexpr ScopeView scope{"server-a", "account-a"};
constexpr SourceIdentity source{{{1}}, {{2}}, {{3}}};
struct PreparedCaptureTest : testing::Test {
  LifecycleJournal journal{{"/queue", "/queue.tmp", "/queue.bak"}};
  std::array<char, 6000> scratch{};
  JournalEntry entry;
  void SetUp() override {
    card = {};
    ASSERT_EQ(journal.recover(), JournalResult::Ok);
    Capture capture(journal);
    ASSERT_EQ(capture.inspect("/book.epub", 1, {source, scope, "proof"}, {}), JournalResult::Ok);
    ASSERT_EQ(journal.read(capture.id(), entry, scratch.data(), scratch.size()), JournalResult::Ok);
  }
};
}  // namespace
TEST_F(PreparedCaptureTest, WorkerPreparedScopeAndProofSurviveRestartWithoutSourceIo) {
  PreparedCapture prepared(scope, "/book.epub");
  ASSERT_TRUE(prepared.save(entry.payload));
  card.restart();
  PreparedCapture restored(scope, "/book.epub");
  OpenCapture opened;
  ASSERT_TRUE(restored.load(opened));
  EXPECT_EQ(opened.binding.source, source);
  EXPECT_EQ(opened.binding.proof, "proof");
  EXPECT_FALSE(card.files.count("/book.epub"));
  PreparedCapture other({"server-a", "account-b"}, "/book.epub");
  EXPECT_FALSE(other.load(opened));
  EXPECT_FALSE(other.save(entry.payload));
}
TEST_F(PreparedCaptureTest, EveryPublicationCutRetainsWholeBindingOrNoBinding) {
  PreparedCapture prepared(scope, "/book.epub");
  const auto seed = card.disk;
  card.events.clear();
  ASSERT_TRUE(prepared.save(entry.payload));
  const auto steps = card.events.size();
  for (bool eager : {false, true})
    for (size_t cut = 0; cut < steps; ++cut) {
      SCOPED_TRACE(cut);
      card = {};
      card.disk = seed;
      card.restart();
      card.eager = eager;
      card.stop = cut;
      PreparedCapture interrupted(scope, "/book.epub");
      EXPECT_THROW(interrupted.save(entry.payload), PowerCut);
      card.restart();
      PreparedCapture recovered(scope, "/book.epub");
      OpenCapture opened;
      if (recovered.load(opened)) EXPECT_EQ(opened.binding.source, source);
      ASSERT_TRUE(recovered.save(entry.payload));
      ASSERT_TRUE(recovered.load(opened));
      EXPECT_EQ(opened.binding.source, source);
    }
}
